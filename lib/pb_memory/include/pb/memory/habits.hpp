// Pocket Brain memory: daily check-ins, habits and journal (Pocket Habit, D-029).
// SPDX-License-Identifier: MIT
//
// Everything is a Markdown note under Areas/Habits/, with its values in the
// front matter, so the notebook's search, reading and MCP access work on it as
// on any note:
//   Areas/Habits/2026-12/2026-12-17-0742.md       check-in: five gauges 1..10
//   Areas/Habits/2026-12/2026-12-17-1830-log.md   habit values and/or journal
//   Areas/Habits/config/habits-2026-12-17-1830.md the habits to track (latest wins)
// A skipped value is absent from the note: "not recorded" is never a number.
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
inline constexpr std::size_t kGaugeCount = 5;
inline constexpr std::uint8_t kGaugeMin = 1;
inline constexpr std::uint8_t kGaugeMax = 10;
// The readiness score needs at least this many recorded gauges.
inline constexpr std::size_t kMinGaugesForReadiness = 3;
inline constexpr std::size_t kMaxHabits = 8;
inline constexpr std::size_t kMaxHabitKeyBytes = 24;
inline constexpr std::size_t kMaxHabitLabelBytes = 32;
inline constexpr std::size_t kMaxJournalBytes = 4000;
inline constexpr int kMaxHistoryDays = 90;

// Gauge keys, in the order they are asked and stored.
inline constexpr std::array<std::string_view, kGaugeCount> kGaugeKeys = {
    "energy", "recovery", "mood", "comfort", "motivation"};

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
};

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
  std::vector<std::string> journals;  // texts, only when asked for
};

struct HabitHistory {
  std::vector<HabitDef> habits;  // the current configuration
  std::vector<DaySummary> days;  // oldest first, one per day, no gaps
  std::size_t notes_read = 0;
};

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
std::vector<HabitDef> default_habits();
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
