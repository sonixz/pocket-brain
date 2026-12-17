// Pocket Brain memory: daily check-ins, habits and journal (Pocket Habit, D-029).
// SPDX-License-Identifier: MIT
//
// Everything is a Markdown note under Areas/Habits/, with its values in the
// front matter, so the notebook's search, reading and MCP access work on it as
// on any note:
//   Areas/Habits/2026-12/2026-12-17-0742.md       check-in: six gauges 1..10
//   Areas/Habits/2026-12/2026-12-17-1830-log.md   habit values and/or journal (agents)
//   Areas/Habits/2026-12/2026-12-17-day.md        the device's own entries of the day (D-032)
//   Areas/Habits/config/habits-2026-12-17-1830.md the habits to track (latest wins)
// A skipped value is absent from the note: "not recorded" is never a number.
// A value of 0 in a day note is a logged zero ("none today"), which is not the same.
//
// Check-in, log and configuration notes are written once and never changed. The
// day note is the one exception: the device rewrites it at each entry, through a
// NoteReplacer that only the device's own screens hold.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "pb/mcp/notebook_tools.hpp"
#include "pb/memory/note_store.hpp"

namespace pb::memory {

inline constexpr std::string_view kHabitsFolder = "Areas/Habits/";
inline constexpr std::size_t kGaugeCount = 6;
inline constexpr std::uint8_t kGaugeMin = 1;
inline constexpr std::uint8_t kGaugeMax = 10;
// The readiness score needs at least this many recorded gauges.
inline constexpr std::size_t kMinGaugesForReadiness = 3;
inline constexpr std::size_t kMaxHabits = 12;
inline constexpr std::size_t kMaxHabitKeyBytes = 24;
inline constexpr std::size_t kMaxHabitLabelBytes = 32;
inline constexpr std::size_t kMaxJournalBytes = 4000;
inline constexpr int kMaxHistoryDays = 90;

// Gauge keys as stored. The first five are those of RC4, in its order, so its
// notes read unchanged; "calm" was added in RC5. On the screen "recovery" is
// shown as Sleep (how well) and "comfort" as Body.
inline constexpr std::array<std::string_view, kGaugeCount> kGaugeKeys = {
    "energy", "recovery", "mood", "comfort", "motivation", "calm"};
// The order the gauges are asked and shown in: sleep, energy, mood, body, calm, motivation.
inline constexpr std::array<std::size_t, kGaugeCount> kGaugeOrder = {1, 0, 2, 3, 5, 4};

// Local wall-clock time.
struct LocalStamp {
  int year = 0;
  int month = 0;  // 1..12
  int day = 0;    // 1..31
  int hour = 0;
  int minute = 0;
};

struct CheckIn {
  LocalStamp when;
  std::array<std::optional<std::uint8_t>, kGaugeCount> gauges{};
};

struct Readiness {
  std::size_t recorded = 0;
  std::optional<int> score;  // 0..100, only with enough recorded gauges
};

enum class HabitUnit : std::uint8_t { Minutes, Count, YesNo };

struct HabitDef {
  std::string key;    // a-z, 0-9 and _, starts with a letter
  std::string label;  // shown on the device
  HabitUnit unit = HabitUnit::Count;
  bool bad = false;  // a habit to watch (alcohol, scrolling); shown in its own section
  int step = 0;      // minutes one tap adds; 0 = no one-tap amount (minutes only)
};

// What the screens do with a habit beyond its unit. Sessions and the two
// options below belong to the built-in keys; they are not settings.
bool habit_has_sessions(const HabitDef& habit) noexcept;    // a timer can be started
bool habit_rates_sessions(const HabitDef& habit) noexcept;  // "did I move forward?" after one
// Session lengths offered before an open one (0 = none), for a short break.
std::array<int, 2> habit_presets(const HabitDef& habit) noexcept;
// The usual step and family of a built-in key, for a configuration that gives none.
int default_step(std::string_view key, HabitUnit unit) noexcept;
bool default_bad(std::string_view key) noexcept;

// Habit values and an optional journal text, from the device or an agent.
struct HabitLog {
  LocalStamp when;
  std::vector<std::pair<std::string, int>> values;  // key, value
  std::string journal;                              // free text, may be empty
  std::string source;                               // "device" or the agent's name
};

// One calendar day of history.
struct DaySummary {
  LocalStamp date;                                          // hour and minute are 0
  std::array<std::optional<double>, kGaugeCount> gauges{};  // mean of the day's check-ins
  std::optional<int> readiness;                             // from the means above
  std::vector<std::optional<int>> habits;                   // per HabitDef: sum (yes/no: 1 if any)
  std::size_t checkins = 0;
  int last_checkin = -1;              // minute of the day of the latest check-in, -1 if none
  std::vector<std::string> journals;  // texts, only when asked for
  // From the day note (RC5). Absent means not asked or skipped.
  std::vector<std::uint8_t> sessions;    // per HabitDef: timed sessions that day
  std::vector<std::uint8_t> satisfying;  // per HabitDef: sessions rated "moved forward"
  std::optional<int> sleep_hours;        // 5 = under 6, 6, 7, 8, 9 = 9 or more
  std::optional<int> pain_place;         // index in kPainPlaces; 0 = no pain
  std::optional<int> pain;               // 0 (no pain) to 10
  std::string priority;                  // a habit key, "none", or "" when not asked
  std::optional<int> kept;               // the priority: 0 no, 1 partly, 2 yes
  std::optional<int> day_rating;         // 1..10, asked in the evening
};

struct HabitHistory {
  std::vector<HabitDef> habits;  // the current configuration
  std::vector<DaySummary> days;  // oldest first, one per day, no gaps
  std::size_t notes_read = 0;
};

// ---- The day note: what the device itself records for one day ----------------

inline constexpr std::size_t kMaxSessionsPerDay = 24;
inline constexpr std::size_t kMaxDayValues = 16;
inline constexpr std::array<std::string_view, 6> kPainPlaces = {"none", "head",   "back",
                                                                "neck", "joints", "other"};
inline constexpr int kSleepHoursMin = 5;  // stands for "under 6"
inline constexpr int kSleepHoursMax = 9;  // stands for "9 or more"

struct Session {
  std::string habit;
  int start = 0;         // minute of the day it started
  int minutes = 0;       // its length
  int satisfaction = 0;  // 0 not asked or skipped, 1 not really, 2 so-so, 3 moved forward
};

struct RunningSession {
  std::string habit;
  LocalStamp start;
  int target = 0;  // minutes aimed for, 0 = open
};

struct DayNote {
  LocalStamp when;  // the day; hour and minute of the last change
  // Totals of the day entered on the device, in the order first logged. A key
  // present with 0 is a logged zero; an absent key means nothing was logged.
  std::vector<std::pair<std::string, int>> values;
  std::vector<Session> sessions;  // their minutes are already in `values`
  std::optional<int> sleep_hours;
  std::optional<int> pain_place;
  std::optional<int> pain;
  std::string priority;
  std::optional<int> kept;
  std::optional<int> day_rating;
  bool evening_done = false;  // the evening routine was saved
  std::optional<RunningSession> running;

  [[nodiscard]] const int* value(std::string_view key) const noexcept;
  void set_value(std::string_view key, int value);
  void erase_value(std::string_view key);
};

// Areas/Habits/2026-12/2026-12-17-day.md, or "" for an invalid date.
std::string day_note_path(const LocalStamp& day);
// "" when the note can be written, else the reason.
std::string check_day_note(const DayNote& note);
std::string day_note_markdown(const DayNote& note, const std::vector<HabitDef>& habits);
std::optional<DayNote> parse_day_note(std::string_view markdown);
// The note of that day, or nullopt when there is none (or it cannot be read).
std::optional<DayNote> load_day_note(NoteStore& store, const LocalStamp& day);
// Writes the note in place of the day's earlier one.
pb::mcp::CaptureResult save_day_note(NoteReplacer& writer, const DayNote& note,
                                     const std::vector<HabitDef>& habits);

// Creates one note; the engine passes its own create (it also indexes).
using CreateNote = std::function<StoreStatus(std::string_view path, std::string_view content)>;

// True for a plausible calendar date and time (years 2024 to 2099).
bool valid_stamp(const LocalStamp& when) noexcept;
// Days since 1970-01-01 (proleptic Gregorian calendar).
long day_number(int year, int month, int day) noexcept;
LocalStamp stamp_from_day_number(long days) noexcept;

// "2026-12-17" (a valid date, time 00:00) and "07:42" (hour, minute).
std::optional<LocalStamp> parse_day(std::string_view text);
std::optional<std::pair<int, int>> parse_hour_minute(std::string_view text);

// True when a card path holds habit data (needs the "habits" permission).
bool is_habit_path(std::string_view path) noexcept;

// Areas/Habits/2026-12/2026-12-17-0742.md, or "" for an invalid stamp.
std::string checkin_path(const LocalStamp& when);

// Mean of the recorded gauges on a 0..100 scale (1 -> 0, 10 -> 100).
Readiness readiness(const CheckIn& checkin) noexcept;

std::string checkin_markdown(const CheckIn& checkin);
// Reads a check-in back from its note; nullopt if it is not one.
std::optional<CheckIn> parse_checkin(std::string_view markdown);
// Writes the note; if the minute is taken, tries -2 to -4.
pb::mcp::CaptureResult save_checkin(NoteStore& store, const CheckIn& checkin);
pb::mcp::CaptureResult save_checkin(const CreateNote& create, const CheckIn& checkin);

// Habits.
// The set used when the card holds no configuration: seven good habits and four
// to watch (D-031).
std::vector<HabitDef> default_habits();
// The newest valid configuration on the card, else the defaults.
std::vector<HabitDef> load_habits(NoteStore& store);
std::string_view unit_name(HabitUnit unit) noexcept;  // "minutes", "count", "yes/no"
std::optional<HabitUnit> unit_from_name(std::string_view name) noexcept;
bool valid_habit_key(std::string_view key) noexcept;
bool valid_habit_label(std::string_view label) noexcept;
// Largest value one log may hold for the unit (1440 minutes, 99, 1).
int max_value(HabitUnit unit) noexcept;
// "" when the list is valid, else the reason.
std::string check_habits(const std::vector<HabitDef>& habits);
std::string habit_config_markdown(const std::vector<HabitDef>& habits, const LocalStamp& when);
std::optional<std::vector<HabitDef>> parse_habit_config(std::string_view markdown);
pb::mcp::CaptureResult save_habit_config(const CreateNote& create,
                                         const std::vector<HabitDef>& habits,
                                         const LocalStamp& when);

// Logs. Values must be checked against the habits first (check_log).
std::string check_log(const HabitLog& log, const std::vector<HabitDef>& habits);
std::string habit_log_markdown(const HabitLog& log, const std::vector<HabitDef>& habits);
std::optional<HabitLog> parse_habit_log(std::string_view markdown);
pb::mcp::CaptureResult save_habit_log(const CreateNote& create, const HabitLog& log,
                                      const std::vector<HabitDef>& habits);

// The `days` days ending on `today` (1..90), from the notes on the card.
HabitHistory build_history(NoteStore& store, const LocalStamp& today, int days, bool with_journals);

}  // namespace pb::memory
