// Pocket Brain screens: the drawing surface they are written against.
// SPDX-License-Identifier: MIT
//
// The Pocket Habit screens are plain C++ with no reader code in them: they draw
// through this interface and receive taps as coordinates. The firmware maps it
// to the reader's renderer; on a computer the tests and tools/pbshots implement
// it, so every screen can be run and looked at without the device.
#pragma once

#include <cstdint>

namespace pb::ui {

inline constexpr int kScreenWidth = 480;
inline constexpr int kScreenHeight = 800;

// The reader's interface fonts: Ubuntu 8, 10 and 12 points, and Noto Sans 18 bold
// for the big numbers.
enum class Font : std::uint8_t { S, M, Mb, L, Lb, XL };

// One bit per pixel on the panel: the two greys are dither patterns.
enum class Shade : std::uint8_t { White, Black, Light, Dark };

// Ascent, line height and capital height of a font, in pixels.
struct FontBox {
  int ascent;
  int line;
  int cap;
};

constexpr FontBox font_box(Font font) noexcept {
  switch (font) {
    case Font::S:
      return {16, 20, 12};
    case Font::M:
    case Font::Mb:
      return {20, 25, 15};
    case Font::L:
    case Font::Lb:
      return {24, 30, 18};
    case Font::XL:
      break;
  }
  return {36, 47, 27};
}

class Canvas {
 public:
  virtual ~Canvas() = default;
  virtual void fill_rect(int x, int y, int w, int h, Shade shade) = 0;
  virtual void fill_round_rect(int x, int y, int w, int h, int radius, Shade shade) = 0;
  // A black outline drawn inside the box. Radius 0 is a plain rectangle.
  virtual void frame(int x, int y, int w, int h, int radius, int line_width) = 0;
  virtual void fill_polygon(const int* xs, const int* ys, int count, Shade shade) = 0;
  // `y` is the top of the line: the baseline sits font_box(font).ascent below.
  // Text is black or white; a grey shade draws black.
  virtual void text(Font font, int x, int y, const char* utf8, Shade shade) = 0;
  virtual int text_width(Font font, const char* utf8) = 0;
};

}  // namespace pb::ui
