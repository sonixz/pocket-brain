// SPDX-License-Identifier: GPL-3.0-or-later
#include "host_canvas.hpp"

#include <zlib.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>

// The reader's interface fonts, straight from the pinned CrossPoint tree.
#include "builtinFonts/notosans_18_bold.h"
#include "builtinFonts/ubuntu_10_bold.h"
#include "builtinFonts/ubuntu_10_regular.h"
#include "builtinFonts/ubuntu_12_bold.h"
#include "builtinFonts/ubuntu_12_regular.h"
#include "builtinFonts/ubuntu_8_regular.h"

namespace pbshots {
namespace {

using pb::ui::Font;
using pb::ui::Shade;

constexpr int kW = pb::ui::kScreenWidth;
constexpr int kH = pb::ui::kScreenHeight;

const EpdFontData& data_of(Font font) {
  switch (font) {
    case Font::S:
      return ubuntu_8_regular;
    case Font::M:
      return ubuntu_10_regular;
    case Font::Mb:
      return ubuntu_10_bold;
    case Font::L:
      return ubuntu_12_regular;
    case Font::Lb:
      return ubuntu_12_bold;
    case Font::XL:
      break;
  }
  return notosans_18_bold;
}

std::uint32_t next_codepoint(const char*& s) {
  const auto b0 = static_cast<unsigned char>(*s);
  if (b0 == 0) {
    return 0;
  }
  ++s;
  int extra = 0;
  std::uint32_t cp = b0;
  if (b0 >= 0xF0) {
    extra = 3;
    cp = b0 & 0x07U;
  } else if (b0 >= 0xE0) {
    extra = 2;
    cp = b0 & 0x0FU;
  } else if (b0 >= 0xC0) {
    extra = 1;
    cp = b0 & 0x1FU;
  }
  for (int i = 0; i < extra && *s != 0; ++i, ++s) {
    cp = (cp << 6) | (static_cast<unsigned char>(*s) & 0x3FU);
  }
  return cp;
}

// Index of the glyph, or -1.
long glyph_index(const EpdFontData& f, std::uint32_t cp) {
  for (std::uint32_t i = 0; i < f.intervalCount; ++i) {
    const EpdUnicodeInterval& iv = f.intervals[i];
    if (cp >= iv.first && cp <= iv.last) {
      return static_cast<long>(iv.offset + (cp - iv.first));
    }
  }
  return -1;
}

std::uint8_t kern_class(const std::uint16_t* cps, const std::uint8_t* ids, std::uint16_t count,
                        std::uint32_t cp) {
  if (cps == nullptr || count == 0 || cp > 0xFFFF) {
    return 0;
  }
  const auto target = static_cast<std::uint16_t>(cp);
  const std::uint16_t* end = cps + count;
  const std::uint16_t* it = std::lower_bound(cps, end, target);
  return it != end && *it == target ? ids[it - cps] : 0;
}

int kerning(const EpdFontData& f, std::uint32_t left, std::uint32_t right) {
  if (f.kernRowOffsets == nullptr || f.kernLeftCodepoints == nullptr) {
    return 0;
  }
  const std::uint8_t lc =
      kern_class(f.kernLeftCodepoints, f.kernLeftClassIds, f.kernLeftEntryCount, left);
  const std::uint8_t rc =
      kern_class(f.kernRightCodepoints, f.kernRightClassIds, f.kernRightEntryCount, right);
  if (lc == 0 || rc == 0) {
    return 0;
  }
  for (std::uint16_t i = f.kernRowOffsets[lc - 1]; i < f.kernRowOffsets[lc]; ++i) {
    if (f.kernSparseCols[i] == rc - 1) {
      return f.kernSparseValues[i];
    }
    if (f.kernSparseCols[i] > rc - 1) {
      break;
    }
  }
  return 0;
}

std::uint32_t ligature(const EpdFontData& f, std::uint32_t cp, const char*& s) {
  while (f.ligaturePairs != nullptr && f.ligaturePairCount > 0) {
    const char* saved = s;
    const std::uint32_t next = next_codepoint(s);
    std::uint32_t found = 0;
    if (next != 0 && cp <= 0xFFFF && next <= 0xFFFF) {
      const std::uint32_t key = (cp << 16) | next;
      for (std::uint32_t i = 0; i < f.ligaturePairCount; ++i) {
        if (f.ligaturePairs[i].pair == key) {
          found = f.ligaturePairs[i].ligatureCp;
        }
      }
    }
    if (found == 0) {
      s = saved;
      break;
    }
    cp = found;
  }
  return cp;
}

int to_pixel(int fp) { return (fp + 8) >> 4; }

// A compressed font keeps its glyphs in groups, each one a raw DEFLATE stream of
// byte-aligned rows. Groups are unpacked once and kept.
const std::vector<std::uint8_t>& group_data(const EpdFontData& f, std::uint16_t group) {
  static std::map<std::pair<const EpdFontData*, std::uint16_t>, std::vector<std::uint8_t>> cache;
  auto [it, fresh] = cache.try_emplace({&f, group});
  if (fresh) {
    const EpdFontGroup& g = f.groups[group];
    it->second.resize(g.uncompressedSize);
    z_stream z{};
    if (inflateInit2(&z, -15) == Z_OK) {
      z.next_in = const_cast<Bytef*>(&f.bitmap[g.compressedOffset]);  // NOLINT
      z.avail_in = g.compressedSize;
      z.next_out = it->second.data();
      z.avail_out = g.uncompressedSize;
      inflate(&z, Z_FINISH);
      inflateEnd(&z);
    }
  }
  return it->second;
}

// True when the pixel of the glyph carries ink on a black-and-white panel.
bool glyph_ink(const EpdFontData& f, long index, int gx, int gy) {
  const EpdGlyph& g = f.glyph[index];
  if (f.groups == nullptr) {
    const std::uint32_t pos = static_cast<std::uint32_t>(gy * g.width + gx);
    const std::uint8_t* bitmap = f.bitmap + g.dataOffset;
    if (f.is2Bit) {
      return ((bitmap[pos >> 2] >> ((3 - (pos & 3)) * 2)) & 0x3) != 0;
    }
    return ((bitmap[pos >> 3] >> (7 - (pos & 7))) & 1) != 0;
  }
  std::uint16_t group = f.groupCount;
  if (f.glyphToGroup != nullptr) {
    group = f.glyphToGroup[index];
  } else {
    for (std::uint16_t i = 0; i < f.groupCount; ++i) {
      const std::uint32_t first = f.groups[i].firstGlyphIndex;
      if (index >= static_cast<long>(first) &&
          index < static_cast<long>(first + f.groups[i].glyphCount)) {
        group = i;
      }
    }
  }
  if (group >= f.groupCount) {
    return false;
  }
  std::uint32_t offset = 0;
  const auto add = [&](const EpdGlyph& other) {
    if (other.width > 0 && other.height > 0) {
      offset += static_cast<std::uint32_t>(((other.width + 3) / 4) * other.height);
    }
  };
  if (f.glyphToGroup != nullptr) {
    for (long i = 0; i < index; ++i) {
      if (f.glyphToGroup[i] == group) {
        add(f.glyph[i]);
      }
    }
  } else {
    for (long i = f.groups[group].firstGlyphIndex; i < index; ++i) {
      add(f.glyph[i]);
    }
  }
  const std::vector<std::uint8_t>& bytes = group_data(f, group);
  const std::uint32_t at = offset + static_cast<std::uint32_t>(gy * ((g.width + 3) / 4) + gx / 4);
  if (at >= bytes.size()) {
    return false;
  }
  return ((bytes[at] >> ((3 - (gx & 3)) * 2)) & 0x3) != 0;  // every non-white value is painted
}

// Walks the string as the reader does: advance and kerning are added in 1/16
// pixel and snapped once per glyph. Calls `each` with the pen position.
template <typename Each>
void walk(const EpdFontData& f, const char* s, std::vector<std::string>* missing, Each each) {
  int pen = 0;
  int pending = 0;
  std::uint32_t before = 0;
  const char* at = s;
  while (true) {
    const char* start = at;
    std::uint32_t cp = next_codepoint(at);
    if (cp == 0) {
      break;
    }
    cp = ligature(f, cp, at);
    const long index = glyph_index(f, cp);
    if (index < 0) {
      if (missing != nullptr) {
        missing->push_back(std::string(start, static_cast<std::size_t>(at - start)));
      }
      pen += to_pixel(pending);
      pending = 0;
      before = 0;
      continue;
    }
    if (before != 0) {
      pen += to_pixel(pending + kerning(f, before, cp));
    }
    each(index, pen);
    pending = f.glyph[index].advanceX;
    before = cp;
  }
}

}  // namespace

HostCanvas::HostCanvas() : pixels_(static_cast<std::size_t>(kW * kH), 0) {}

void HostCanvas::set(int x, int y, Shade shade) {
  if (x >= 0 && y >= 0 && x < kW && y < kH) {
    pixels_[static_cast<std::size_t>(y * kW + x)] = static_cast<std::uint8_t>(shade);
  }
}

void HostCanvas::fill_rect(int x, int y, int w, int h, Shade shade) {
  for (int j = y; j < y + h; ++j) {
    for (int i = x; i < x + w; ++i) {
      set(i, j, shade);
    }
  }
}

namespace {
// Inside a box with round corners.
bool in_round(int i, int j, int x, int y, int w, int h, int r) {
  if (i < x || j < y || i >= x + w || j >= y + h) {
    return false;
  }
  r = std::max(0, std::min(r, std::min(w, h) / 2));
  const double cx = i + 0.5 < x + r ? x + r : (i + 0.5 > x + w - r ? x + w - r : i + 0.5);
  const double cy = j + 0.5 < y + r ? y + r : (j + 0.5 > y + h - r ? y + h - r : j + 0.5);
  const double dx = i + 0.5 - cx;
  const double dy = j + 0.5 - cy;
  return dx * dx + dy * dy <= static_cast<double>(r) * r;
}
}  // namespace

void HostCanvas::fill_round_rect(int x, int y, int w, int h, int radius, Shade shade) {
  for (int j = y; j < y + h; ++j) {
    for (int i = x; i < x + w; ++i) {
      if (in_round(i, j, x, y, w, h, radius)) {
        set(i, j, shade);
      }
    }
  }
}

void HostCanvas::frame(int x, int y, int w, int h, int radius, int lw) {
  for (int j = y; j < y + h; ++j) {
    for (int i = x; i < x + w; ++i) {
      if (in_round(i, j, x, y, w, h, radius) &&
          !in_round(i, j, x + lw, y + lw, w - 2 * lw, h - 2 * lw, std::max(0, radius - lw))) {
        set(i, j, Shade::Black);
      }
    }
  }
}

void HostCanvas::fill_polygon(const int* xs, const int* ys, int count, Shade shade) {
  int top = kH;
  int bottom = 0;
  for (int i = 0; i < count; ++i) {
    top = std::min(top, ys[i]);
    bottom = std::max(bottom, ys[i]);
  }
  for (int y = std::max(0, top); y <= std::min(kH - 1, bottom); ++y) {
    std::vector<double> crossings;
    for (int i = 0; i < count; ++i) {
      const int j = (i + 1) % count;
      const double y0 = ys[i];
      const double y1 = ys[j];
      const double yc = y + 0.5;
      if ((y0 <= yc && y1 > yc) || (y1 <= yc && y0 > yc)) {
        crossings.push_back(xs[i] + (yc - y0) / (y1 - y0) * (xs[j] - xs[i]));
      }
    }
    std::sort(crossings.begin(), crossings.end());
    for (std::size_t k = 0; k + 1 < crossings.size(); k += 2) {
      for (int x = static_cast<int>(std::ceil(crossings[k] - 0.5));
           x <= static_cast<int>(std::floor(crossings[k + 1] - 0.5)); ++x) {
        set(x, y, shade);
      }
    }
  }
}

void HostCanvas::text(Font font, int x, int y, const char* utf8, Shade shade) {
  const EpdFontData& f = data_of(font);
  // The screens place text by the design baseline; the reader's adapter does the same.
  const int baseline = y + pb::ui::font_box(font).ascent;
  const Shade ink = shade == Shade::White ? Shade::White : Shade::Black;
  walk(f, utf8, &missing, [&](long index, int pen) {
    const EpdGlyph& g = f.glyph[index];
    for (int gy = 0; gy < g.height; ++gy) {
      for (int gx = 0; gx < g.width; ++gx) {
        if (glyph_ink(f, index, gx, gy)) {
          set(x + pen + g.left + gx, baseline - g.top + gy, ink);
        }
      }
    }
  });
}

int HostCanvas::text_width(Font font, const char* utf8) {
  const EpdFontData& f = data_of(font);
  int low = 0;
  int high = 0;
  walk(f, utf8, nullptr, [&](long index, int pen) {
    const EpdGlyph& g = f.glyph[index];
    low = std::min(low, pen + g.left);
    high = std::max(high, pen + g.left + g.width);
  });
  return high - low;
}

std::vector<std::uint8_t> HostCanvas::one_bit() const {
  // 4 x 4 ordered dither for the two greys, as on a one-bit panel.
  static constexpr std::array<std::array<int, 4>, 4> kBayer = {
      {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}}};
  std::vector<std::uint8_t> out(pixels_.size());
  for (int y = 0; y < kH; ++y) {
    for (int x = 0; x < kW; ++x) {
      const auto shade = static_cast<Shade>(pixels_[static_cast<std::size_t>(y * kW + x)]);
      int ink = 0;  // sixteenths of ink
      if (shade == Shade::Black) {
        ink = 16;
      } else if (shade == Shade::Dark) {
        ink = 10;
      } else if (shade == Shade::Light) {
        ink = 5;
      }
      out[static_cast<std::size_t>(y * kW + x)] =
          ink > kBayer[static_cast<std::size_t>(y & 3)][static_cast<std::size_t>(x & 3)] ? 1 : 0;
    }
  }
  return out;
}

bool write_png(const std::string& path, const std::vector<std::uint8_t>& ink, int width,
               int height) {
  // Paper and ink as on the panel, not pure white and black.
  std::vector<std::uint8_t> raw;
  raw.reserve(static_cast<std::size_t>((width + 1) * height));
  for (int y = 0; y < height; ++y) {
    raw.push_back(0);
    for (int x = 0; x < width; ++x) {
      raw.push_back(ink[static_cast<std::size_t>(y * width + x)] != 0 ? 32 : 222);
    }
  }
  uLongf packed_size = compressBound(static_cast<uLong>(raw.size()));
  std::vector<std::uint8_t> packed(packed_size);
  if (compress2(packed.data(), &packed_size, raw.data(), static_cast<uLong>(raw.size()), 9) !=
      Z_OK) {
    return false;
  }
  packed.resize(packed_size);
  std::FILE* file = std::fopen(path.c_str(), "wb");
  if (file == nullptr) {
    return false;
  }
  const auto be32 = [](std::uint32_t v) {
    return std::array<std::uint8_t, 4>{
        static_cast<std::uint8_t>(v >> 24), static_cast<std::uint8_t>(v >> 16),
        static_cast<std::uint8_t>(v >> 8), static_cast<std::uint8_t>(v)};
  };
  const auto chunk = [&](const char* type, const std::vector<std::uint8_t>& body) {
    const auto size = be32(static_cast<std::uint32_t>(body.size()));
    std::fwrite(size.data(), 1, 4, file);
    std::fwrite(type, 1, 4, file);
    if (!body.empty()) {
      std::fwrite(body.data(), 1, body.size(), file);
    }
    uLong crc = crc32(0L, reinterpret_cast<const Bytef*>(type), 4);  // NOLINT
    if (!body.empty()) {
      crc = crc32(crc, body.data(), static_cast<uInt>(body.size()));
    }
    const auto tail = be32(static_cast<std::uint32_t>(crc));
    std::fwrite(tail.data(), 1, 4, file);
  };
  static constexpr std::array<std::uint8_t, 8> kSignature = {0x89, 'P',  'N',  'G',
                                                             '\r', '\n', 0x1A, '\n'};
  std::fwrite(kSignature.data(), 1, kSignature.size(), file);
  std::vector<std::uint8_t> header;
  for (const std::uint32_t v :
       {static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)}) {
    const auto bytes = be32(v);
    header.insert(header.end(), bytes.begin(), bytes.end());
  }
  header.insert(header.end(), {8, 0, 0, 0, 0});  // 8-bit grey, no interlace
  chunk("IHDR", header);
  chunk("IDAT", packed);
  chunk("IEND", {});
  return std::fclose(file) == 0;
}

std::string font_report() {
  std::string out;
  const std::array<std::pair<const char*, Font>, 6> fonts = {{{"S", Font::S},
                                                              {"M", Font::M},
                                                              {"Mb", Font::Mb},
                                                              {"L", Font::L},
                                                              {"Lb", Font::Lb},
                                                              {"XL", Font::XL}}};
  for (const auto& [name, font] : fonts) {
    const EpdFontData& f = data_of(font);
    const long h = glyph_index(f, 'H');
    char line[160];
    std::snprintf(line, sizeof line,
                  "%-2s reader: ascent %d, line %d, capital %d | screens assume: %d, %d, %d\n",
                  name, f.ascender, f.advanceY, h >= 0 ? f.glyph[h].top : 0,
                  pb::ui::font_box(font).ascent, pb::ui::font_box(font).line,
                  pb::ui::font_box(font).cap);
    out += line;
  }
  return out;
}

}  // namespace pbshots
