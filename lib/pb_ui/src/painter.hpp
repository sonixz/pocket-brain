// Pocket Brain screens: drawing helpers shared by the screens. Not a public header.
// SPDX-License-Identifier: MIT
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "pb/ui/canvas.hpp"

namespace pb::ui {

// A rectangle that reacts to a tap. The callback receives the tap's x.
struct Zone {
  int x, y, w, h;
  std::function<void(int)> fn;
};

enum class Align : std::uint8_t { Left, Center, Right };
enum class Icon : std::uint8_t { None, Play, Stop };
enum class Mood : std::uint8_t { Sleep, Low, Mid, Up, Calm };

struct ButtonLook {
  bool primary = false;
  bool disabled = false;
  Font font = Font::Mb;
  Icon icon = Icon::None;
};

class Painter {
 public:
  Painter(Canvas& canvas, std::vector<Zone>& zones) : c_(canvas), zones_(zones) {}

  void rect(int x, int y, int w, int h, Shade shade = Shade::Black);
  void rrect(int x, int y, int w, int h, int r, Shade shade = Shade::Black);
  void frame(int x, int y, int w, int h, int r = 0, int line_width = 2);
  void stroke(int x1, int y1, int x2, int y2, int width, Shade shade);
  int tw(const std::string& s, Font f);
  void text(const std::string& s, int x, int y, Font f = Font::M, Shade shade = Shade::Black,
            Align align = Align::Left);
  // Centred on a box, by capital height.
  void ctext(const std::string& s, int cx, int top, int h, Font f, Shade shade = Shade::Black);
  // Cut to `max` pixels, with an ellipsis.
  std::string fit(std::string s, Font f, int max);
  std::vector<std::string> wrap(const std::string& s, Font f, int max);
  void zone(int x, int y, int w, int h, std::function<void(int)> fn);

  void icon_check(int cx, int cy, int s, Shade shade);
  void icon_play(int cx, int cy, int s, Shade shade);
  void icon_stop(int cx, int cy, int s, Shade shade);
  void icon_trend(int cx, int cy, int s, int direction);
  void icon_back(int cx, int cy, int s);

  void button(int x, int y, int w, int h, const std::string& label, const ButtonLook& look,
              std::function<void(int)> fn);
  void choice(int x, int y, int w, int h, const std::string& label, Font f, bool on,
              std::function<void(int)> fn);
  // The companion: a round face with a two-leaf sprout. The leaves lift with readiness.
  void avatar(int cx, int cy, int r, Mood mood, const std::string& asleep);

 private:
  void ellipse(double cx, double cy, double rx, double ry, double turn);
  void curve(double x0, double y0, double cx, double cy, double x1, double y1);

  Canvas& c_;
  std::vector<Zone>& zones_;
};

}  // namespace pb::ui
