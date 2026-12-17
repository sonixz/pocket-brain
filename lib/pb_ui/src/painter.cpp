// SPDX-License-Identifier: MIT
#include "painter.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace pb::ui {
namespace {

constexpr double kPi = 3.14159265358979323846;

int round_int(double v) { return static_cast<int>(std::lround(v)); }

// Removes the last UTF-8 character.
void drop_last(std::string& s) {
  while (!s.empty()) {
    const auto byte = static_cast<unsigned char>(s.back());
    s.pop_back();
    if ((byte & 0xC0U) != 0x80U) {
      return;
    }
  }
}

}  // namespace

void Painter::rect(int x, int y, int w, int h, Shade shade) { c_.fill_rect(x, y, w, h, shade); }

void Painter::rrect(int x, int y, int w, int h, int r, Shade shade) {
  c_.fill_round_rect(x, y, w, h, r, shade);
}

void Painter::frame(int x, int y, int w, int h, int r, int line_width) {
  c_.frame(x, y, w, h, r, line_width);
}

int Painter::tw(const std::string& s, Font f) { return c_.text_width(f, s.c_str()); }

void Painter::text(const std::string& s, int x, int y, Font f, Shade shade, Align align) {
  if (s.empty()) {
    return;
  }
  int left = x;
  if (align == Align::Right) {
    left = x - tw(s, f);
  } else if (align == Align::Center) {
    left = x - tw(s, f) / 2;
  }
  c_.text(f, left, y, s.c_str(), shade);
}

void Painter::ctext(const std::string& s, int cx, int top, int h, Font f, Shade shade) {
  const FontBox box = font_box(f);
  text(s, cx, round_int(top + h / 2.0 + box.cap / 2.0 - box.ascent), f, shade, Align::Center);
}

std::string Painter::fit(std::string s, Font f, int max) {
  if (tw(s, f) <= max) {
    return s;
  }
  while (s.size() > 1 && tw(s + "…", f) > max) {
    drop_last(s);
  }
  while (!s.empty() && s.back() == ' ') {
    s.pop_back();
  }
  return s + "…";
}

std::vector<std::string> Painter::wrap(const std::string& s, Font f, int max) {
  std::vector<std::string> out;
  std::string current;
  std::size_t at = 0;
  while (at <= s.size()) {
    const std::size_t space = std::min(s.find(' ', at), s.size());
    const std::string word = s.substr(at, space - at);
    at = space + 1;
    if (word.empty()) {
      continue;
    }
    std::string next = current;
    if (!next.empty()) {
      next += ' ';
    }
    next += word;
    if (tw(next, f) <= max) {
      current = next;
    } else {
      if (!current.empty()) {
        out.push_back(current);
      }
      current = word;
    }
  }
  if (!current.empty()) {
    out.push_back(current);
  }
  return out;
}

// A thick line: a square of `width` pixels moved along it. Done here, not by the canvas, so a
// computer and the reader draw the same pixels.
void Painter::stroke(int x1, int y1, int x2, int y2, int width, Shade shade) {
  const int steps = std::max(std::abs(x2 - x1), std::abs(y2 - y1));
  const int half = width / 2;
  for (int s = 0; s <= steps; ++s) {
    const double t = steps == 0 ? 0.0 : static_cast<double>(s) / steps;
    c_.fill_rect(round_int(x1 + (x2 - x1) * t) - half, round_int(y1 + (y2 - y1) * t) - half, width,
                 width, shade);
  }
}

void Painter::zone(int x, int y, int w, int h, std::function<void(int)> fn) {
  zones_.push_back(Zone{x, y, w, h, std::move(fn)});
}

void Painter::icon_check(int cx, int cy, int s, Shade shade) {
  const int width = std::max(3, s / 5);
  const int x1 = round_int(cx - s * 0.12);
  const int y1 = round_int(cy + s * 0.34);
  stroke(round_int(cx - s * 0.45), round_int(cy + s * 0.02), x1, y1, width, shade);
  stroke(x1, y1, round_int(cx + s * 0.48), round_int(cy - s * 0.34), width, shade);
}

void Painter::icon_play(int cx, int cy, int s, Shade shade) {
  const std::array<int, 3> xs = {round_int(cx - s * 0.35), round_int(cx + s * 0.5),
                                 round_int(cx - s * 0.35)};
  const std::array<int, 3> ys = {round_int(cy - s * 0.45), cy, round_int(cy + s * 0.45)};
  c_.fill_polygon(xs.data(), ys.data(), 3, shade);
}

void Painter::icon_stop(int cx, int cy, int s, Shade shade) {
  const int side = round_int(s * 0.8);
  c_.fill_rect(cx - side / 2, cy - side / 2, side, side, shade);
}

void Painter::icon_trend(int cx, int cy, int s, int direction) {
  if (direction == 0) {
    c_.fill_rect(cx - s / 2, cy - 1, s, 3, Shade::Black);
    return;
  }
  const int k = direction > 0 ? -1 : 1;
  const std::array<int, 3> xs = {cx, round_int(cx + s * 0.55), round_int(cx - s * 0.55)};
  const std::array<int, 3> ys = {round_int(cy + k * s * 0.5), round_int(cy - k * s * 0.45),
                                 round_int(cy - k * s * 0.45)};
  c_.fill_polygon(xs.data(), ys.data(), 3, Shade::Black);
}

void Painter::icon_back(int cx, int cy, int s) {
  const int dx = round_int(s * 0.25);
  const int dy = round_int(s * 0.5);
  stroke(cx + dx, cy - dy, cx - dx, cy, 3, Shade::Black);
  stroke(cx - dx, cy, cx + dx, cy + dy, 3, Shade::Black);
}

void Painter::button(int x, int y, int w, int h, const std::string& label, const ButtonLook& look,
                     std::function<void(int)> fn) {
  const bool solid = look.primary && !look.disabled;
  if (solid) {
    rrect(x, y, w, h, 10, Shade::Black);
  } else {
    rrect(x, y, w, h, 10, Shade::White);
    frame(x, y, w, h, 10, look.disabled ? 1 : 2);
  }
  const Shade ink = solid ? Shade::White : Shade::Black;
  if (look.icon != Icon::None) {
    const int total = tw(label, look.font) + 30;
    const int x0 = x + (w - total) / 2;
    if (look.icon == Icon::Play) {
      icon_play(x0 + 9, y + h / 2, 20, ink);
    } else {
      icon_stop(x0 + 9, y + h / 2, 20, ink);
    }
    const FontBox box = font_box(look.font);
    text(label, x0 + 30, round_int(y + h / 2.0 + box.cap / 2.0 - box.ascent), look.font, ink);
  } else {
    ctext(label, x + w / 2, y, h, look.font, ink);
  }
  if (fn && !look.disabled) {
    zone(x, y, w, h, std::move(fn));
  }
}

void Painter::choice(int x, int y, int w, int h, const std::string& label, Font f, bool on,
                     std::function<void(int)> fn) {
  if (on) {
    rrect(x, y, w, h, 12, Shade::Black);
  } else {
    frame(x, y, w, h, 12, 2);
  }
  ctext(label, x + w / 2, y, h, f, on ? Shade::White : Shade::Black);
  zone(x, y, w, h, std::move(fn));
}

void Painter::ellipse(double cx, double cy, double rx, double ry, double turn) {
  constexpr int kPoints = 16;
  std::array<int, kPoints> xs{};
  std::array<int, kPoints> ys{};
  for (int i = 0; i < kPoints; ++i) {
    const double a = 2 * kPi * i / kPoints;
    const double ex = rx * std::cos(a);
    const double ey = ry * std::sin(a);
    xs[static_cast<std::size_t>(i)] = round_int(cx + ex * std::cos(turn) - ey * std::sin(turn));
    ys[static_cast<std::size_t>(i)] = round_int(cy + ex * std::sin(turn) + ey * std::cos(turn));
  }
  c_.fill_polygon(xs.data(), ys.data(), kPoints, Shade::Black);
}

// A quadratic curve as a few thick segments.
void Painter::curve(double x0, double y0, double cx, double cy, double x1, double y1) {
  constexpr int kSteps = 6;
  int px = round_int(x0);
  int py = round_int(y0);
  for (int i = 1; i <= kSteps; ++i) {
    const double t = static_cast<double>(i) / kSteps;
    const double u = 1 - t;
    const int nx = round_int(u * u * x0 + 2 * u * t * cx + t * t * x1);
    const int ny = round_int(u * u * y0 + 2 * u * t * cy + t * t * y1);
    stroke(px, py, nx, ny, 3, Shade::Black);
    px = nx;
    py = ny;
  }
}

void Painter::avatar(int cx, int cy, int r, Mood mood, const std::string& asleep) {
  const bool closed = mood == Mood::Sleep || mood == Mood::Calm;
  const double lift =
      mood == Mood::Up ? -0.95 : (mood == Mood::Mid || mood == Mood::Calm ? -0.4 : 0.4);
  const double top = cy - r - r * 0.26;
  stroke(cx, cy - r + 2, cx, round_int(top), 3, Shade::Black);
  const double rx = r * 0.3;
  const double ry = r * 0.13;
  for (const int side : {1, -1}) {
    ellipse(cx + side * rx * std::cos(lift), top + rx * std::sin(lift), rx, ry, side * lift);
  }
  c_.fill_round_rect(cx - r, cy - r, 2 * r, 2 * r, r, Shade::Black);
  c_.fill_round_rect(cx - r + 3, cy - r + 3, 2 * r - 6, 2 * r - 6, r - 3, Shade::White);
  const double ex = r * 0.36;
  const double ey = cy - r * 0.1;
  for (const int side : {1, -1}) {
    const double x = cx + side * ex;
    if (closed) {
      const double er = r * 0.15;
      const double y = ey - r * 0.06;
      curve(x - er * 0.9, y + er * 0.45, x, y + er * 1.45, x + er * 0.9, y + er * 0.45);
    } else {
      const int dot = std::max(3, round_int(r * 0.09));
      c_.fill_round_rect(round_int(x) - dot, round_int(ey) - dot, 2 * dot, 2 * dot, dot,
                         Shade::Black);
    }
  }
  const double my = cy + r * 0.3;
  const double half = mood == Mood::Sleep ? r * 0.14 : r * 0.34;
  double bend = 0;
  if (mood == Mood::Up) {
    bend = r * 0.36;
  } else if (mood == Mood::Mid || mood == Mood::Calm) {
    bend = r * 0.14;
  } else if (mood == Mood::Low) {
    bend = -r * 0.05;
  }
  curve(cx - half, my, cx, my + bend, cx + half, my);
  if (mood == Mood::Sleep) {
    text(asleep, round_int(cx + r * 0.7), cy - r - 26, Font::S);
  }
}

}  // namespace pb::ui
