// Pocket Habit: the screens. Layout numbers are those of tools/pbmock, screen for screen.
// SPDX-License-Identifier: MIT
#include <algorithm>
#include <cmath>
#include <string>

#include "app_detail.hpp"
#include "painter.hpp"
#include "pb/ui/habit_app.hpp"

namespace pb::ui {

using pb::memory::HabitDef;
using pb::memory::HabitUnit;
using pb::memory::kGaugeCount;
using namespace detail;  // NOLINT(google-build-using-namespace): this library's own helpers

namespace {

constexpr int kW = kScreenWidth;
constexpr int kH = kScreenHeight;
constexpr int kMaxGoodTiles = 8;
constexpr int kMaxBadTiles = 4;

// Tile sizes: large for 4 good habits, medium for 6, small for 7 or 8. The small one keeps the
// name, today's value, the week's total and the action, and drops the day marks. The wide one is
// the first tile of an odd set: it has the day marks and two buttons, start and add.
struct TileLook {
  int h, name, val, bw, bh, by, icon;
  bool marks;
  int mx, my, ms, mp;
  int wk;
  bool two;
};
constexpr TileLook kLarge = {124, 9, 41, 64, 44, 38, 20, true, 12, 94, 16, 22, 92, false};
constexpr TileLook kMedium = {92, 8, 32, 60, 38, 30, 18, true, 12, 72, 12, 18, 67, false};
constexpr TileLook kSmall = {73, 5, 33, 54, 32, 34, 16, false, 0, 0, 0, 0, 8, false};
constexpr TileLook kWide = {73, 5, 33, 54, 32, 34, 16, true, 164, 42, 14, 20, 8, true};

const TileLook& look(char size) {
  switch (size) {
    case 'L':
      return kLarge;
    case 'M':
      return kMedium;
    case 'W':
      return kWide;
    default:
      return kSmall;
  }
}

Str offset(Str base, int by) { return static_cast<Str>(static_cast<int>(base) + by); }

Mood mood_of(const std::optional<int>& readiness) {
  if (!readiness) {
    return Mood::Sleep;
  }
  return *readiness >= 66 ? Mood::Up : (*readiness >= 45 ? Mood::Mid : Mood::Low);
}

int rounded(double v) { return static_cast<int>(std::lround(v)); }

std::string signed_text(int v) { return v > 0 ? "+" + std::to_string(v) : std::to_string(v); }

ButtonLook primary(Font font = Font::Mb, Icon icon = Icon::None, bool disabled = false) {
  ButtonLook b;
  b.primary = true;
  b.font = font;
  b.icon = icon;
  b.disabled = disabled;
  return b;
}

ButtonLook plain(Font font = Font::Mb, bool disabled = false) {
  ButtonLook b;
  b.font = font;
  b.disabled = disabled;
  return b;
}

}  // namespace

void HabitApp::draw_loading(Canvas& canvas, Lang lang) {
  canvas.fill_rect(0, 0, kW, kH, Shade::White);
  std::vector<Zone> none;
  Painter p(canvas, none);
  p.text("Pocket Habit", kW / 2, 340, Font::Lb, Shade::Black, Align::Center);
  p.text(text(lang, Str::loading), kW / 2, 388, Font::M, Shade::Black, Align::Center);
}

void HabitApp::draw(Canvas& canvas) {
  zones_.clear();
  // A page whose subject is gone shows Today, never an empty page.
  if ((screen_ == Screen::Routine && !routine_) || (screen_ == Screen::Focus && !today_.running) ||
      (screen_ == Screen::Rate && !rating_)) {
    screen_ = Screen::Today;
  }
  canvas.fill_rect(0, 0, kW, kH, Shade::White);
  Painter p(canvas, zones_);
  switch (screen_) {
    case Screen::NoClock:
      draw_no_clock(p);
      break;
    case Screen::Today:
      draw_today(p);
      if (sheet_) {
        draw_sheet(p);
      }
      break;
    case Screen::Routine:
      draw_routine(p);
      break;
    case Screen::CheckIn:
      draw_checkin(p);
      break;
    case Screen::Focus:
      draw_focus(p);
      break;
    case Screen::Rate:
      draw_rate(p);
      break;
    case Screen::Trends:
      draw_trends(p);
      break;
  }
}

void HabitApp::draw_no_clock(Painter& p) {
  p.text("Pocket Habit", 16, 13, Font::Lb);
  p.rect(0, 54, kW, 2);
  p.text(t(Str::clockNotSet), kW / 2, 320, Font::Lb, Shade::Black, Align::Center);
  int y = 372;
  for (const std::string& line : p.wrap(t(Str::clockHint), Font::M, 420)) {
    p.text(line, kW / 2, y, Font::M, Shade::Black, Align::Center);
    y += 30;
  }
}

void HabitApp::draw_tabs(Painter& p, bool trends) {
  p.rect(0, 736, kW, 2);
  for (int i = 0; i < 2; ++i) {
    const bool on = (i == 1) == trends;
    const int x = i * 240;
    if (on) {
      p.rect(x, 738, 240, 62, Shade::Black);
    }
    p.ctext(t(i == 0 ? Str::today : Str::trends), x + 120, 738, 62, on ? Font::Mb : Font::M,
            on ? Shade::White : Shade::Black);
    p.zone(x, 736, 240, 64, [this, i](int) { go(i == 0 ? Screen::Today : Screen::Trends); });
  }
}

// ---- Today -----------------------------------------------------------------------------------

void HabitApp::draw_today(Painter& p) {
  p.icon_back(26, 28, 20);
  p.zone(0, 0, 60, 56, [this](int) { close_ = true; });
  p.text(t(Str::today), 52, 13, Font::Lb);
  p.text(clock_text(), 464, 19, Font::S, Shade::Black, Align::Right);
  p.rect(0, 54, kW, 2);

  const pb::memory::DaySummary& day = hist_.days[sz(last_)];
  const std::optional<int> rd = day.readiness;
  p.frame(16, 68, 448, 160, 12, 2);
  if (!has_row()) {
    if (avatar_) {
      p.avatar(72, 156, 36, Mood::Sleep, t(Str::asleep));
    }
    const int x = avatar_ ? 136 : 32;
    // A day without a check-in still ends with the evening routine.
    const bool morning = clock() < 18 * 60 || today_.evening_done;
    p.text(t(morning ? Str::hello_m : Str::hello_e), x, 82, Font::Lb);
    p.text(p.fit(fmt(t(Str::routineInfo), {std::to_string(build_steps(morning).size())}), Font::S,
                 448 - x),
           x, 118, Font::S);
    p.button(x, 152, 448 - x - 112, 56, t(morning ? Str::morningRoutine : Str::eveningRoutine),
             primary(), [this, morning](int) { start_routine(morning); });
    p.button(448 - 104, 152, 104, 56, t(Str::quick), plain(), [this](int) { open_checkin(); });
  } else {
    p.zone(16, 68, 448, 160, [this](int) { open_checkin(); });
    int x = 32;
    const bool evening = clock() >= 18 * 60 && !today_.evening_done;
    if (avatar_) {
      if (evening) {
        p.avatar(66, 124, 28, mood_of(rd), t(Str::asleep));
      } else {
        p.avatar(70, 136, 34, mood_of(rd), t(Str::asleep));
      }
      x = 122;
    }
    p.text(rd ? std::to_string(*rd) : "—", x, 78, Font::XL);
    p.text(t(Str::readiness), x, 124, Font::M);
    const std::optional<double> past = readiness_average();
    if (rd && past && !evening) {
      const int d = *rd - rounded(*past);
      p.icon_trend(40, 184, 14, d > 0 ? 1 : (d < 0 ? -1 : 0));
      p.text(p.fit(signed_text(d) + " " + fmt(t(Str::vsAvg), {std::to_string(rounded(*past))}),
                   Font::S, 182),
             54, 174, Font::S);
    }
    if (evening) {
      p.button(28, 166, 204, 50, t(Str::eveningRoutine), primary(),
               [this](int) { start_routine(false); });
    } else {
      // One line of context: a pain, else the gauge furthest under its average, else the check-in.
      int low = -1;
      double low_by = 0;
      for (int g = 0; g < static_cast<int>(kGaugeCount); ++g) {
        const std::optional<double> v = gauge(last_, g);
        const std::optional<double> avg = gauge_average(g);
        if (!v || !avg || *v - *avg > -0.8) {
          continue;
        }
        if (low < 0 || *v - *avg < low_by) {
          low = g;
          low_by = *v - *avg;
        }
      }
      std::string line;
      const int place = today_.pain_place.value_or(0);
      if (place > 0) {
        const std::string where = lower_first(t(offset(Str::painOpts0, place)));
        const int level = today_.pain.value_or(0);
        line = level > 0 ? fmt(t(Str::painToday), {where, std::to_string(level)})
                         : fmt(t(Str::painTodayNoLevel), {where});
      } else if (low >= 0) {
        line = fmt(t(Str::attention), {t(offset(Str::g_sleep, low))});
      } else if (day.checkins > 1) {
        line = fmt(t(Str::checkinsToday), {std::to_string(day.checkins)});
      } else if (day.last_checkin >= 0) {
        line = fmt(t(Str::checkinAt), {hhmm(day.last_checkin)});
      }
      p.text(p.fit(line, Font::S, 200), 32, 198, Font::S);
    }
    p.rect(242, 84, 1, 128);
    for (int i = 0; i < static_cast<int>(kGaugeCount); ++i) {
      const int y = 79 + i * 23;
      const std::optional<double> v = gauge(last_, i);
      p.text(t(offset(Str::g_sleep, i)), 254, y, Font::S);
      // The reader's font is wider than the simulator's: the bars start after "Motivation".
      p.rect(350, y + 6, 80, 10, Shade::Light);
      if (v) {
        p.rect(350, y + 6, rounded(*v * 8), 10);
      }
      p.text(v ? std::to_string(rounded(*v)) : "—", 452, y, Font::S, Shade::Black, Align::Right);
    }
  }

  p.text(t(Str::goodHabits), 16, 236, Font::Mb);
  const int monday = last_ - weekday(last_);
  p.text(fmt(t(Str::weekOf), {day_month(monday)}), 464, 240, Font::S, Shade::Black, Align::Right);
  const int count = std::min(kMaxGoodTiles, static_cast<int>(good_.size()));
  const bool wide = count % 2 == 1;
  const int slots = count + (wide ? 1 : 0);
  const char size = slots <= 4 ? 'L' : (slots <= 6 ? 'M' : 'S');
  const int pitch = look(size).h + (size == 'L' ? 8 : (size == 'M' ? 6 : 4));
  for (int i = 0; i < count; ++i) {
    const int j = wide && i > 0 ? i + 1 : i;
    if (wide && i == 0) {
      draw_tile(p, good_[sz(i)], 16, 266, 448, 'W');
    } else {
      draw_tile(p, good_[sz(i)], 16 + (j % 2) * 228, 266 + (j / 2) * pitch, 220, size);
    }
  }

  const int by = 266 + (slots / 2) * pitch + (size == 'L' ? 6 : 2);
  const int bad_count = std::min(kMaxBadTiles, static_cast<int>(bad_.size()));
  if (bad_count > 0) {
    const int gap = bad_count > 3 ? 4 : 6;
    const int bw = (448 - (bad_count - 1) * gap) / bad_count;
    // A day without: something was logged for the bad habits, and none is above zero.
    int free_days = 0;
    for (int i = std::max(0, monday); i <= last_; ++i) {
      bool any_known = false;
      bool any_above = false;
      for (const int h : bad_) {
        any_known = any_known || known(h, i);
        any_above = any_above || value(h, i) > 0;
      }
      free_days += any_known && !any_above ? 1 : 0;
    }
    p.text(t(Str::badHabits), 16, by, Font::Mb);
    p.text(fmt(t(Str::badWeek), {std::to_string(free_days)}), 464, by + 4, Font::S, Shade::Black,
           Align::Right);
    for (int i = 0; i < bad_count; ++i) {
      draw_bad_tile(p, bad_[sz(i)], 16 + i * (bw + gap), by + 28, bw);
    }
  }
  draw_bar(p);
  draw_tabs(p, false);
}

void HabitApp::draw_tile(Painter& p, int habit, int x, int y, int w, char size) {
  const TileLook& L = look(size);
  const HabitDef& h = habits_[sz(habit)];
  const int v = value(habit, last_);
  const bool running = running_habit() == habit;
  const bool focus = today_.priority == h.key;
  const int monday = last_ - weekday(last_);
  int week = 0;
  int days = 0;
  for (int d = 0; d < 7; ++d) {
    const int i = monday + d;
    if (i > last_ || i < 0) {
      continue;
    }
    const int dv = value(habit, i);
    if (dv > 0) {
      week += dv;
      ++days;
    }
    if (!L.marks) {
      continue;
    }
    const int sx = x + L.mx + d * L.mp;
    const int sy = y + L.my;
    const int q = L.ms;
    if (dv > 0) {
      p.rect(sx, sy, q, q);
    } else if (known(habit, i)) {
      p.frame(sx, sy, q, q, 0, 1);
    } else {
      p.rect(sx + q / 2 - 2, sy + q / 2 - 2, 4, 4);
    }
    if (i == last_) {
      p.rect(sx, sy + q + 3, q, size == 'L' ? 3 : 2);
    }
  }
  const std::string wk =
      h.unit == HabitUnit::Minutes
          ? minutes_text(week)
          : (h.unit == HabitUnit::Count ? std::to_string(week) : std::to_string(days) + "/7");
  p.frame(x, y, w, L.h, 12, focus ? 4 : 2);
  const std::string label = name(habit);
  const std::string tag = size != 'S' && focus ? t(Str::focusTag) : "";
  const int room = size == 'S' ? w - 32 - p.tw(wk, Font::S) : (tag.empty() ? w - 24 : w - 96);
  p.text(p.fit(label, Font::Mb, room), x + 12, y + L.name, Font::Mb);
  if (!tag.empty() && size == 'W') {
    p.text(tag, x + 26 + p.tw(label, Font::Mb), y + L.name + 4, Font::S);
  } else if (!tag.empty()) {
    p.text(tag, x + w - 12, y + L.name + (size == 'M' ? 2 : 3), Font::S, Shade::Black,
           Align::Right);
  }
  p.text(wk, x + w - 12, y + L.wk, Font::S, Shade::Black, Align::Right);

  std::string val;
  if (running) {
    val = minutes_text(elapsed());
  } else if (!known(habit, last_)) {
    val = "—";
  } else if (h.unit == HabitUnit::Minutes) {
    val = minutes_text(v);
  } else if (h.unit == HabitUnit::Count) {
    val = std::to_string(v);
  } else {
    val = t(v != 0 ? Str::done : Str::no);
  }
  if (running) {
    p.icon_play(x + 22, y + L.val + 15, 18, Shade::Black);
    p.text(val, x + 40, y + L.val, Font::Lb);
  } else {
    p.text(val, x + 12, y + L.val, Font::Lb);
  }

  // The same two gestures on every tile: the button adds one step (+10 minutes, +1, or done),
  // and the rest of the tile opens the sheet with the timer and the other amounts.
  const bool sessions = pb::memory::habit_has_sessions(h);
  const int bx = x + w - L.bw - 12;
  const int by = y + L.by;
  const bool two = L.two && sessions;
  const int bx2 = bx - L.bw - 8;
  p.zone(x, y, w, L.h, [this, habit](int) { open_tile(habit); });
  if (h.unit == HabitUnit::YesNo && v == 0) {
    p.rrect(bx, by, L.bw, L.bh, 10, Shade::White);
    p.frame(bx, by, L.bw, L.bh, 10, 2);
  } else {
    p.rrect(bx, by, L.bw, L.bh, 10, Shade::Black);
  }
  const int cx = bx + L.bw / 2;
  const int cy = by + L.bh / 2;
  const Font big = size == 'L' ? Font::Lb : Font::Mb;
  if (running && !two) {
    p.icon_stop(cx, cy, L.icon, Shade::White);
  } else if (h.unit == HabitUnit::Minutes && h.step > 0) {
    p.ctext("+" + std::to_string(h.step), cx, by, L.bh, big, Shade::White);
  } else if (sessions) {
    p.icon_play(cx, cy, L.icon, Shade::White);
  } else if (h.unit == HabitUnit::Minutes) {
    p.ctext("+", cx, by - 1, L.bh, Font::Lb, Shade::White);
  } else if (h.unit == HabitUnit::Count) {
    p.ctext("+1", cx, by, L.bh, big, Shade::White);
  } else if (v != 0) {
    p.icon_check(cx, cy, L.icon + 2, Shade::White);
  }
  p.zone(bx - 6, y, L.bw + 18, L.h, [this, habit](int) { tap_tile(habit); });
  if (two) {
    p.rrect(bx2, by, L.bw, L.bh, 10, Shade::Black);
    if (running) {
      p.icon_stop(bx2 + L.bw / 2, cy, L.icon, Shade::White);
    } else {
      p.icon_play(bx2 + L.bw / 2, cy, L.icon, Shade::White);
    }
    p.zone(bx2 - 4, y, L.bw + 6, L.h, [this, habit](int) { start_tile(habit); });
  }
}

// A bad habit: a compact tile. One tap adds one, or marks the day.
void HabitApp::draw_bad_tile(Painter& p, int habit, int x, int y, int w) {
  const HabitDef& h = habits_[sz(habit)];
  const int v = value(habit, last_);
  const bool is_known = known(habit, last_);
  const bool minutes = h.unit == HabitUnit::Minutes;
  const bool yes_no = h.unit == HabitUnit::YesNo;
  int week = 0;
  for (int i = std::max(0, last_ - weekday(last_)); i <= last_; ++i) {
    week += yes_no ? (value(habit, i) > 0 ? 1 : 0) : value(habit, i);
  }
  p.frame(x, y, w, 64, 10, 2);
  const std::string wk = minutes ? short_minutes(week) : std::to_string(week);
  p.text(p.fit(name(habit), Font::S, w - 18 - p.tw(wk, Font::S)), x + 6, y + 6, Font::S);
  p.text(wk, x + w - 7, y + 6, Font::S, Shade::Black, Align::Right);
  std::string val = "—";
  if (is_known) {
    val =
        yes_no ? t(v != 0 ? Str::yes : Str::no) : (minutes ? short_minutes(v) : std::to_string(v));
  }
  p.text(val, x + 7, y + (minutes ? 30 : 27), minutes ? Font::Mb : Font::Lb);
  const int bx = x + w - 45;
  const int top = y + 29;
  if (yes_no && v == 0) {
    p.rrect(bx, top, 38, 28, 8, Shade::White);
    p.frame(bx, top, 38, 28, 8, 2);
  } else {
    p.rrect(bx, top, 38, 28, 8, Shade::Black);
  }
  if (h.unit == HabitUnit::Count) {
    p.ctext("+1", bx + 19, top, 28, Font::Mb, Shade::White);
  } else if (minutes && h.step > 0) {
    p.ctext("+" + std::to_string(h.step), bx + 19, top, 28, Font::S, Shade::White);
  } else if (minutes) {
    p.ctext("+", bx + 19, top - 1, 28, Font::Lb, Shade::White);
  } else if (v != 0) {
    p.icon_check(bx + 19, top + 14, 16, Shade::White);
  }
  p.zone(x, y, w, 64, [this, habit](int) { open_tile(habit); });
  p.zone(bx - 4, y, 49, 64, [this, habit](int) { tap_tile(habit); });
}

// The line under the tiles: the last entry with its Undo, or a message.
void HabitApp::draw_bar(Painter& p) {
  p.frame(16, 676, 448, 50, 10, 1);
  if (!bar_.empty()) {
    p.text(p.fit(bar_, Font::S, 424), 28, 691, Font::S);
    return;
  }
  if (undo_.empty()) {
    p.text(p.fit(t(Str::barHint), Font::S, 424), 28, 691, Font::S);
    return;
  }
  const UndoEntry& top = undo_.back();
  const std::string tail = top.satisfaction > 0
                               ? std::string(t(offset(Str::satTag1, top.satisfaction - 1)))
                               : hhmm(top.time);
  p.text(
      p.fit(name(top.habit) + " " + delta_text(top.habit, top.delta) + " · " + tail, Font::M, 304),
      28, 688, Font::M);
  p.button(340, 681, 118, 40, t(Str::undo), plain(), [this](int) { undo_last(); });
}

// ---- Minutes: a sheet over the Today page ----------------------------------------------------

void HabitApp::draw_sheet(Painter& p) {
  if (!sheet_) {
    return;
  }
  const int habit = sheet_->habit;
  const HabitDef& h = habits_[sz(habit)];
  const bool sessions = pb::memory::habit_has_sessions(h);
  const int y0 = sessions ? 340 : 414;
  const int a0 = 340;
  const int v = value(habit, last_);
  const int pending = sheet_->pending;
  int n = 0;
  for (const pb::memory::Session& s : today_.sessions) {
    n += s.habit == h.key ? 1 : 0;
  }
  p.zone(0, 0, kW, kH, [this](int) { sheet_.reset(); });
  p.rrect(0, y0, kW, kH - y0 + 30, 20, Shade::Black);
  p.rrect(0, y0 + 3, kW, kH - y0 + 30, 18, Shade::White);
  p.zone(0, y0, kW, kH - y0, [](int) {});
  p.text(name(habit), 24, y0 + 18, Font::Lb);
  p.text(
      fmt(t(Str::todayTotal), {minutes_text(v)}) +
          (n > 0 ? " · " + std::to_string(n) + " " + t(n > 1 ? Str::sessionMany : Str::sessionOne)
                 : ""),
      456, y0 + 24, Font::S, Shade::Black, Align::Right);
  p.rect(24, y0 + 58, 432, 1);
  const bool busy = today_.running.has_value();
  if (sessions) {
    const std::array<int, 2> presets = pb::memory::habit_presets(h);
    if (presets[0] > 0) {
      const std::array<int, 3> lengths = {presets[0], presets[1], 0};
      for (int i = 0; i < 3; ++i) {
        const int m = lengths[sz(i)];
        p.button(22 + i * 148, y0 + 70, 140, 64,
                 m > 0 ? std::to_string(m) + " " + t(Str::min) : std::string(t(Str::open)),
                 primary(Font::Mb, Icon::Play, busy),
                 [this, habit, m](int) { begin_session(habit, m); });
      }
    } else {
      p.button(22, y0 + 70, 436, 64, t(Str::startSession), primary(Font::Lb, Icon::Play, busy),
               [this, habit](int) { begin_session(habit, 0); });
    }
  }
  std::string hint = t(Str::addMinutes);
  if (sessions) {
    const int other = running_habit();
    const std::string running = today_.running ? today_.running->habit : std::string();
    hint = busy ? fmt(t(Str::timerBusy), {other >= 0 ? name(other) : running})
                : std::string(t(Str::orAdd));
  }
  p.text(p.fit(hint, Font::S, 436), 240, a0 + 144, Font::S, Shade::Black, Align::Center);
  p.text("+" + minutes_text(pending), 240, a0 + 164, Font::XL, Shade::Black, Align::Center);
  p.text(fmt(t(Str::afterAdd), {minutes_text(v + pending)}), 240, a0 + 214, Font::S, Shade::Black,
         Align::Center);
  constexpr std::array<int, 4> kAmounts = {5, 15, 30, 60};
  for (int i = 0; i < 4; ++i) {
    const int m = kAmounts[sz(i)];
    p.button(22 + i * 112, a0 + 244, 100, 64, "+" + std::to_string(m), plain(Font::Lb),
             [this, m, v](int) {
               if (sheet_) {
                 sheet_->pending = std::min(1440 - v, sheet_->pending + m);
               }
             });
  }
  p.button(22, a0 + 318, 100, 48, "-5", plain(Font::Mb, pending < 5), [this](int) {
    if (sheet_) {
      sheet_->pending = std::max(0, sheet_->pending - 5);
    }
  });
  p.button(134, a0 + 318, 100, 48, t(Str::clear), plain(Font::Mb, pending == 0), [this](int) {
    if (sheet_) {
      sheet_->pending = 0;
    }
  });
  p.button(22, 720, 150, 60, t(Str::close), plain(), [this](int) { sheet_.reset(); });
  p.button(
      184, 720, 274, 60,
      pending > 0 ? fmt(t(Str::saveAmount), {minutes_text(pending)}) : std::string(t(Str::save)),
      primary(Font::Mb, Icon::None, pending == 0), [this, habit](int) {
        if (!sheet_) {
          return;
        }
        const int minutes = sheet_->pending;
        sheet_.reset();
        if (pb::memory::habit_rates_sessions(habits_[sz(habit)])) {
          // Time already spent on a habit that asks how it went: a session after the fact.
          record_session(habit, minutes, std::max(0, clock() - minutes), false);
        } else {
          log_habit(habit, minutes);
        }
      });
}

// ---- A running session: a calm screen that changes once a minute -----------------------------

void HabitApp::draw_focus(Painter& p) {
  if (!today_.running) {
    return;
  }
  const pb::memory::RunningSession& c = *today_.running;
  const int habit = running_habit();
  const int el = elapsed();
  const bool calm = habit >= 0 && pb::memory::habit_presets(habits_[sz(habit)])[0] > 0;
  p.text(habit >= 0 ? name(habit) : c.habit, 240, 84, Font::Lb, Shade::Black, Align::Center);
  p.text(fmt(t(Str::since), {hhmm(c.start.hour * 60 + c.start.minute)}), 240, 120, Font::S,
         Shade::Black, Align::Center);
  if (avatar_) {
    p.avatar(240, 240, 52, calm ? Mood::Calm : Mood::Mid, t(Str::asleep));
  }
  p.text(minutes_text(el), 240, 322, Font::XL, Shade::Black, Align::Center);
  int below = 0;
  if (c.target > 0) {
    const int bw = (448 - (c.target - 1) * 6) / c.target;
    const int x0 = 16 + (448 - (c.target * (bw + 6) - 6)) / 2;
    for (int i = 0; i < c.target; ++i) {
      if (i < el) {
        p.rect(x0 + i * (bw + 6), 420, bw, 30);
      } else {
        p.frame(x0 + i * (bw + 6), 420, bw, 30, 0, 1);
      }
    }
    below = 462;
    p.text(el >= c.target ? fmt(t(Str::targetDone), {minutes_text(c.target)})
                          : fmt(t(Str::targetLeft), {std::to_string(el), minutes_text(c.target)}),
           240, below, Font::S, Shade::Black, Align::Center);
  } else {
    const int done = el / 5;
    const int rows = std::clamp((done + 1 + 11) / 12, 1, 5);
    for (int i = 0; i < rows * 12; ++i) {
      const int x = 20 + (i % 12) * 37;
      const int y = 420 + (i / 12) * 28;
      if (i < done) {
        p.rect(x, y, 32, 22);
      } else {
        p.frame(x, y, 32, 22, 0, 1);
      }
    }
    below = 420 + rows * 28 + 6;
    p.text(t(Str::blockHint), 240, below, Font::S, Shade::Black, Align::Center);
  }
  p.text(t(calm ? Str::focusCalm : Str::focusWork), 240, below + 40, Font::M, Shade::Black,
         Align::Center);
  p.button(16, 636, 448, 72, t(Str::endSession), primary(Font::Lb, Icon::Stop),
           [this](int) { end_session(); });
  p.button(16, 724, 216, 60, t(Str::discard), plain(), [this](int) { discard_session(); });
  p.button(248, 724, 216, 60, t(Str::keepRunning), plain(), [this](int) { go(Screen::Today); });
}

// After a session that asks for it: one question, three answers.
void HabitApp::draw_rate(Painter& p) {
  if (!rating_) {
    return;
  }
  p.text(name(rating_->habit) + " · " + minutes_text(rating_->minutes), 240, 84, Font::Lb,
         Shade::Black, Align::Center);
  if (avatar_) {
    p.avatar(240, 204, 44, Mood::Mid, t(Str::asleep));
  }
  int y = 270;
  for (const std::string& line : p.wrap(t(Str::q_satisfied), Font::Lb, 440)) {
    p.text(line, 240, y, Font::Lb, Shade::Black, Align::Center);
    y += 32;
  }
  for (int i = 0; i < 3; ++i) {
    const int v = 3 - i;
    p.choice(16, 366 + i * 100, 448, 88, t(offset(Str::sat1, v - 1)), Font::Lb, false,
             [this, v](int) { finish_rating(v); });
  }
  p.button(16, 724, 448, 60, t(Str::skip), plain(), [this](int) { finish_rating(0); });
}

// ---- Quick check-in: the six gauges on one page ----------------------------------------------

void HabitApp::draw_checkin(Painter& p) {
  p.text(t(Str::checkin), 16, 13, Font::Lb);
  p.text(clock_text(), 464, 19, Font::S, Shade::Black, Align::Right);
  p.rect(0, 54, kW, 2);
  p.text(p.fit(t(Str::checkinIntro), Font::S, 448), 16, 62, Font::S);
  constexpr int kTop = 26;
  constexpr int kCell = 44;
  int answered = 0;
  for (int i = 0; i < static_cast<int>(kGaugeCount); ++i) {
    const int y = 86 + i * 94;
    const int v = draft_[sz(i)];
    answered += v != kNone ? 1 : 0;
    p.text(t(offset(Str::g_sleep, i)), 16, y, Font::Mb);
    p.text(v == kNone ? "—" : std::to_string(v) + " / 10", 464, y, Font::Mb, Shade::Black,
           Align::Right);
    for (int n = 1; n <= 10; ++n) {
      const int x = 16 + (n - 1) * 45;
      const bool on = v != kNone && n <= v;
      if (on) {
        p.rect(x, y + kTop, 42, kCell, Shade::Black);
      } else {
        p.frame(x, y + kTop, 42, kCell, 0, 1);
      }
      p.ctext(std::to_string(n), x + 21, y + kTop, kCell, Font::S,
              on ? Shade::White : Shade::Black);
    }
    p.zone(0, y + kTop - 6, kW, kCell + 12, [this, i](int px) {
      const int n = std::clamp((px - 16) / 45 + 1, 1, 10);
      draft_[sz(i)] = draft_[sz(i)] == n ? kNone : n;
    });
    p.text(t(offset(Str::a_sleep0, 2 * i)), 16, y + kTop + kCell + 2, Font::S);
    p.text(t(offset(Str::a_sleep0, 2 * i + 1)), 464, y + kTop + kCell + 2, Font::S, Shade::Black,
           Align::Right);
  }
  p.rect(0, 656, kW, 2);
  if (const std::optional<int> rd = readiness_of(draft_); rd.has_value()) {
    p.text(t(Str::readiness), 16, 678, Font::M);
    p.text(std::to_string(*rd), 16 + p.tw(t(Str::readiness), Font::M) + 12, 664, Font::XL);
  } else {
    const int left = static_cast<int>(pb::memory::kMinGaugesForReadiness) - answered;
    p.text(left == 1 ? std::string(t(Str::needOne)) : fmt(t(Str::needMore), {std::to_string(left)}),
           16, 678, Font::S);
  }
  p.button(16, 724, 150, 60, t(Str::cancel), plain(), [this](int) { go(Screen::Today); });
  p.button(178, 724, 286, 60, t(Str::save), primary(Font::Mb, Icon::None, answered == 0),
           [this](int) { save_checkin(); });
}

// ---- Guided routines: one question per screen ------------------------------------------------

void HabitApp::draw_routine(Painter& p) {
  if (!routine_) {
    return;
  }
  Routine& r = *routine_;
  const int n = static_cast<int>(r.steps.size());
  if (r.step >= n) {
    draw_routine_summary(p);
    return;
  }
  const Step st = r.steps[sz(r.step)];
  const int ans = r.answers[sz(r.step)];
  p.icon_back(26, 28, 20);
  p.zone(0, 0, 60, 56, [this](int) { routine_back(); });
  p.text(t(r.morning ? Str::morningRoutine : Str::eveningRoutine), 52, 15, Font::Mb);
  p.text(std::to_string(r.step + 1) + "/" + std::to_string(n), 464, 15, Font::Mb, Shade::Black,
         Align::Right);
  const int sw = (448 - (n - 1) * 4) / n;
  for (int i = 0; i < n; ++i) {
    p.rect(16 + i * (sw + 4), 58, sw, 6, i <= r.step ? Shade::Black : Shade::Light);
  }
  int qy = 120;
  if (avatar_) {
    const std::optional<int> rd = readiness_of(routine_gauges());
    p.avatar(240, 152, 44, rd ? mood_of(rd) : Mood::Mid, t(Str::asleep));
    qy = 214;
  }
  const std::string hello =
      r.step == 0 ? std::string(t(r.morning ? Str::hello_m : Str::hello_e)) + " " : "";
  const std::vector<std::string> lines = p.wrap(hello + step_question(st), Font::Lb, 440);
  for (std::size_t i = 0; i < lines.size() && i < 3; ++i) {
    p.text(lines[i], 240, qy + static_cast<int>(i) * 32, Font::Lb, Shade::Black, Align::Center);
  }
  p.text(p.fit(step_context(st, r.step), Font::S, 448), 240, 320, Font::S, Shade::Black,
         Align::Center);
  const int ay = 356;
  const auto answer = [this](int v) { return [this, v](int) { routine_answer(v); }; };
  switch (st.type) {
    case StepType::Hours:
      for (int i = 0; i < 5; ++i) {
        const int v = 5 + i;
        p.choice(16 + i * 91, ay, 84, 96, v == 5 ? "<6" : (v == 9 ? "9+" : std::to_string(v)),
                 Font::XL, ans == v, answer(v));
      }
      p.text(t(Str::hoursUnit), 240, ay + 106, Font::S, Shade::Black, Align::Center);
      break;
    case StepType::Scale:
    case StepType::Rating:
    case StepType::PainLevel: {
      for (int v = 1; v <= 10; ++v) {
        p.choice(16 + ((v - 1) % 5) * 91, ay + ((v - 1) / 5) * 104, 84, 96, std::to_string(v),
                 Font::XL, ans == v, answer(v));
      }
      Str low = Str::a_day0;
      if (st.type == StepType::Scale) {
        low = offset(Str::a_sleep0, 2 * st.gauge);
      } else if (st.type == StepType::PainLevel) {
        low = Str::a_pain0;
      }
      p.text(std::string("1 : ") + t(low), 16, ay + 210, Font::S);
      p.text(std::string("10 : ") + t(offset(low, 1)), 464, ay + 210, Font::S, Shade::Black,
             Align::Right);
      break;
    }
    case StepType::Count: {
      const bool more = st.day == 0 && value(st.habit, last_) != 0;
      for (int v = 0; v <= 4; ++v) {
        std::string label = t(more ? Str::nothing : Str::no);
        if (v == 4) {
          label = "4+";
        } else if (v > 0) {
          label = (more ? "+" : "") + std::to_string(v);
        }
        p.choice(16 + v * 91, ay, 84, 96, label, v == 0 ? Font::Mb : Font::XL, ans == v, answer(v));
      }
      break;
    }
    case StepType::Minutes: {
      const bool more = value(st.habit, last_) != 0;
      constexpr std::array<int, 6> kAmounts = {0, 15, 30, 45, 60, 90};
      for (int i = 0; i < 6; ++i) {
        const int v = kAmounts[sz(i)];
        p.choice(16 + (i % 3) * 152, ay + (i / 3) * 104, 144, 96,
                 v > 0 ? "+" + minutes_text(v) : std::string(t(more ? Str::nothing : Str::no)),
                 Font::Lb, ans == v, answer(v));
      }
      break;
    }
    case StepType::YesNo:
      p.choice(16, ay, 220, 130, t(Str::yes), Font::XL, ans == 1, answer(1));
      p.choice(244, ay, 220, 130, t(Str::no), Font::XL, ans == 0, answer(0));
      break;
    case StepType::Kept:
      for (int i = 0; i < 3; ++i) {
        const int v = 2 - i;
        p.choice(16, ay + i * 96, 448, 84, t(offset(Str::keptOpts0, v)), Font::Lb, ans == v,
                 answer(v));
      }
      break;
    case StepType::Pick:
      for (int i = 0; i < static_cast<int>(pb::memory::kPainPlaces.size()); ++i) {
        p.choice(16, ay + i * 58, 448, 50, t(offset(Str::painOpts0, i)), Font::Mb, ans == i,
                 answer(i));
      }
      break;
    case StepType::Focus: {
      // Up to six good habits, then "No priority".
      const int shown = std::min(6, static_cast<int>(good_.size()));
      const int pitch = shown + 1 > 6 ? 52 : 58;
      for (int i = 0; i <= shown; ++i) {
        const int v = i < shown ? good_[sz(i)] : kNoPriority;
        p.choice(16, ay + i * pitch, 448, pitch - 8,
                 i < shown ? name(v) : std::string(t(Str::noFocus)), Font::Mb, ans == v, answer(v));
      }
      break;
    }
  }
  p.button(16, 724, 216, 60, t(Str::skip), plain(), answer(ans));
  p.button(248, 724, 216, 60, t(Str::finish), plain(), [this, n](int) { routine_step(n); });
}

void HabitApp::draw_routine_summary(Painter& p) {
  if (!routine_) {
    return;
  }
  const Routine& r = *routine_;
  const int n = static_cast<int>(r.steps.size());
  p.icon_back(26, 28, 20);
  p.zone(0, 0, 60, 56, [this, n](int) { routine_step(n - 1); });
  p.text(t(r.morning ? Str::morningRoutine : Str::eveningRoutine), 52, 15, Font::Mb);
  p.text(t(Str::summary), 464, 15, Font::Mb, Shade::Black, Align::Right);
  p.rect(16, 58, 448, 6);
  const std::optional<int> rd = readiness_of(routine_gauges());
  int x = 16;
  if (avatar_) {
    p.avatar(58, 136, 32, r.morning ? (rd ? mood_of(rd) : Mood::Mid) : Mood::Sleep, t(Str::asleep));
    x = 112;
  }
  p.text(t(r.morning ? Str::goodDay : Str::goodNight), x, 84, Font::Lb);
  if (rd) {
    p.text(t(Str::readiness), x, 134, Font::M);
    p.text(std::to_string(*rd), x + p.tw(t(Str::readiness), Font::M) + 12, 120, Font::XL);
  }
  const int sp = std::min(44, 440 / std::max(1, n));
  const int so = (sp - 24) / 2;
  for (int i = 0; i < n; ++i) {
    const int y = 188 + i * sp;
    p.rect(16, y, 448, 1);
    p.text(p.fit(step_label(r.steps[sz(i)]), Font::M, 280), 16, y + so, Font::M);
    p.text(answer_text(r.steps[sz(i)], r.answers[sz(i)]), 464, y + so, Font::Mb, Shade::Black,
           Align::Right);
    p.zone(0, y, kW, sp, [this, i](int) { routine_step(i); });
  }
  const int end = 188 + n * sp;
  p.rect(16, end, 448, 1);
  const std::vector<std::string> insights = routine_insights();
  for (std::size_t i = 0; i < insights.size() && i < 2; ++i) {
    p.text(p.fit(insights[i], Font::S, 448), 16, end + 12 + static_cast<int>(i) * 24, Font::S);
  }
  p.text(t(Str::tapToEdit), 16, 692, Font::S);
  p.button(16, 724, 448, 60, t(Str::save), primary(), [this](int) { save_routine(); });
}

// ---- Trends: one bar per day for each gauge and habit ----------------------------------------
// The plain page of RC4, redrawn here. The pages of the simulator (dots, detail, guide) come next.

void HabitApp::draw_trends(Painter& p) {
  p.icon_back(26, 28, 20);
  p.zone(0, 0, 60, 56, [this](int) { go(Screen::Today); });
  p.text(t(Str::trends), 52, 13, Font::Lb);
  static constexpr std::array<int, 3> kPeriods = {7, 30, 90};
  constexpr std::array<Str, 3> kNames = {Str::p7, Str::p30, Str::p90};
  for (int i = 0; i < 3; ++i) {
    const int bx = 296 + i * 56;
    const bool on = period_ == kPeriods[sz(i)];
    if (on) {
      p.rrect(bx, 9, 52, 38, 8, Shade::Black);
    } else {
      p.frame(bx, 9, 52, 38, 8, 1);
    }
    p.ctext(t(kNames[sz(i)]), bx + 26, 9, 38, on ? Font::Mb : Font::M,
            on ? Shade::White : Shade::Black);
    p.zone(bx - 2, 0, 56, 56, [this, i](int) { set_period(kPeriods[sz(i)]); });
  }
  p.rect(0, 54, kW, 2);

  // The last 7 or 30 days are in memory; 90 days were read from the card by set_period().
  const bool far = static_cast<int>(trend_.days.size()) == period_;
  const std::vector<pb::memory::DaySummary>& days = far ? trend_.days : hist_.days;
  const int total = static_cast<int>(days.size());
  const int first = total - std::min(period_, total);
  const int shown = total - first;
  // Today's row of the 31 days in memory misses what was tapped since the card was read.
  const auto habit_at = [&](int h, int d) -> std::optional<int> {
    if (!far && first + d == last_) {
      return known(h, last_) ? std::optional<int>(value(h, last_)) : std::nullopt;
    }
    return days[sz(first + d)].habits[sz(h)];
  };

  int with_checkin = 0;
  for (int d = 0; d < shown; ++d) {
    with_checkin += days[sz(first + d)].checkins > 0 ? 1 : 0;
  }
  p.text(fmt(t(Str::trendsCount), {std::to_string(with_checkin), std::to_string(shown)}), 16, 62,
         Font::S);

  const int rows = 1 + static_cast<int>(kGaugeCount) + static_cast<int>(habits_.size());
  const int headings = (good_.empty() ? 0 : 1) + (bad_.empty() ? 0 : 1);
  const int pitch = std::clamp((726 - 90 - headings * 26) / rows, 20, 34);
  const int bar_h = pitch - 8;
  const int chart_x = 168;
  const int chart_w = 204;
  const int slot = std::max(1, chart_w / shown);
  const int bar_w = std::max(1, slot - (slot > 3 ? 2 : 0));
  int y = 90;
  const auto row = [&](const std::string& label,
                       const std::function<std::optional<double>(int)>& at, double scale,
                       const std::string& summary) {
    p.text(p.fit(label, Font::S, chart_x - 24), 16, y + (pitch - 20) / 2, Font::S);
    const int base = y + pitch - 4;
    p.rect(chart_x, base, slot * shown, 1);
    for (int d = 0; d < shown; ++d) {
      const std::optional<double> v = at(d);
      if (!v || scale <= 0) {
        continue;  // no data: empty, never zero
      }
      const int height = std::max(2, rounded(*v / scale * bar_h));
      p.rect(chart_x + d * slot, base - height, bar_w, height);
    }
    p.text(summary, 464, y + (pitch - 20) / 2, Font::S, Shade::Black, Align::Right);
    y += pitch;
  };

  {
    double sum = 0;
    int count = 0;
    for (int d = 0; d < shown; ++d) {
      if (const auto& v = days[sz(first + d)].readiness; v.has_value()) {
        sum += *v;
        ++count;
      }
    }
    row(
        t(Str::readiness),
        [&](int d) {
          const auto& v = days[sz(first + d)].readiness;
          return v ? std::optional<double>(*v) : std::nullopt;
        },
        100.0, count > 0 ? std::to_string(rounded(sum / count)) : std::string("—"));
  }
  for (int g = 0; g < static_cast<int>(kGaugeCount); ++g) {
    const std::size_t stored = pb::memory::kGaugeOrder[sz(g)];
    double sum = 0;
    int count = 0;
    for (int d = 0; d < shown; ++d) {
      if (const auto& v = days[sz(first + d)].gauges[stored]; v.has_value()) {
        sum += *v;
        ++count;
      }
    }
    row(
        t(offset(Str::g_sleep, g)), [&](int d) { return days[sz(first + d)].gauges[stored]; }, 10.0,
        count > 0 ? one_decimal(sum / count) : std::string("—"));
  }
  const auto section = [&](Str title, const std::vector<int>& list) {
    if (list.empty()) {
      return;
    }
    p.text(t(title), 16, y + 3, Font::Mb);
    y += 26;
    for (const int h : list) {
      const HabitDef& def = habits_[sz(h)];
      int sum = 0;
      int peak = 0;
      int active = 0;
      bool any = false;
      for (int d = 0; d < shown; ++d) {
        if (const std::optional<int> v = habit_at(h, d); v.has_value()) {
          any = true;
          sum += *v;
          peak = std::max(peak, *v);
          active += *v > 0 ? 1 : 0;
        }
      }
      std::string summary = "—";
      if (any) {
        summary =
            def.unit == HabitUnit::Minutes
                ? minutes_text(sum)
                : (def.unit == HabitUnit::Count ? std::to_string(sum)
                                                : std::to_string(active) + " " + t(Str::dShort));
      }
      row(
          name(h),
          [&](int d) {
            const std::optional<int> v = habit_at(h, d);
            return v ? std::optional<double>(*v) : std::nullopt;
          },
          static_cast<double>(peak), summary);
    }
  };
  section(Str::goodHabits, good_);
  section(Str::badHabits, bad_);
  draw_tabs(p, true);
}

}  // namespace pb::ui
