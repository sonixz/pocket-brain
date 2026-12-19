// Pocket Habit profile, format pocket-habit-profile/1: the document and its judge.
//
// A profile is one JSON file of at most kMaxProfileBytes. It holds the list of
// habits the reader already knows (pb::memory::HabitDef), three modes of day
// with a time budget each, and up to six goals and limits. The contract, with
// its examples and their expected verdicts, is contracts/pocket-habit-profile/1/.
//
// check_profile() is the judge of record: a profile is in use only when it
// returns no problem. It is strict on purpose (the same bytes must mean the same
// thing to every reader): no unknown field, no duplicate key, no number written
// as a fraction, nothing after the document.
//
// A prototype (Loop 026, D-097): host library, linked by no firmware.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "pb/memory/habits.hpp"

namespace pb::profile {

inline constexpr std::string_view kFormat = "pocket-habit-profile/1";
inline constexpr std::size_t kMaxProfileBytes = 8192;
inline constexpr std::size_t kMaxTargets = 6;  // goals and limits together
inline constexpr std::size_t kMaxDepth = 8;    // nesting of the document, `x` included
inline constexpr int kMaxBudgetMinutes = 960;
inline constexpr int kMaxMinutesEach = 240;
inline constexpr int kWindowDays = 28;
inline constexpr int kWeeks = 4;

enum class Mode : std::uint8_t { Weekday, Weekend, Camping };
inline constexpr std::size_t kModeCount = 3;
inline constexpr std::array<std::string_view, kModeCount> kModeNames = {"weekday", "weekend",
                                                                        "camping"};
// Monday first, as the reader's screens count a week.
inline constexpr std::array<std::string_view, 7> kDayNames = {"mon", "tue", "wed", "thu",
                                                              "fri", "sat", "sun"};

enum class Routine : std::uint8_t { Full, Short };
enum class Counting : std::uint8_t { Days, Total };
enum class Signal : std::uint8_t { None, Checkin, PriorityKept, SleepHours };

std::string_view signal_name(Signal signal) noexcept;  // "" for None
std::optional<Mode> mode_from_name(std::string_view name) noexcept;

struct ModeRule {
  int budget_minutes = 0;
  Routine routine = Routine::Full;
};

// A goal or a limit: one habit (or, for a goal, one signal the reader records anyway).
struct Target {
  bool limit = false;
  std::string habit;  // "" when the target is on a signal
  Signal signal = Signal::None;
  Counting counting = Counting::Days;
  std::array<std::optional<int>, kModeCount> amounts{};  // no amount = paused in that mode
  int days_per_week = 0;                                 // 0 = not given
  std::optional<int> minutes_each;                       // time one occurrence takes
};

struct Text {
  std::string en;
  std::string fr;
};

struct Profile {
  std::string id;
  Text name;
  Text summary;
  std::vector<pb::memory::HabitDef> habits;
  std::array<bool, 7> weekend{};  // Monday first
  std::array<ModeRule, kModeCount> modes{};
  std::vector<Target> goals;
  std::vector<Target> limits;
};

// One reason a profile is refused. `code` is stable and listed in the contract;
// `where` names the field ("goals[1].amounts.weekday", "" for the whole file);
// `message` is a sentence in English for a person.
struct Problem {
  std::string code;
  std::string where;
  std::string message;
};

struct Checked {
  std::optional<Profile> profile;  // set only when there is no problem
  std::vector<Problem> problems;
  [[nodiscard]] bool ok() const noexcept { return problems.empty() && profile.has_value(); }
};

// The judge. Never throws; a refused profile gives no Profile at all, so a
// caller cannot use half of one.
Checked check_profile(std::string_view bytes);

// The habit a target is on, or nullptr (a signal, or a key that is not listed).
const pb::memory::HabitDef* find_habit(const Profile& profile, std::string_view key) noexcept;

// Open days of a week with no camping: the weekdays when the target has a
// weekday amount, plus the weekend days when it has a weekend amount; 7 when
// that is 0 (a target that only exists in camping).
int ordinary_open_days(const Profile& profile, const Target& target) noexcept;

// Minutes the goal plans on a day of that mode (0 when it has no amount there,
// and for every limit): the amount for a habit in minutes, else amount x minutes_each.
int planned_minutes(const Profile& profile, const Target& target, Mode mode) noexcept;

// The profile's habit list as the arguments of the reader's pb_habit_setup tool:
// the one part of a profile that RC5 and RC6 can take today.
std::string habit_setup_arguments(const Profile& profile);

// Lower-case hexadecimal SHA-256 of the bytes: the identity of a profile.
std::string digest_hex(std::string_view bytes);

}  // namespace pb::profile
