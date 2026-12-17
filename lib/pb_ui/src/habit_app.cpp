// Pocket Habit: data, text and actions. The drawing is in habit_screens.cpp.
// SPDX-License-Identifier: MIT
#include "pb/ui/habit_app.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

#include "app_detail.hpp"
#include "painter.hpp"

namespace pb::ui {

using pb::memory::DayNote;
using pb::memory::HabitDef;
using pb::memory::HabitUnit;
using pb::memory::kGaugeCount;
using pb::memory::kGaugeOrder;
using pb::memory::LocalStamp;

namespace detail {

std::string fmt(const char* pattern, std::initializer_list<std::string> args) {
  std::string out = pattern;
  int index = 0;
  for (const std::string& arg : args) {
    const std::string mark = "{" + std::to_string(index++) + "}";
    for (std::size_t at = out.find(mark); at != std::string::npos; at = out.find(mark, at)) {
      out.replace(at, mark.size(), arg);
      at += arg.size();
    }
  }
  return out;
}

std::string hhmm(int minutes) {
  char text[32];
  std::snprintf(text, sizeof text, "%02d:%02d", minutes / 60, minutes % 60);
  return text;
}

std::string short_minutes(int m) {
  if (m < 60) {
    return std::to_string(m) + "m";
  }
  char text[32];
  if (m % 60 != 0) {
    std::snprintf(text, sizeof text, "%dh%02d", m / 60, m % 60);
  } else {
    std::snprintf(text, sizeof text, "%dh", m / 60);
  }
  return text;
}

std::string lower_first(std::string s) {
  if (s.empty()) {
    return s;
  }
  const auto first = static_cast<unsigned char>(s[0]);
  if (first >= 'A' && first <= 'Z') {
    s[0] = static_cast<char>(first + 32);
  } else if (first == 0xC3 && s.size() > 1) {
    // A capital with an accent (É) in UTF-8: its small letter is 32 further.
    const auto second = static_cast<unsigned char>(s[1]);
    if (second >= 0x80 && second <= 0x9E) {
      s[1] = static_cast<char>(second + 32);
    }
  }
  return s;
}

std::optional<int> readiness_of(const std::array<int, kGaugeCount>& gauges) {
  int count = 0;
  int sum = 0;
  for (const int g : gauges) {
    if (g != kNone) {
      ++count;
      sum += g;
    }
  }
  if (count < static_cast<int>(pb::memory::kMinGaugesForReadiness)) {
    return std::nullopt;
  }
  const double mean = static_cast<double>(sum) / count;
  return static_cast<int>(std::lround((mean - 1.0) / 9.0 * 100.0));
}

long day_of(const LocalStamp& s) { return pb::memory::day_number(s.year, s.month, s.day); }

}  // namespace detail

using namespace detail;  // NOLINT(google-build-using-namespace): this library's own helpers

HabitApp::HabitApp(pb::memory::NoteStore& store, pb::memory::NoteReplacer& writer)
    : store_(store), writer_(writer) {
  draft_.fill(kNone);
}

HabitApp::~HabitApp() = default;

bool HabitApp::summary_shown() const noexcept {
  return screen_ == Screen::Routine && routine_ &&
         routine_->step >= static_cast<int>(routine_->steps.size());
}

int HabitApp::value_today(std::string_view key) const noexcept {
  const int h = index_of(key);
  return h < 0 ? 0 : value(h, last_);
}

// ---- Data ------------------------------------------------------------------------------------

void HabitApp::open(const std::optional<LocalStamp>& now) {
  close_ = false;
  zones_.clear();
  sheet_.reset();
  routine_.reset();
  rating_.reset();
  undo_.clear();
  bar_.clear();
  if (!now || !pb::memory::valid_stamp(*now)) {
    screen_ = Screen::NoClock;
    return;
  }
  now_ = *now;
  reload();
  screen_ = Screen::Today;
}

void HabitApp::reload() {
  hist_ = pb::memory::build_history(store_, now_, kHistoryDays, false);
  habits_ = hist_.habits;
  last_ = static_cast<int>(hist_.days.size()) - 1;
  good_.clear();
  bad_.clear();
  for (int h = 0; h < static_cast<int>(habits_.size()); ++h) {
    (habits_[sz(h)].bad ? bad_ : good_).push_back(h);
  }
  trend_ = {};

  today_ = pb::memory::load_day_note(store_, now_).value_or(DayNote{});
  today_.when = now_;
  const LocalStamp before = pb::memory::stamp_from_day_number(day_of(now_) - 1);
  yesterday_ = pb::memory::load_day_note(store_, before).value_or(DayNote{});
  yesterday_.when.year = before.year;
  yesterday_.when.month = before.month;
  yesterday_.when.day = before.day;
  // A session left running before midnight follows into today.
  if (!today_.running && yesterday_.running) {
    today_.running = yesterday_.running;
    yesterday_.running.reset();
    // Today's note first: if the second write fails, the session is on the card twice rather
    // than nowhere, and today's copy is the one that is read.
    if (save_today()) {
      pb::memory::save_day_note(writer_, yesterday_, habits_);
    }
  }

  // What today's history holds beyond this device's own note: an agent's entries.
  other_.assign(habits_.size(), 0);
  other_known_.assign(habits_.size(), 0);
  const pb::memory::DaySummary& day = hist_.days[sz(last_)];
  for (std::size_t h = 0; h < habits_.size(); ++h) {
    const int* mine = today_.value(habits_[h].key);
    const int total = day.habits[h].value_or(0);
    other_[h] = std::max(0, total - (mine != nullptr ? *mine : 0));
    other_known_[h] = day.habits[h].has_value() && (mine == nullptr || other_[h] > 0) ? 1 : 0;
  }
}

int HabitApp::index_of(std::string_view key) const noexcept {
  for (std::size_t h = 0; h < habits_.size(); ++h) {
    if (habits_[h].key == key) {
      return static_cast<int>(h);
    }
  }
  return -1;
}

int HabitApp::note_value(int habit) const noexcept {
  const int* v = today_.value(habits_[sz(habit)].key);
  return v != nullptr ? *v : 0;
}

bool HabitApp::known(int habit, int day) const noexcept {
  if (day == last_) {
    return other_known_[sz(habit)] != 0 || today_.value(habits_[sz(habit)].key) != nullptr;
  }
  return day >= 0 && day < last_ && hist_.days[sz(day)].habits[sz(habit)].has_value();
}

int HabitApp::value(int habit, int day) const noexcept {
  if (day == last_) {
    return habits_[sz(habit)].unit == HabitUnit::YesNo
               ? std::max(other_[sz(habit)], note_value(habit))
               : other_[sz(habit)] + note_value(habit);
  }
  if (day < 0 || day > last_) {
    return 0;
  }
  return hist_.days[sz(day)].habits[sz(habit)].value_or(0);
}

std::optional<double> HabitApp::gauge(int day, int shown) const noexcept {
  if (day < 0 || day > last_) {
    return std::nullopt;
  }
  return hist_.days[sz(day)].gauges[kGaugeOrder[sz(shown)]];
}

std::optional<double> HabitApp::gauge_average(int shown) const noexcept {
  double sum = 0;
  int count = 0;
  for (int i = 0; i < last_; ++i) {
    if (const auto v = gauge(i, shown); v.has_value()) {
      sum += *v;
      ++count;
    }
  }
  return count > 0 ? std::optional<double>(sum / count) : std::nullopt;
}

std::optional<double> HabitApp::readiness_average() const noexcept {
  double sum = 0;
  int count = 0;
  for (int i = 0; i < last_; ++i) {
    if (const auto& v = hist_.days[sz(i)].readiness; v.has_value()) {
      sum += *v;
      ++count;
    }
  }
  return count > 0 ? std::optional<double>(sum / count) : std::nullopt;
}

std::optional<double> HabitApp::rating_average() const noexcept {
  double sum = 0;
  int count = 0;
  for (int i = 0; i < last_; ++i) {
    if (const auto& v = hist_.days[sz(i)].day_rating; v.has_value()) {
      sum += *v;
      ++count;
    }
  }
  return count > 0 ? std::optional<double>(sum / count) : std::nullopt;
}

bool HabitApp::has_row() const noexcept {
  for (const auto& g : hist_.days[sz(last_)].gauges) {
    if (g.has_value()) {
      return true;
    }
  }
  return false;
}

int HabitApp::weekday(int day) const noexcept {
  // 1 January 1970 was a Thursday.
  const long n = day_of(now_) - (last_ - day);
  return static_cast<int>(((n + 3) % 7 + 7) % 7);
}

LocalStamp HabitApp::date_of(int day) const noexcept {
  return pb::memory::stamp_from_day_number(day_of(now_) - (last_ - day));
}

int HabitApp::running_habit() const noexcept {
  return today_.running ? index_of(today_.running->habit) : -1;
}

int HabitApp::elapsed() const noexcept {
  if (!today_.running) {
    return 0;
  }
  const LocalStamp& s = today_.running->start;
  const long minutes = (day_of(now_) - day_of(s)) * 1440 + clock() - (s.hour * 60 + s.minute);
  return static_cast<int>(std::clamp(minutes, 0L, 1440L));
}

bool HabitApp::save_today() {
  today_.when = now_;
  if (pb::memory::save_day_note(writer_, today_, habits_).ok) {
    return true;
  }
  bar_ = t(Str::saveFailed);
  return false;
}

// Writes today's note after a change. If the card refuses, the note in memory goes back to
// what it was: the page must never show something the card does not hold.
bool HabitApp::commit(const DayNote& before) {
  if (save_today()) {
    return true;
  }
  today_ = before;
  return false;
}

// ---- Text ------------------------------------------------------------------------------------

std::string HabitApp::name(int habit) const {
  const HabitDef& h = habits_[sz(habit)];
  const HabitText* known_text = habit_text(h.key);
  // A built-in habit is translated unless the owner gave it a label of their own.
  if (known_text != nullptr && h.label == known_text->name[0]) {
    return known_text->name[lang_ == Lang::Fr ? 1 : 0];
  }
  return h.label;
}

std::string HabitApp::minutes_text(int m) const {
  if (m < 60) {
    return std::to_string(m) + " " + t(Str::min);
  }
  char text[32];
  if (m % 60 != 0) {
    std::snprintf(text, sizeof text, "%d h %02d", m / 60, m % 60);
  } else {
    std::snprintf(text, sizeof text, "%d h", m / 60);
  }
  return text;
}

std::string HabitApp::one_decimal(double v) const {
  char text[32];
  std::snprintf(text, sizeof text, "%.1f", v);
  std::string out = text;
  if (lang_ == Lang::Fr) {
    std::replace(out.begin(), out.end(), '.', ',');
  }
  return out;
}

std::string HabitApp::day_month(int day) const {
  const LocalStamp d = date_of(day);
  const auto month = static_cast<Str>(static_cast<int>(Str::months0) + d.month - 1);
  return std::to_string(d.day) + " " + t(month);
}

std::string HabitApp::date_short(int day) const {
  const auto name_id = static_cast<Str>(static_cast<int>(Str::weekdays0) + weekday(day));
  return std::string(t(name_id)) + " " + day_month(day);
}

std::string HabitApp::clock_text() const { return date_short(last_) + " · " + hhmm(clock()); }

std::string HabitApp::delta_text(int habit, int delta) const {
  const HabitDef& h = habits_[sz(habit)];
  if (h.unit == HabitUnit::Minutes) {
    return "+" + minutes_text(delta);
  }
  if (h.unit == HabitUnit::Count) {
    return "+" + std::to_string(delta);
  }
  return h.bad ? t(Str::noted) : lower_first(t(Str::done));
}

// ---- Input -----------------------------------------------------------------------------------

// Takes the time of an event. False when there is no valid time any more.
bool HabitApp::use(const std::optional<LocalStamp>& now) {
  if (!now || !pb::memory::valid_stamp(*now)) {
    return false;
  }
  const bool new_day = day_of(*now) != day_of(now_);
  if (new_day &&
      (screen_ == Screen::Routine || screen_ == Screen::CheckIn || screen_ == Screen::Rate)) {
    // Answers begun before midnight belong to the day they are about: the clock of this page
    // stays where it was until they are saved or left.
    return true;
  }
  now_ = *now;
  if (new_day && screen_ != Screen::NoClock) {
    // Midnight passed: yesterday's page is over.
    const std::string kept_bar = bar_;
    open(now);
    bar_ = kept_bar;
  }
  return true;
}

bool HabitApp::tap(int x, int y, const std::optional<LocalStamp>& now) {
  if (screen_ == Screen::NoClock) {
    close_ = true;
    return false;
  }
  const long day = day_of(now_);
  if (!use(now)) {
    return false;
  }
  if (day_of(now_) != day) {
    return true;  // a new day's page replaced the one under the finger: draw it first
  }
  // The zone drawn last is on top.
  for (auto it = zones_.rbegin(); it != zones_.rend(); ++it) {
    if (x >= it->x && x < it->x + it->w && y >= it->y && y < it->y + it->h) {
      const auto fn = it->fn;
      // The buttons were drawn for the state before this tap. A second tap that arrives
      // before the next draw must not land on them.
      zones_.clear();
      fn(x);
      return true;
    }
  }
  return false;
}

bool HabitApp::back(const std::optional<LocalStamp>& now) {
  if (screen_ == Screen::NoClock || !use(now)) {
    close_ = true;
    return false;
  }
  zones_.clear();
  if (sheet_) {
    sheet_.reset();
    return true;
  }
  switch (screen_) {
    case Screen::Routine:
      routine_back();
      return true;
    case Screen::Rate:
      finish_rating(0);  // the session is saved already, without an answer
      return true;
    case Screen::CheckIn:
    case Screen::Focus:
    case Screen::Trends:
      go(Screen::Today);
      return true;
    case Screen::Today:
    case Screen::NoClock:
      break;
  }
  close_ = true;
  return false;
}

bool HabitApp::tick(const std::optional<LocalStamp>& now) {
  if (screen_ == Screen::NoClock || !now) {
    return false;
  }
  const int before = clock();
  const long day_before = day_of(now_);
  if (!use(now)) {
    return false;
  }
  if (day_of(now_) != day_before) {
    return true;
  }
  // A running session shows its minutes; nothing else moves with the clock. The buttons stay
  // where they are, so a tap before the next draw is still right.
  return clock() != before && today_.running.has_value() &&
         (screen_ == Screen::Focus || (screen_ == Screen::Today && !sheet_));
}

// Drawing never reads the card: a period longer than what is in memory is read here, when it
// is asked for.
void HabitApp::set_period(int days) {
  period_ = days;
  if (days > static_cast<int>(hist_.days.size()) && static_cast<int>(trend_.days.size()) != days) {
    trend_ = pb::memory::build_history(store_, now_, days, false);
  }
}

void HabitApp::go(Screen screen) {
  screen_ = screen;
  sheet_.reset();
  if (screen != Screen::Today) {
    bar_.clear();
  }
  if (screen == Screen::Trends) {
    set_period(period_);  // the long period is read again if the card changed since
  }
}

// ---- Check-in --------------------------------------------------------------------------------

void HabitApp::open_checkin() {
  draft_.fill(kNone);
  go(Screen::CheckIn);
}

void HabitApp::save_checkin() {
  pb::memory::CheckIn checkin;
  checkin.when = now_;
  for (std::size_t i = 0; i < kGaugeCount; ++i) {
    if (draft_[i] != kNone) {
      checkin.gauges[kGaugeOrder[i]] = static_cast<std::uint8_t>(draft_[i]);
    }
  }
  const std::optional<int> score = readiness_of(draft_);
  if (!pb::memory::save_checkin(store_, checkin).ok) {
    go(Screen::Today);
    bar_ = t(Str::saveFailed);
    return;
  }
  reload();
  screen_ = Screen::Today;
  bar_ = std::string(t(Str::checkinSaved)) +
         (score ? " · " + std::string(t(Str::readiness)) + " " + std::to_string(*score) : "");
}

// ---- Tiles -----------------------------------------------------------------------------------

// A tap on the tile, outside its button: minutes open the sheet, the rest acts as the button.
void HabitApp::open_tile(int habit) {
  if (habits_[sz(habit)].unit != HabitUnit::Minutes || running_habit() == habit) {
    tap_tile(habit);
    return;
  }
  bar_.clear();
  sheet_ = SheetState{habit, 0};
}

// The start button of the wide tile: an open session, or the sheet when another one runs.
void HabitApp::start_tile(int habit) {
  bar_.clear();
  if (today_.running) {
    if (running_habit() == habit) {
      go(Screen::Focus);
    } else {
      open_tile(habit);
    }
    return;
  }
  begin_session(habit, 0);
}

// A tap on the button of a tile.
void HabitApp::tap_tile(int habit) {
  const HabitDef& h = habits_[sz(habit)];
  bar_.clear();
  if (running_habit() == habit) {
    go(Screen::Focus);
    return;
  }
  if (h.unit == HabitUnit::Minutes) {
    if (h.step > 0) {
      log_habit(habit, h.step);
    } else {
      sheet_ = SheetState{habit, 0};
    }
    return;
  }
  if (h.unit == HabitUnit::YesNo && value(habit, last_) != 0) {
    if (!undo_.empty() && undo_.back().habit == habit) {
      undo_last();
    } else {
      bar_ = fmt(t(Str::already), {name(habit)});
    }
    return;
  }
  log_habit(habit, 1);
}

void HabitApp::log_habit(int habit, int delta) {
  if (delta <= 0) {
    return;
  }
  const HabitDef& h = habits_[sz(habit)];
  const DayNote before = today_;
  const bool had_entry = today_.value(h.key) != nullptr;
  const int was = note_value(habit);
  const int after =
      h.unit == HabitUnit::YesNo ? 1 : std::min(pb::memory::max_value(h.unit), was + delta);
  today_.set_value(h.key, after);
  bar_.clear();
  if (!commit(before)) {
    return;
  }
  undo_.push_back(UndoEntry{habit, after - was, clock(), had_entry, false, 0});
}

void HabitApp::undo_last() {
  if (undo_.empty()) {
    return;
  }
  const UndoEntry e = undo_.back();
  const HabitDef& h = habits_[sz(e.habit)];
  const DayNote before = today_;
  if (e.had_entry) {
    today_.set_value(h.key, std::max(0, note_value(e.habit) - e.delta));
  } else {
    today_.erase_value(h.key);
  }
  if (e.session) {
    for (auto it = today_.sessions.rbegin(); it != today_.sessions.rend(); ++it) {
      if (it->habit == h.key) {
        today_.sessions.erase(std::next(it).base());
        break;
      }
    }
  }
  if (!commit(before)) {
    return;
  }
  undo_.pop_back();
  // With an older entry left, the bar shows that one and its Undo: two wrong taps take two
  // taps to remove. The last removal is confirmed in words.
  bar_ = undo_.empty() ? fmt(t(Str::removed), {name(e.habit) + " " + delta_text(e.habit, e.delta)})
                       : std::string();
}

// ---- Sessions --------------------------------------------------------------------------------

void HabitApp::begin_session(int habit, int target) {
  const DayNote before = today_;
  today_.running = pb::memory::RunningSession{habits_[sz(habit)].key, now_, target};
  bar_.clear();
  sheet_.reset();
  if (commit(before)) {
    go(Screen::Focus);
  }
}

void HabitApp::discard_session() {
  const DayNote before = today_;
  today_.running.reset();
  go(Screen::Today);
  commit(before);
}

void HabitApp::end_session() {
  const int habit = running_habit();
  if (habit < 0 || !today_.running) {
    discard_session();  // its habit is no longer tracked: nothing to add it to
    return;
  }
  const LocalStamp started = today_.running->start;
  record_session(habit, std::max(1, elapsed()), started.hour * 60 + started.minute, true);
}

// A finished session, timed here or added afterwards. Its minutes reach the card at once. The
// question that may follow only adds its answer, so nothing is lost if the reader goes to
// sleep on that page.
void HabitApp::record_session(int habit, int minutes, int start, bool timed) {
  const HabitDef& h = habits_[sz(habit)];
  const DayNote before = today_;
  const bool had_entry = today_.value(h.key) != nullptr;
  const int was = note_value(habit);
  const int after = std::min(pb::memory::max_value(h.unit), was + minutes);
  const bool listed = today_.sessions.size() < pb::memory::kMaxSessionsPerDay;
  if (timed) {
    today_.running.reset();
  }
  if (listed) {
    today_.sessions.push_back(pb::memory::Session{h.key, start, minutes, 0});
  }
  today_.set_value(h.key, after);
  go(Screen::Today);
  bar_.clear();
  if (!commit(before)) {
    return;  // the card refused: a timed session is still running
  }
  undo_.push_back(UndoEntry{habit, after - was, clock(), had_entry, listed, 0});
  if (listed && pb::memory::habit_rates_sessions(h)) {
    rating_ = Rating{habit, minutes};
    go(Screen::Rate);
  }
}

void HabitApp::finish_rating(int satisfaction) {
  const bool asked = rating_.has_value();
  rating_.reset();
  go(Screen::Today);
  if (!asked || satisfaction <= 0 || today_.sessions.empty()) {
    return;
  }
  const DayNote before = today_;
  today_.sessions.back().satisfaction = satisfaction;
  if (commit(before) && !undo_.empty()) {
    undo_.back().satisfaction = satisfaction;
  }
}

// ---- Routines --------------------------------------------------------------------------------

std::vector<HabitApp::Step> HabitApp::build_steps(bool morning) const {
  std::vector<Step> steps;
  if (morning) {
    steps.push_back(Step{StepType::Hours, -1, -1, 0});
    for (int g = 0; g < 4; ++g) {
      steps.push_back(Step{StepType::Scale, g, -1, 0});
    }
    steps.push_back(Step{StepType::Pick, -1, -1, 0});
    steps.push_back(Step{StepType::Scale, 4, -1, 0});
    steps.push_back(Step{StepType::Scale, 5, -1, 0});
    // What the evening before left unanswered.
    for (int h = 0; h < static_cast<int>(habits_.size()); ++h) {
      const HabitText* words = habit_text(habits_[sz(h)].key);
      if (words != nullptr && words->ask_after[0] != nullptr &&
          habits_[sz(h)].unit == HabitUnit::Count && !known(h, last_ - 1)) {
        steps.push_back(Step{StepType::Count, -1, h, -1});
      }
    }
    steps.push_back(Step{StepType::Focus, -1, -1, 0});
    return steps;
  }
  // The evening closes the day: the morning priority, one look back, then only what was not
  // logged yet.
  if (index_of(today_.priority) >= 0) {
    steps.push_back(Step{StepType::Kept, -1, -1, 0});
  }
  steps.push_back(Step{StepType::Rating, -1, -1, 0});
  for (int h = 0; h < static_cast<int>(habits_.size()); ++h) {
    const HabitDef& def = habits_[sz(h)];
    const HabitText* words = habit_text(def.key);
    if ((words != nullptr && words->ask[0] == nullptr) || known(h, last_)) {
      continue;  // a habit that is not asked about, or one already logged
    }
    const StepType type = def.unit == HabitUnit::Minutes
                              ? StepType::Minutes
                              : (def.unit == HabitUnit::Count ? StepType::Count : StepType::YesNo);
    steps.push_back(Step{type, -1, h, 0});
  }
  return steps;
}

void HabitApp::start_routine(bool morning) {
  Routine r;
  r.morning = morning;
  r.steps = build_steps(morning);
  r.answers.assign(r.steps.size(), kNone);
  routine_ = std::move(r);
  screen_ = Screen::Routine;
  sheet_.reset();
  bar_.clear();
}

void HabitApp::routine_answer(int answer) {
  if (!routine_) {
    return;
  }
  Routine& r = *routine_;
  const auto at = sz(r.step);
  r.answers[at] = answer;
  if (r.steps[at].type == StepType::Pick) {
    // A place that hurts brings one more question: how strong.
    const bool has = at + 1 < r.steps.size() && r.steps[at + 1].type == StepType::PainLevel;
    const auto next = static_cast<std::ptrdiff_t>(at) + 1;
    if (answer > 0 && !has) {
      r.steps.insert(r.steps.begin() + next, Step{StepType::PainLevel, -1, -1, 0});
      r.answers.insert(r.answers.begin() + next, kNone);
    }
    if (answer <= 0 && has) {
      r.steps.erase(r.steps.begin() + next);
      r.answers.erase(r.answers.begin() + next);
    }
  }
  ++r.step;
}

// Goes to a question of the routine, or to its summary (one past the last question).
void HabitApp::routine_step(int step) {
  if (routine_) {
    routine_->step = std::clamp(step, 0, static_cast<int>(routine_->steps.size()));
  }
}

void HabitApp::routine_back() {
  if (!routine_) {
    go(Screen::Today);
    return;
  }
  Routine& r = *routine_;
  if (r.step > 0) {
    r.step = std::min(r.step, static_cast<int>(r.steps.size())) - 1;
  } else {
    routine_.reset();
    go(Screen::Today);
  }
}

std::array<int, kGaugeCount> HabitApp::routine_gauges() const {
  std::array<int, kGaugeCount> g{};
  g.fill(kNone);
  if (!routine_) {
    return g;
  }
  const Routine& r = *routine_;
  for (std::size_t i = 0; i < r.steps.size(); ++i) {
    if (r.steps[i].type == StepType::Scale && r.answers[i] != kNone) {
      g[sz(r.steps[i].gauge)] = r.answers[i];
    }
  }
  return g;
}

void HabitApp::save_routine() {
  if (!routine_) {
    go(Screen::Today);
    return;
  }
  const Routine r = *routine_;
  const std::array<int, kGaugeCount> gauges = routine_gauges();
  const std::optional<int> score = readiness_of(gauges);
  bool ok = true;
  if (std::any_of(gauges.begin(), gauges.end(), [](int g) { return g != kNone; })) {
    pb::memory::CheckIn checkin;
    checkin.when = now_;
    for (std::size_t i = 0; i < kGaugeCount; ++i) {
      if (gauges[i] != kNone) {
        checkin.gauges[kGaugeOrder[i]] = static_cast<std::uint8_t>(gauges[i]);
      }
    }
    ok = pb::memory::save_checkin(store_, checkin).ok;
  }
  bool yesterday_changed = false;
  for (std::size_t i = 0; i < r.steps.size(); ++i) {
    const Step& st = r.steps[i];
    const int a = r.answers[i];
    if (a == kNone) {
      continue;
    }
    switch (st.type) {
      case StepType::Hours:
        today_.sleep_hours = a;
        break;
      case StepType::Rating:
        today_.day_rating = a;
        break;
      case StepType::Count:
      case StepType::Minutes:
      case StepType::YesNo: {
        const HabitDef& h = habits_[sz(st.habit)];
        DayNote& note = st.day < 0 ? yesterday_ : today_;
        const int* current = note.value(h.key);
        const int base = current != nullptr ? *current : 0;
        // An answer of zero is written too: "none" is not the same as "not asked".
        note.set_value(h.key, h.unit == HabitUnit::YesNo
                                  ? std::max(base, a)
                                  : std::min(pb::memory::max_value(h.unit), base + a));
        yesterday_changed = yesterday_changed || st.day < 0;
        break;
      }
      case StepType::Focus:
        today_.priority = a == kNoPriority ? "none" : habits_[sz(a)].key;
        break;
      case StepType::Kept:
        today_.kept = a;
        break;
      case StepType::Pick: {
        today_.pain_place = a;
        const bool level = i + 1 < r.steps.size() && r.steps[i + 1].type == StepType::PainLevel &&
                           r.answers[i + 1] != kNone;
        if (a == 0) {
          today_.pain = 0;
        } else if (level) {
          today_.pain = r.answers[i + 1];
        } else {
          today_.pain.reset();
        }
        break;
      }
      case StepType::Scale:
      case StepType::PainLevel:
        break;
    }
  }
  if (!r.morning) {
    today_.evening_done = true;
  }
  if (yesterday_changed) {
    yesterday_.when.hour = now_.hour;
    yesterday_.when.minute = now_.minute;
    ok = pb::memory::save_day_note(writer_, yesterday_, habits_).ok && ok;
  }
  ok = save_today() && ok;
  routine_.reset();
  undo_.clear();
  reload();
  screen_ = Screen::Today;
  bar_ = !ok ? std::string(t(Str::saveFailed))
             : std::string(t(r.morning ? Str::savedMorning : Str::savedEvening)) +
                   (score ? " · " + std::string(t(Str::readiness)) + " " + std::to_string(*score)
                          : "");
}

std::string HabitApp::step_question(const Step& st) const {
  switch (st.type) {
    case StepType::Hours:
      return t(Str::q_hours);
    case StepType::Scale: {
      constexpr std::array<Str, kGaugeCount> kQuestions = {
          Str::q_sleep, Str::q_energy_m, Str::q_mood, Str::q_body, Str::q_calm, Str::q_motivation};
      return t(kQuestions[sz(st.gauge)]);
    }
    case StepType::Pick:
      return t(Str::q_pain);
    case StepType::PainLevel:
      return t(Str::q_painlevel);
    case StepType::Focus:
      return t(Str::q_focus);
    case StepType::Kept:
      return fmt(t(Str::q_kept), {name(index_of(today_.priority))});
    case StepType::Rating:
      return t(Str::q_day);
    case StepType::Count:
    case StepType::Minutes:
    case StepType::YesNo:
      break;
  }
  const HabitText* words = habit_text(habits_[sz(st.habit)].key);
  const std::size_t l = lang_ == Lang::Fr ? 1 : 0;
  if (words != nullptr && st.day < 0 && words->ask_after[l] != nullptr) {
    return words->ask_after[l];
  }
  if (words != nullptr && words->ask[l] != nullptr) {
    return words->ask[l];
  }
  return fmt(t(Str::askGeneric), {name(st.habit)});
}

std::string HabitApp::step_context(const Step& st, int at) const {
  switch (st.type) {
    case StepType::Scale: {
      const std::optional<double> avg = gauge_average(st.gauge);
      if (!avg) {
        return {};
      }
      const std::optional<double> before = gauge(last_ - 1, st.gauge);
      return before ? fmt(t(Str::ctxScale), {std::to_string(static_cast<int>(std::lround(*before))),
                                             one_decimal(*avg)})
                    : fmt(t(Str::ctxAvg), {one_decimal(*avg)});
    }
    case StepType::Focus:
      return t(Str::ctxFocus);
    case StepType::Kept: {
      const int h = index_of(today_.priority);
      const int v = value(h, last_);
      if (v == 0) {
        return t(Str::ctxKeptNone);
      }
      const HabitUnit unit = habits_[sz(h)].unit;
      return fmt(t(Str::ctxKeptHas),
                 {unit == HabitUnit::Minutes
                      ? minutes_text(v)
                      : (unit == HabitUnit::YesNo ? std::string(t(Str::yes)) : std::to_string(v))});
    }
    case StepType::Pick:
      return t(Str::ctxPain);
    case StepType::PainLevel: {
      const int place = at > 0 && routine_ && sz(at) <= routine_->answers.size()
                            ? routine_->answers[sz(at - 1)]
                            : kNone;
      const std::string where =
          place > 0 ? t(static_cast<Str>(static_cast<int>(Str::painOpts0) + place)) : "";
      return fmt(t(Str::ctxPainLevel), {where});
    }
    case StepType::Hours:
      return t(Str::ctxHours);
    case StepType::Rating: {
      const std::optional<double> avg = rating_average();
      return avg ? fmt(t(Str::ctxAvg), {one_decimal(*avg)}) : std::string();
    }
    case StepType::Count:
    case StepType::Minutes:
    case StepType::YesNo:
      break;
  }
  if (st.day < 0) {
    return fmt(t(Str::ctxNothingY), {date_short(last_ - 1)});
  }
  const int v = value(st.habit, last_);
  if (v == 0) {
    return t(Str::ctxNone);
  }
  return fmt(
      t(Str::ctxAlready),
      {habits_[sz(st.habit)].unit == HabitUnit::Minutes ? minutes_text(v) : std::to_string(v)});
}

std::string HabitApp::step_label(const Step& st) const {
  switch (st.type) {
    case StepType::Scale:
      return t(static_cast<Str>(static_cast<int>(Str::g_sleep) + st.gauge));
    case StepType::Focus:
      return t(Str::focusLabel);
    case StepType::Kept:
      return std::string(t(Str::focusLabel)) + " · " + name(index_of(today_.priority));
    case StepType::Pick:
      return t(Str::painLabel);
    case StepType::PainLevel:
      return t(Str::painLevelLabel);
    case StepType::Hours:
      return t(Str::sleepHours);
    case StepType::Rating:
      return t(Str::dayRating);
    case StepType::Count:
    case StepType::Minutes:
    case StepType::YesNo:
      break;
  }
  return name(st.habit) + (st.day < 0 ? " (" + day_month(last_ - 1) + ")" : "");
}

std::string HabitApp::answer_text(const Step& st, int a) const {
  if (a == kNone) {
    return "—";
  }
  switch (st.type) {
    case StepType::Scale:
    case StepType::Rating:
    case StepType::PainLevel:
      return std::to_string(a) + " / 10";
    case StepType::Hours:
      return (a <= pb::memory::kSleepHoursMin
                  ? std::string("<6")
                  : (a >= pb::memory::kSleepHoursMax ? std::string("9+") : std::to_string(a))) +
             " h";
    case StepType::Focus:
      return a == kNoPriority ? std::string("—") : name(a);
    case StepType::Kept:
      return t(static_cast<Str>(static_cast<int>(Str::keptOpts0) + a));
    case StepType::Pick:
      return t(static_cast<Str>(static_cast<int>(Str::painOpts0) + a));
    case StepType::YesNo:
      return t(a != 0 ? Str::yes : Str::no);
    case StepType::Count:
    case StepType::Minutes:
      break;
  }
  if (a == 0) {
    return t(st.day == 0 && value(st.habit, last_) != 0 ? Str::nothing : Str::no);
  }
  if (st.type == StepType::Minutes) {
    return "+" + minutes_text(a);
  }
  return st.day < 0 ? std::to_string(a) : "+" + std::to_string(a);
}

std::vector<std::string> HabitApp::routine_insights() const {
  std::vector<std::string> out;
  if (!routine_) {
    return out;
  }
  const Routine& r = *routine_;
  for (std::size_t i = 0; i < r.steps.size(); ++i) {
    const Step& st = r.steps[i];
    const int a = r.answers[i];
    if (a == kNone) {
      continue;
    }
    if (st.type == StepType::Scale && st.gauge == 1) {
      const std::optional<double> avg = gauge_average(1);
      if (avg && std::fabs(a - *avg) >= 1.0) {
        out.push_back(fmt(t(a > *avg ? Str::insightUp : Str::insightDown),
                          {t(Str::g_energy), one_decimal(*avg)}));
      }
    }
    if (st.habit >= 0 && st.day < 0 && a > 0) {
      out.push_back(
          fmt(t(Str::insightAfter), {name(st.habit), std::to_string(a), date_short(last_ - 1)}));
    }
  }
  return out;
}

// ---- Direct entry, for the screenshots -------------------------------------------------------

void HabitApp::show_routine(bool morning, int step) {
  start_routine(morning);
  if (routine_) {
    routine_->step = std::clamp(step, 0, static_cast<int>(routine_->steps.size()));
  }
}

void HabitApp::show_checkin() { open_checkin(); }

void HabitApp::show_sheet(std::string_view key) {
  if (const int h = index_of(key); h >= 0) {
    screen_ = Screen::Today;
    sheet_ = SheetState{h, 0};
  }
}

void HabitApp::show_trends(int period) {
  period_ = period;
  go(Screen::Trends);
}

}  // namespace pb::ui
