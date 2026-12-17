// pbshots: a Canvas that draws into memory with the reader's own fonts.
// SPDX-License-Identifier: GPL-3.0-or-later
// Built against the reader's font layout header (LGPLv3, from EPDiy) and its font tables,
// which keep the fonts' own licences. GPLv3 here is the cautious choice, as for the firmware.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "pb/ui/canvas.hpp"

namespace pbshots {

class HostCanvas : public pb::ui::Canvas {
 public:
  HostCanvas();
  void fill_rect(int x, int y, int w, int h, pb::ui::Shade shade) override;
  void fill_round_rect(int x, int y, int w, int h, int radius, pb::ui::Shade shade) override;
  void frame(int x, int y, int w, int h, int radius, int line_width) override;
  void fill_polygon(const int* xs, const int* ys, int count, pb::ui::Shade shade) override;
  void text(pb::ui::Font font, int x, int y, const char* utf8, pb::ui::Shade shade) override;
  int text_width(pb::ui::Font font, const char* utf8) override;

  // One byte per pixel, 0 = paper, 1 = ink, after the greys became dither patterns.
  [[nodiscard]] std::vector<std::uint8_t> one_bit() const;
  // Characters asked for that a font does not have.
  std::vector<std::string> missing;

 private:
  void set(int x, int y, pb::ui::Shade shade);
  std::vector<std::uint8_t> pixels_;  // a Shade per pixel
};

// Writes an 8-bit grey PNG. `ink` holds 0 or 1 per pixel.
bool write_png(const std::string& path, const std::vector<std::uint8_t>& ink, int width,
               int height);

// The reader's real font measures, to compare with pb::ui::font_box.
std::string font_report();

}  // namespace pbshots
