// SPDX-License-Identifier: MIT
#include "pb/memory/habits.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "habit_detail.hpp"
#include "pb/front_matter.hpp"
#include "pb/note_path.hpp"
#include "pb/para.hpp"

namespace pb::memory {
// Helpers of this file; the few that day_note.cpp shares are declared in habit_detail.hpp.
namespace detail {

// Same order as kGaugeKeys. The keys are those of RC4; the names are what the screen says.
constexpr std::array<const char*, kGaugeCount> kGaugeLabels = {"Energy", "Sleep quality", "Mood",
                                                               "Body",   "Motivation",    "Calm"};
constexpr std::string_view kJournalHeading = "## Journal\n\n";
// Front matter keys a habit may not use: those of every habit note, then those of the day note.
constexpr std::array<std::string_view, 16> kReservedKeys = {
    "title",       "type",       "date", "time",     "tags", "source", "journal",  "evening",
    "sleep_hours", "pain_place", "pain", "priority", "kept", "day",    "sessions", "running"};

struct BuiltIn {
  std::string_view key;
  bool bad;
  int step;       // minutes a tap adds
  bool sessions;  // a timer can be started
};
// The habits the device knows. A habit under another key is a plain one.
constexpr std::array<BuiltIn, 13> kBuiltIns = {{{"deepwork", false, 30, true},
                                                {"unwind", false, 10, true},
                                                {"exercise", false, 10, true},
                                                {"strength", false, 0, false},
                                                {"outside", false, 10, true},
                                                {"reading", false, 10, false},
                                                {"family", false, 0, false},
                                                {"connection", false, 0, false},
                                                {"stretching", false, 0, false},
                                                {"alcohol", true, 0, false},
                                                {"herb", true, 0, false},
                                                {"junkfood", true, 0, false},
                                                {"scrolling", true, 10, false}}};

const BuiltIn* built_in(std::string_view key) noexcept {
  for (const BuiltIn& b : kBuiltIns) {
    if (b.key == key) {
      return &b;
    }
  }
  return nullptr;
}

bool leap(int year) noexcept { return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0; }

int days_in_month(int year, int month) noexcept {
  constexpr std::array<int, 12> kDays = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  return month == 2 && leap(year) ? 29 : kDays[static_cast<std::size_t>(month - 1)];
}

// Digits only, at most `max_digits` of them.
std::optional<int> parse_number(std::string_view text, std::size_t max_digits) {
  if (text.empty() || text.size() > max_digits) {
    return std::nullopt;
  }
  int value = 0;
  for (const char c : text) {
    if (c < '0' || c > '9') {
      return std::nullopt;
    }
    value = value * 10 + (c - '0');
  }
  return value;
}

// The date and time fields of a habit note of `type`.
std::optional<LocalStamp> parse_when(const pb::FrontMatter& fm, std::string_view type) {
  const pb::FrontMatterField* kind = fm.find("type");
  const pb::FrontMatterField* date = fm.find("date");
  const pb::FrontMatterField* time = fm.find("time");
  if (!fm.ok() || kind == nullptr || kind->value != type || date == nullptr || time == nullptr) {
    return std::nullopt;
  }
  std::optional<LocalStamp> when = parse_day(date->value);
  const auto hm = parse_hour_minute(time->value);
  if (!when || !hm) {
    return std::nullopt;
  }
  when->hour = hm->first;
  when->minute = hm->second;
  return valid_stamp(*when) ? when : std::nullopt;
}

std::string date_text(const LocalStamp& w) {
  char text[16];
  std::snprintf(text, sizeof text, "%04d-%02d-%02d", w.year, w.month, w.day);
  return text;
}

std::string time_text(const LocalStamp& w) {
  char text[8];
  std::snprintf(text, sizeof text, "%02d:%02d", w.hour, w.minute);
  return text;
}

// "2026-12/2026-12-17-0742"
std::string stamp_name(const LocalStamp& w) {
  char text[32];
  std::snprintf(text, sizeof text, "%04d-%02d/%04d-%02d-%02d-%02d%02d", w.year, w.month, w.year,
                w.month, w.day, w.hour, w.minute);
  return text;
}

// title, type, date and time lines.
std::string header(std::string_view title, std::string_view type, const LocalStamp& w) {
  return "---\ntitle: " + std::string(title) + "\ntype: " + std::string(type) +
         "\ndate: " + date_text(w) + "\ntime: \"" + time_text(w) + "\"\n";
}

// Writes `markdown` at `base`, or at base-2 .. base-4 when taken.
pb::mcp::CaptureResult save_unique(const CreateNote& create, const std::string& base,
                                   const std::string& markdown) {
  for (int attempt = 1; attempt <= 4; ++attempt) {
    const std::string path =
        attempt == 1 ? base
                     : base.substr(0, base.size() - 3) + "-" + std::to_string(attempt) + ".md";
    if (!pb::validate_note_path(path).ok()) {
      return pb::mcp::CaptureResult{false, {}, "generated name is not a valid note path"};
    }
    const StoreStatus status = create(path, markdown);
    if (status == StoreStatus::Exists) {
      continue;
    }
    if (status != StoreStatus::Ok) {
      return pb::mcp::CaptureResult{false, {}, std::string(describe(status))};
    }
    return pb::mcp::CaptureResult{true, path, {}};
  }
  return pb::mcp::CaptureResult{false, {}, "four notes already saved this minute"};
}

// One line, no control characters, no ':' trouble: names and labels.
std::string one_line(std::string_view text, std::size_t max_bytes) {
  std::string out;
  for (const char c : text) {
    if (out.size() >= max_bytes) {
      break;
    }
    out += static_cast<unsigned char>(c) < 0x20 ? ' ' : c;
  }
  return out;
}

const HabitDef* find_habit(const std::vector<HabitDef>& habits, std::string_view key) {
  const auto found =
      std::find_if(habits.begin(), habits.end(), [key](const HabitDef& h) { return h.key == key; });
  return found == habits.end() ? nullptr : &*found;
}

std::string value_text(int value, HabitUnit unit) {
  switch (unit) {
    case HabitUnit::Minutes:
      return std::to_string(value) + " min";
    case HabitUnit::YesNo:
      return value != 0 ? "yes" : "no";
    case HabitUnit::Count:
      break;
  }
  return std::to_string(value);
}

std::optional<int> readiness_of_means(const std::array<std::optional<double>, kGaugeCount>& g) {
  std::size_t recorded = 0;
  double sum = 0;
  for (const auto& gauge : g) {
    if (gauge.has_value()) {
      ++recorded;
      sum += (*gauge - kGaugeMin) / (kGaugeMax - kGaugeMin);
    }
  }
  if (recorded < kMinGaugesForReadiness) {
    return std::nullopt;
  }
  return static_cast<int>(std::lround(sum * 100.0 / static_cast<double>(recorded)));
}

}  // namespace detail

using namespace detail;  // NOLINT(google-build-using-namespace): this file's own helpers

bool valid_stamp(const LocalStamp& w) noexcept {
  return w.year >= 2024 && w.year <= 2099 && w.month >= 1 && w.month <= 12 && w.day >= 1 &&
         w.day <= days_in_month(w.year, w.month) && w.hour >= 0 && w.hour <= 23 && w.minute >= 0 &&
         w.minute <= 59;
}

// Howard Hinnant's days_from_civil and civil_from_days.
long day_number(int year, int month, int day) noexcept {
  const long y = static_cast<long>(year) - (month <= 2 ? 1 : 0);
  const long era = (y >= 0 ? y : y - 399) / 400;
  const long yoe = y - era * 400;
  const long mp = (month + 9) % 12;
  const long doy = (153 * mp + 2) / 5 + day - 1;
  const long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

LocalStamp stamp_from_day_number(long days) noexcept {
  const long z = days + 719468;
  const long era = (z >= 0 ? z : z - 146096) / 146097;
  const long doe = z - era * 146097;
  const long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const long mp = (5 * doy + 2) / 153;
  const long d = doy - (153 * mp + 2) / 5 + 1;
  const long m = mp < 10 ? mp + 3 : mp - 9;
  const long y = yoe + era * 400 + (m <= 2 ? 1 : 0);
  return LocalStamp{static_cast<int>(y), static_cast<int>(m), static_cast<int>(d), 0, 0};
}

std::optional<LocalStamp> parse_day(std::string_view text) {
  if (text.size() != 10 || text[4] != '-' || text[7] != '-') {
    return std::nullopt;
  }
  const auto year = parse_number(text.substr(0, 4), 4);
  const auto month = parse_number(text.substr(5, 2), 2);
  const auto day = parse_number(text.substr(8, 2), 2);
  if (!year || !month || !day) {
    return std::nullopt;
  }
  const LocalStamp stamp{*year, *month, *day, 0, 0};
  return valid_stamp(stamp) ? std::optional<LocalStamp>(stamp) : std::nullopt;
}

std::optional<std::pair<int, int>> parse_hour_minute(std::string_view text) {
  if (text.size() != 5 || text[2] != ':') {
    return std::nullopt;
  }
  const auto hour = parse_number(text.substr(0, 2), 2);
  const auto minute = parse_number(text.substr(3, 2), 2);
  if (!hour || !minute || *hour > 23 || *minute > 59) {
    return std::nullopt;
  }
  return std::make_pair(*hour, *minute);
}

bool is_habit_path(std::string_view path) noexcept {
  return path.size() >= kHabitsFolder.size() &&
         path.substr(0, kHabitsFolder.size()) == kHabitsFolder;
}

std::string checkin_path(const LocalStamp& when) {
  if (!valid_stamp(when)) {
    return {};
  }
  return std::string(kHabitsFolder) + stamp_name(when) + ".md";
}

Readiness readiness(const CheckIn& checkin) noexcept {
  Readiness result;
  int sum = 0;
  for (const auto& gauge : checkin.gauges) {
    if (gauge) {
      ++result.recorded;
      sum += *gauge - kGaugeMin;
    }
  }
  if (result.recorded >= kMinGaugesForReadiness) {
    const int span = static_cast<int>(result.recorded) * (kGaugeMax - kGaugeMin);
    result.score = (sum * 100 + span / 2) / span;  // rounded
  }
  return result;
}

std::string checkin_markdown(const CheckIn& checkin) {
  const std::string title = "Check-in " + date_text(checkin.when) + " " + time_text(checkin.when);
  std::string text = header(title, "checkin", checkin.when);
  for (std::size_t i = 0; i < kGaugeCount; ++i) {
    if (const auto& gauge = checkin.gauges[i]; gauge.has_value()) {
      text += std::string(kGaugeKeys[i]) + ": " + std::to_string(*gauge) + "\n";
    }
  }
  text += "tags: [checkin, habits]\n---\n# " + title + "\n\n";
  for (const std::size_t i : kGaugeOrder) {
    text += std::string("- ") + kGaugeLabels[i] + ": ";
    const auto& gauge = checkin.gauges[i];
    text += gauge.has_value() ? std::to_string(*gauge) + "/10\n" : "not recorded\n";
  }
  const Readiness r = readiness(checkin);
  text += "\nReadiness: ";
  text += r.score ? std::to_string(*r.score) + "/100" : "not enough answers";
  text += " (" + std::to_string(r.recorded) + " of " + std::to_string(kGaugeCount) +
          " recorded). Subjective, not a medical measure.\n";
  return text;
}

std::optional<CheckIn> parse_checkin(std::string_view markdown) {
  const pb::FrontMatter fm = pb::parse_front_matter(markdown);
  const std::optional<LocalStamp> when = parse_when(fm, "checkin");
  if (!when) {
    return std::nullopt;
  }
  CheckIn checkin;
  checkin.when = *when;
  for (std::size_t i = 0; i < kGaugeCount; ++i) {
    const pb::FrontMatterField* field = fm.find(kGaugeKeys[i]);
    if (field == nullptr) {
      continue;
    }
    const auto value = parse_number(field->value, 2);
    if (value && *value >= kGaugeMin && *value <= kGaugeMax) {
      checkin.gauges[i] = static_cast<std::uint8_t>(*value);
    }
  }
  return checkin;
}

pb::mcp::CaptureResult save_checkin(const CreateNote& create, const CheckIn& checkin) {
  const std::string base = checkin_path(checkin.when);
  if (base.empty()) {
    return pb::mcp::CaptureResult{false, {}, "the clock does not give a valid date"};
  }
  return save_unique(create, base, checkin_markdown(checkin));
}

pb::mcp::CaptureResult save_checkin(NoteStore& store, const CheckIn& checkin) {
  return save_checkin([&store](std::string_view path,
                               std::string_view content) { return store.create(path, content); },
                      checkin);
}

std::vector<HabitDef> default_habits() {
  const auto make = [](const char* key, const char* label, HabitUnit unit) {
    return HabitDef{key, label, unit, default_bad(key), default_step(key, unit)};
  };
  return {make("deepwork", "Deep work", HabitUnit::Minutes),
          make("unwind", "Break", HabitUnit::Minutes),
          make("exercise", "Exercise", HabitUnit::Minutes),
          make("outside", "Time outside", HabitUnit::Minutes),
          make("reading", "Reading", HabitUnit::Minutes),
          make("family", "Family", HabitUnit::YesNo),
          make("connection", "Social", HabitUnit::Count),
          make("alcohol", "Alcohol", HabitUnit::Count),
          make("herb", "Spice", HabitUnit::Count),
          make("junkfood", "Junk food", HabitUnit::Count),
          make("scrolling", "Scroll", HabitUnit::Minutes)};
}

bool habit_has_sessions(const HabitDef& habit) noexcept {
  if (habit.unit != HabitUnit::Minutes || habit.bad) {
    return false;
  }
  const BuiltIn* known = built_in(habit.key);
  return known == nullptr || known->sessions;
}

bool habit_rates_sessions(const HabitDef& habit) noexcept {
  return habit.key == "deepwork" && habit_has_sessions(habit);
}

std::array<int, 2> habit_presets(const HabitDef& habit) noexcept {
  return habit.key == "unwind" && habit_has_sessions(habit) ? std::array<int, 2>{10, 15}
                                                            : std::array<int, 2>{0, 0};
}

int default_step(std::string_view key, HabitUnit unit) noexcept {
  if (unit != HabitUnit::Minutes) {
    return 0;
  }
  const BuiltIn* known = built_in(key);
  return known != nullptr ? known->step : 10;
}

bool default_bad(std::string_view key) noexcept {
  const BuiltIn* known = built_in(key);
  return known != nullptr && known->bad;
}

std::string_view unit_name(HabitUnit unit) noexcept {
  switch (unit) {
    case HabitUnit::Minutes:
      return "minutes";
    case HabitUnit::YesNo:
      return "yes/no";
    case HabitUnit::Count:
      break;
  }
  return "count";
}

std::optional<HabitUnit> unit_from_name(std::string_view name) noexcept {
  if (name == "minutes") {
    return HabitUnit::Minutes;
  }
  if (name == "count") {
    return HabitUnit::Count;
  }
  if (name == "yes/no" || name == "yesno") {
    return HabitUnit::YesNo;
  }
  return std::nullopt;
}

bool valid_habit_key(std::string_view key) noexcept {
  if (key.empty() || key.size() > kMaxHabitKeyBytes || key[0] < 'a' || key[0] > 'z') {
    return false;
  }
  for (const char c : key) {
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) {
      return false;
    }
  }
  for (const std::string_view taken : kGaugeKeys) {
    if (key == taken) {
      return false;
    }
  }
  for (const std::string_view taken : kReservedKeys) {
    if (key == taken) {
      return false;
    }
  }
  return true;
}

bool valid_habit_label(std::string_view label) noexcept {
  if (label.empty() || label.size() > kMaxHabitLabelBytes || label.front() == ' ' ||
      label.back() == ' ') {
    return false;
  }
  for (const char c : label) {
    // Labels are inline-list items in the front matter.
    if (static_cast<unsigned char>(c) < 0x20 || c == ',' || c == '[' || c == ']' || c == '"' ||
        c == '\'' || c == '#') {
      return false;
    }
  }
  return true;
}

int max_value(HabitUnit unit) noexcept {
  switch (unit) {
    case HabitUnit::Minutes:
      return 1440;
    case HabitUnit::YesNo:
      return 1;
    case HabitUnit::Count:
      break;
  }
  return 99;
}

std::string check_habits(const std::vector<HabitDef>& habits) {
  if (habits.empty() || habits.size() > kMaxHabits) {
    return "give 1 to 12 habits";
  }
  for (std::size_t i = 0; i < habits.size(); ++i) {
    if (!valid_habit_key(habits[i].key)) {
      return "habit key \"" + one_line(habits[i].key, 40) +
             "\" must be 1-24 of a-z, 0-9 and _, start with a letter, and not be a gauge or a "
             "reserved word";
    }
    if (!valid_habit_label(habits[i].label)) {
      return "label of \"" + habits[i].key +
             "\" must be 1-32 bytes, without commas, brackets, quotes or #";
    }
    if (habits[i].step < 0 || habits[i].step > 120 ||
        (habits[i].step != 0 && habits[i].unit != HabitUnit::Minutes)) {
      return "step of \"" + habits[i].key + "\" must be 0 to 120 minutes, on a minutes habit";
    }
    for (std::size_t j = 0; j < i; ++j) {
      if (habits[j].key == habits[i].key) {
        return "habit \"" + habits[i].key + "\" is listed twice";
      }
    }
  }
  return {};
}

std::string habit_config_markdown(const std::vector<HabitDef>& habits, const LocalStamp& when) {
  std::string keys;
  std::string labels;
  std::string units;
  std::string kinds;
  std::string steps;
  std::string table;
  for (const HabitDef& h : habits) {
    const std::string sep = keys.empty() ? "" : ", ";
    keys += sep + h.key;
    labels += sep + h.label;
    units += sep + std::string(unit_name(h.unit));
    kinds += sep + (h.bad ? "bad" : "good");
    steps += sep + std::to_string(h.step);
    table += "- " + h.label + " (`" + h.key + "`): " + std::string(unit_name(h.unit)) +
             (h.bad ? ", to watch" : "") +
             (h.step > 0 ? ", one tap adds " + std::to_string(h.step) + " min" : "") + "\n";
  }
  return header("Habits to track", "habit-config", when) + "habits: [" + keys + "]\nlabels: [" +
         labels + "]\nunits: [" + units + "]\nkinds: [" + kinds + "]\nsteps: [" + steps +
         "]\ntags: [habits]\n---\n# Habits to track\n\n" + table +
         "\nThe newest note in this folder is the one in use.\n";
}

std::optional<std::vector<HabitDef>> parse_habit_config(std::string_view markdown) {
  const pb::FrontMatter fm = pb::parse_front_matter(markdown);
  if (!parse_when(fm, "habit-config")) {
    return std::nullopt;
  }
  const pb::FrontMatterField* keys = fm.find("habits");
  const pb::FrontMatterField* labels = fm.find("labels");
  const pb::FrontMatterField* units = fm.find("units");
  if (keys == nullptr || labels == nullptr || units == nullptr || !keys->is_list ||
      !labels->is_list || !units->is_list || keys->list.size() != labels->list.size() ||
      keys->list.size() != units->list.size()) {
    return std::nullopt;
  }
  // RC5 lists. A note from RC4 has neither: the built-in keys keep their usual family and step.
  const pb::FrontMatterField* kinds = fm.find("kinds");
  const pb::FrontMatterField* steps = fm.find("steps");
  const std::size_t count = keys->list.size();
  if ((kinds != nullptr && (!kinds->is_list || kinds->list.size() != count)) ||
      (steps != nullptr && (!steps->is_list || steps->list.size() != count))) {
    return std::nullopt;
  }
  std::vector<HabitDef> habits;
  for (std::size_t i = 0; i < count; ++i) {
    const std::optional<HabitUnit> unit = unit_from_name(units->list[i]);
    if (!unit) {
      return std::nullopt;
    }
    HabitDef habit{std::string(keys->list[i]), std::string(labels->list[i]), *unit,
                   default_bad(keys->list[i]), default_step(keys->list[i], *unit)};
    if (kinds != nullptr) {
      if (kinds->list[i] != "good" && kinds->list[i] != "bad") {
        return std::nullopt;
      }
      habit.bad = kinds->list[i] == "bad";
    }
    if (steps != nullptr) {
      const std::optional<int> step = parse_number(steps->list[i], 3);
      if (!step) {
        return std::nullopt;
      }
      habit.step = *step;
    }
    habits.push_back(std::move(habit));
  }
  if (!check_habits(habits).empty()) {
    return std::nullopt;
  }
  return habits;
}

pb::mcp::CaptureResult save_habit_config(const CreateNote& create,
                                         const std::vector<HabitDef>& habits,
                                         const LocalStamp& when) {
  if (!valid_stamp(when)) {
    return pb::mcp::CaptureResult{false, {}, "no valid date for the note"};
  }
  if (std::string problem = check_habits(habits); !problem.empty()) {
    return pb::mcp::CaptureResult{false, {}, problem};
  }
  char name[40];
  std::snprintf(name, sizeof name, "habits-%04d-%02d-%02d-%02d%02d.md", when.year, when.month,
                when.day, when.hour, when.minute);
  return save_unique(create, std::string(kConfigFolder) + name,
                     habit_config_markdown(habits, when));
}

std::string check_log(const HabitLog& log, const std::vector<HabitDef>& habits) {
  if (!valid_stamp(log.when)) {
    return "no valid date and time: pass date (YYYY-MM-DD) and time (HH:MM)";
  }
  if (log.values.empty() && log.journal.empty()) {
    return "give at least one habit value or a journal text";
  }
  if (log.journal.size() > kMaxJournalBytes) {
    return "the journal text is longer than 4000 bytes";
  }
  if (log.values.size() > kMaxHabits) {
    return "too many values";
  }
  for (std::size_t i = 0; i < log.values.size(); ++i) {
    const auto& [key, value] = log.values[i];
    const HabitDef* habit = find_habit(habits, key);
    if (habit == nullptr) {
      std::string known;
      for (const HabitDef& h : habits) {
        known += (known.empty() ? "" : ", ") + h.key;
      }
      return "unknown habit \"" + one_line(key, 40) + "\"; tracked habits: " + known;
    }
    if (value < 0 || value > max_value(habit->unit)) {
      return "value of \"" + key + "\" must be 0 to " + std::to_string(max_value(habit->unit)) +
             " (" + std::string(unit_name(habit->unit)) + ")";
    }
    for (std::size_t j = 0; j < i; ++j) {
      if (log.values[j].first == key) {
        return "habit \"" + key + "\" is given twice";
      }
    }
  }
  return {};
}

std::string habit_log_markdown(const HabitLog& log, const std::vector<HabitDef>& habits) {
  const std::string title = "Habits " + date_text(log.when) + " " + time_text(log.when);
  std::string text = header(title, "habit-log", log.when);
  for (const auto& [key, value] : log.values) {
    text += key + ": " + std::to_string(value) + "\n";
  }
  if (!log.journal.empty()) {
    text += "journal: yes\n";
  }
  text += "source: " + one_line(log.source.empty() ? "device" : log.source, 64) + "\n";
  text += "tags: [habits";
  text += log.journal.empty() ? "]\n" : ", journal]\n";
  text += "---\n# " + title + "\n\n";
  for (const auto& [key, value] : log.values) {
    const HabitDef* habit = find_habit(habits, key);
    text += "- " + (habit != nullptr ? habit->label : key) + ": " +
            value_text(value, habit != nullptr ? habit->unit : HabitUnit::Count) + "\n";
  }
  if (!log.journal.empty()) {
    text += (log.values.empty() ? "" : "\n") + std::string(kJournalHeading) + log.journal;
    if (log.journal.back() != '\n') {
      text += "\n";
    }
  }
  return text;
}

std::optional<HabitLog> parse_habit_log(std::string_view markdown) {
  const pb::FrontMatter fm = pb::parse_front_matter(markdown);
  const std::optional<LocalStamp> when = parse_when(fm, "habit-log");
  if (!when) {
    return std::nullopt;
  }
  HabitLog log;
  log.when = *when;
  for (const pb::FrontMatterField& field : fm.fields) {
    if (field.key == "source") {
      log.source = std::string(field.value);
    } else if (!field.is_list && valid_habit_key(field.key)) {
      if (const auto value = parse_number(field.value, 4); value.has_value()) {
        log.values.emplace_back(std::string(field.key), *value);
      }
    }
  }
  const std::size_t at = fm.body.find(kJournalHeading);
  if (at != std::string_view::npos) {
    std::string_view journal = fm.body.substr(at + kJournalHeading.size());
    while (!journal.empty() && journal.back() == '\n') {
      journal.remove_suffix(1);
    }
    log.journal = std::string(journal.substr(0, kMaxJournalBytes));
  }
  return log;
}

pb::mcp::CaptureResult save_habit_log(const CreateNote& create, const HabitLog& log,
                                      const std::vector<HabitDef>& habits) {
  if (std::string problem = check_log(log, habits); !problem.empty()) {
    return pb::mcp::CaptureResult{false, {}, problem};
  }
  return save_unique(create, std::string(kHabitsFolder) + stamp_name(log.when) + "-log.md",
                     habit_log_markdown(log, habits));
}

namespace {

// The notes under Areas, sorted by path (so by date within a folder).
std::vector<NoteInfo> area_notes(NoteStore& store) {
  std::vector<NoteInfo> notes;
  store.list(pb::folder_name(pb::Place::Areas), pb::kMaxDepth, 4000, notes);
  std::sort(notes.begin(), notes.end(),
            [](const NoteInfo& a, const NoteInfo& b) { return a.path < b.path; });
  return notes;
}

// The newest valid configuration among `notes`, else the defaults.
std::vector<HabitDef> habits_from(NoteStore& store, const std::vector<NoteInfo>& notes,
                                  std::size_t& notes_read) {
  std::string text;
  for (auto it = notes.rbegin(); it != notes.rend(); ++it) {
    if (it->path.rfind(kConfigFolder, 0) != 0 || !pb::validate_note_path(it->path).ok() ||
        store.read(it->path, kMaxHabitNoteBytes, text) != StoreStatus::Ok) {
      continue;
    }
    ++notes_read;
    if (auto habits = parse_habit_config(text); habits.has_value()) {
      return std::move(*habits);
    }
  }
  return default_habits();
}

bool ends_with(std::string_view text, std::string_view tail) noexcept {
  return text.size() >= tail.size() && text.substr(text.size() - tail.size()) == tail;
}

// Adds a value to the day's total of a habit: a sum, or "any" for yes/no.
void add_value(const HabitHistory& history, DaySummary& summary, std::string_view key, int value) {
  for (std::size_t h = 0; h < history.habits.size(); ++h) {
    if (history.habits[h].key != key) {
      continue;
    }
    std::optional<int>& total = summary.habits[h];
    const int before = total.value_or(0);
    total = history.habits[h].unit == HabitUnit::YesNo ? std::max(before, value) : before + value;
  }
}

void add_day_note(const HabitHistory& history, DaySummary& summary, const DayNote& note) {
  for (const auto& [key, value] : note.values) {
    add_value(history, summary, key, value);
  }
  for (const Session& session : note.sessions) {
    for (std::size_t h = 0; h < history.habits.size(); ++h) {
      if (history.habits[h].key == session.habit && summary.sessions[h] < 255) {
        ++summary.sessions[h];
        summary.satisfying[h] =
            static_cast<std::uint8_t>(summary.satisfying[h] + (session.satisfaction == 3 ? 1 : 0));
      }
    }
  }
  summary.sleep_hours = note.sleep_hours;
  summary.pain_place = note.pain_place;
  summary.pain = note.pain;
  summary.priority = note.priority;
  summary.kept = note.kept;
  summary.day_rating = note.day_rating;
}

}  // namespace

std::vector<HabitDef> load_habits(NoteStore& store) {
  std::size_t notes_read = 0;
  return habits_from(store, area_notes(store), notes_read);
}

HabitHistory build_history(NoteStore& store, const LocalStamp& today, int days,
                           bool with_journals) {
  HabitHistory history;
  days = std::clamp(days, 1, kMaxHistoryDays);
  const long last = day_number(today.year, today.month, today.day);
  const long first = last - days + 1;

  const std::vector<NoteInfo> notes = area_notes(store);
  history.habits = habits_from(store, notes, history.notes_read);
  std::string text;

  history.days.resize(static_cast<std::size_t>(days));
  for (std::size_t i = 0; i < history.days.size(); ++i) {
    history.days[i].date = stamp_from_day_number(first + static_cast<long>(i));
    history.days[i].habits.resize(history.habits.size());
    history.days[i].sessions.resize(history.habits.size());
    history.days[i].satisfying.resize(history.habits.size());
  }
  std::vector<std::array<int, kGaugeCount>> sums(history.days.size());
  std::vector<std::array<int, kGaugeCount>> counts(history.days.size());

  for (const NoteInfo& note : notes) {
    // Areas/Habits/yyyy-mm/yyyy-mm-dd-....md: the date is in the name.
    const std::string& p = note.path;
    if (!is_habit_path(p) || p.rfind(kConfigFolder, 0) == 0 ||
        p.size() < kHabitsFolder.size() + 18) {
      continue;
    }
    const std::optional<LocalStamp> named =
        parse_day(std::string_view(p).substr(kHabitsFolder.size() + 8, 10));
    if (!named) {
      continue;
    }
    const long day = day_number(named->year, named->month, named->day);
    if (day < first || day > last || !pb::validate_note_path(p).ok() ||
        store.read(p, kMaxHabitNoteBytes, text) != StoreStatus::Ok) {
      continue;
    }
    ++history.notes_read;
    const auto slot = static_cast<std::size_t>(day - first);
    DaySummary& summary = history.days[slot];
    if (ends_with(p, kDayNoteSuffix)) {
      if (const std::optional<DayNote> day_note = parse_day_note(text); day_note.has_value()) {
        add_day_note(history, summary, *day_note);
      }
    } else if (const std::optional<CheckIn> checkin = parse_checkin(text); checkin.has_value()) {
      ++summary.checkins;
      summary.last_checkin =
          std::max(summary.last_checkin, checkin->when.hour * 60 + checkin->when.minute);
      for (std::size_t g = 0; g < kGaugeCount; ++g) {
        if (const auto& gauge = checkin->gauges[g]; gauge.has_value()) {
          sums[slot][g] += *gauge;
          ++counts[slot][g];
        }
      }
    } else if (const std::optional<HabitLog> log = parse_habit_log(text); log.has_value()) {
      for (const auto& [key, value] : log->values) {
        add_value(history, summary, key, value);
      }
      if (with_journals && !log->journal.empty()) {
        summary.journals.push_back(time_text(log->when) + " " + log->journal);
      }
    }
  }
  for (std::size_t i = 0; i < history.days.size(); ++i) {
    for (std::size_t g = 0; g < kGaugeCount; ++g) {
      if (counts[i][g] > 0) {
        history.days[i].gauges[g] = static_cast<double>(sums[i][g]) / counts[i][g];
      }
    }
    history.days[i].readiness = readiness_of_means(history.days[i].gauges);
  }
  return history;
}

}  // namespace pb::memory
