// Pocket Brain screens: Pocket Habit, the life dashboard (D-030, D-031, D-032).
// SPDX-License-Identifier: MIT
//
// The Today page with its good and bad habits, one tap to log and one to undo,
// the morning and evening routines, timed sessions, the quick check-in and a
// plain trends page. Everything is read from and written to the notes under
// Areas/Habits/ on the card: no network, no agent, no server.
//
// The class holds no reader code. It draws on a Canvas, takes taps as
// coordinates and the time as an argument, so the same code runs on the device,
// in the host tests and in tools/pbshots. The layout numbers are those of the
// browser simulator (tools/pbmock), screen for screen.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "pb/memory/habits.hpp"
#include "pb/ui/canvas.hpp"
#include "pb/ui/strings.hpp"

namespace pb::ui {

struct Zone;
class Painter;

class HabitApp {
 public:
  enum class Screen : std::uint8_t { NoClock, Today, Routine, CheckIn, Focus, Rate, Trends };

  HabitApp(pb::memory::NoteStore& store, pb::memory::NoteReplacer& writer);
  ~HabitApp();
  HabitApp(const HabitApp&) = delete;
  HabitApp& operator=(const HabitApp&) = delete;

  void set_language(Lang lang) noexcept { lang_ = lang; }
  void set_companion(bool shown) noexcept { avatar_ = shown; }

  // What to show while open() reads the card.
  static void draw_loading(Canvas& canvas, Lang lang);

  // Reads the card. Without a valid time nothing can be dated: the screen says so.
  void open(const std::optional<pb::memory::LocalStamp>& now);
  // Draws the current screen and remembers where its buttons are. Never touches the card, so
  // it may run on a small stack; it must not run at the same time as the calls below.
  void draw(Canvas& canvas);
  // Each returns true when the screen must be drawn again.
  bool tap(int x, int y, const std::optional<pb::memory::LocalStamp>& now);
  bool back(const std::optional<pb::memory::LocalStamp>& now);
  bool tick(const std::optional<pb::memory::LocalStamp>& now);
  // True once the owner asked to leave Pocket Habit.
  [[nodiscard]] bool wants_close() const noexcept { return close_; }

  // For the tests and tools.
  [[nodiscard]] Screen screen() const noexcept { return screen_; }
  [[nodiscard]] bool sheet_open() const noexcept { return sheet_.has_value(); }
  [[nodiscard]] bool summary_shown() const noexcept;
  [[nodiscard]] const std::string& bar() const noexcept { return bar_; }
  [[nodiscard]] const pb::memory::DayNote& today() const noexcept { return today_; }
  [[nodiscard]] const std::vector<pb::memory::HabitDef>& habits() const noexcept { return habits_; }
  // Today's total of a habit, the device's entries and the agents' together.
  [[nodiscard]] int value_today(std::string_view key) const noexcept;
  // Opens a screen directly, for the screenshots.
  void show_routine(bool morning, int step);
  void show_checkin();
  void show_sheet(std::string_view key);
  void show_trends(int period);

 private:
  enum class StepType : std::uint8_t {
    Hours,
    Scale,
    Pick,
    PainLevel,
    Count,
    Minutes,
    YesNo,
    Focus,
    Kept,
    Rating
  };
  struct Step {
    StepType type = StepType::Scale;
    int gauge = -1;  // Scale: 0..5 in the order shown
    int habit = -1;  // Count, Minutes, YesNo: index in habits_
    int day = 0;     // 0 today, -1 the day before
  };
  struct Routine {
    bool morning = true;
    int step = 0;
    std::vector<Step> steps;
    std::vector<int> answers;  // kNone when skipped
  };
  struct SheetState {
    int habit = 0;
    int pending = 0;
  };
  struct Rating {
    int habit = 0;
    int minutes = 0;
  };
  struct UndoEntry {
    int habit = 0;
    int delta = 0;
    int time = 0;
    bool had_entry = false;
    bool session = false;
    int satisfaction = 0;
  };

  // Data.
  void reload();
  [[nodiscard]] int index_of(std::string_view key) const noexcept;
  [[nodiscard]] int note_value(int habit) const noexcept;
  [[nodiscard]] bool known(int habit, int day) const noexcept;
  [[nodiscard]] int value(int habit, int day) const noexcept;
  [[nodiscard]] std::optional<double> gauge(int day, int shown) const noexcept;
  [[nodiscard]] std::optional<double> gauge_average(int shown) const noexcept;
  [[nodiscard]] std::optional<double> readiness_average() const noexcept;
  [[nodiscard]] std::optional<double> rating_average() const noexcept;
  [[nodiscard]] bool has_row() const noexcept;
  [[nodiscard]] int weekday(int day) const noexcept;  // 0 is Monday
  [[nodiscard]] pb::memory::LocalStamp date_of(int day) const noexcept;
  [[nodiscard]] int clock() const noexcept { return now_.hour * 60 + now_.minute; }
  [[nodiscard]] int running_habit() const noexcept;
  [[nodiscard]] int elapsed() const noexcept;
  bool save_today();
  bool commit(const pb::memory::DayNote& before);

  // Text.
  [[nodiscard]] const char* t(Str id) const noexcept { return text(lang_, id); }
  [[nodiscard]] std::string name(int habit) const;
  [[nodiscard]] std::string minutes_text(int minutes) const;
  [[nodiscard]] std::string one_decimal(double value) const;
  [[nodiscard]] std::string day_month(int day) const;
  [[nodiscard]] std::string date_short(int day) const;
  [[nodiscard]] std::string clock_text() const;
  [[nodiscard]] std::string delta_text(int habit, int delta) const;

  // Actions.
  bool use(const std::optional<pb::memory::LocalStamp>& now);
  void go(Screen screen);
  void set_period(int days);
  void open_checkin();
  void save_checkin();
  void open_tile(int habit);
  void start_tile(int habit);
  void tap_tile(int habit);
  void log_habit(int habit, int delta);
  void undo_last();
  void begin_session(int habit, int target);
  void discard_session();
  void record_session(int habit, int minutes, int start, bool timed);
  void end_session();
  void finish_rating(int satisfaction);
  void start_routine(bool morning);
  [[nodiscard]] std::vector<Step> build_steps(bool morning) const;
  void routine_answer(int answer);
  void routine_step(int step);
  void routine_back();
  void save_routine();
  [[nodiscard]] std::array<int, pb::memory::kGaugeCount> routine_gauges() const;
  [[nodiscard]] std::string step_question(const Step& step) const;
  [[nodiscard]] std::string step_context(const Step& step, int at) const;
  [[nodiscard]] std::string step_label(const Step& step) const;
  [[nodiscard]] std::string answer_text(const Step& step, int answer) const;
  [[nodiscard]] std::vector<std::string> routine_insights() const;

  // Screens.
  void draw_no_clock(Painter& p);
  void draw_today(Painter& p);
  void draw_tile(Painter& p, int habit, int x, int y, int w, char size);
  void draw_bad_tile(Painter& p, int habit, int x, int y, int w);
  void draw_bar(Painter& p);
  void draw_sheet(Painter& p);
  void draw_focus(Painter& p);
  void draw_rate(Painter& p);
  void draw_checkin(Painter& p);
  void draw_routine(Painter& p);
  void draw_routine_summary(Painter& p);
  void draw_trends(Painter& p);
  void draw_tabs(Painter& p, bool trends);

  pb::memory::NoteStore& store_;
  pb::memory::NoteReplacer& writer_;
  Lang lang_ = Lang::En;
  bool avatar_ = true;
  bool close_ = false;
  Screen screen_ = Screen::NoClock;
  pb::memory::LocalStamp now_{};

  std::vector<pb::memory::HabitDef> habits_;
  std::vector<int> good_;  // indices in habits_
  std::vector<int> bad_;
  pb::memory::HabitHistory hist_;  // the 31 days ending today
  int last_ = 0;                   // index of today in hist_.days
  pb::memory::DayNote today_;
  pb::memory::DayNote yesterday_;
  std::vector<int> other_;  // today's amounts that are not in today_ (agents)
  std::vector<char> other_known_;

  std::optional<SheetState> sheet_;
  std::string bar_;
  std::vector<UndoEntry> undo_;
  std::optional<Routine> routine_;
  std::optional<Rating> rating_;
  std::array<int, pb::memory::kGaugeCount> draft_{};
  int period_ = 30;
  pb::memory::HabitHistory trend_;  // only read for 90 days
  std::vector<Zone> zones_;
};

}  // namespace pb::ui
