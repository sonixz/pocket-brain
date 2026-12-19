// The Pocket Habit engine: from a profile and the days already noted, what
// today asks and how each goal and limit stands. No network, no clock of its
// own, no state kept: the same inputs give the same numbers on a reader and on
// a computer.
//
// The rules are those of docs/pocket-habit-presets.md (Loop 028): M1-M7 for the
// mode of a day, T2 and T7 for the budget, G3-G9 for a day, C1-C8 for the
// counts and the state. docs/pocket-habit-engine.md says where this prototype
// reads a rule more precisely than its text.
//
// A prototype (Loop 026, D-097): host library, linked by no firmware.
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "pb/profile/profile.hpp"

namespace pb::profile {

// A calendar day as a count of days (1970-01-01 = 0), so that weeks and
// windows are plain arithmetic.
using Day = int;

std::optional<Day> parse_day(std::string_view text);  // "2027-06-17"
std::string day_text(Day day);
int day_of_week(Day day) noexcept;  // 0 = Monday

// What the card holds for one day. Only days with an entry are listed.
struct DayEntry {
  Day day = 0;
  std::optional<Mode> mode;        // written in the day note; absent on today's readers
  int checkins = 0;                // check-ins saved that day
  std::optional<int> sleep_hours;  // the morning answer
  std::optional<int> kept;         // the evening answer on the priority: 0 no, 1 partly, 2 yes
  std::vector<std::pair<std::string, int>> values;  // totals by habit key; 0 is a logged zero
};

// A camping period declared by the person: both days included; no `to` means
// "until switched back".
struct Period {
  Day from = 0;
  std::optional<Day> to;
};

struct History {
  Day in_use_since = 0;  // the first day the profile was in use
  std::vector<Period> camping;
  std::vector<DayEntry> days;
};

enum class State : std::uint8_t { Paused, Starting, Quiet, Steady, Building };
std::string_view state_name(State state) noexcept;

struct TargetStanding {
  const Target* target = nullptr;
  // Today.
  bool open = false;
  int amount = 0;  // meaningful when open
  bool noted = false;
  int value = 0;  // meaningful when noted
  bool done = false;
  // This week, Monday to Sunday.
  int week_open_days = 0;
  int week_needed_days = 0;  // counted in days
  int week_done_days = 0;    // counted in days
  int week_target = 0;       // a total
  int week_done = 0;         // a total
  bool week_reached = false;
  // The last 28 days, today left out until it is done.
  int rhythm_open_days = 0;
  int rhythm_done_days = 0;
  int rhythm_done = 0;    // a total
  int rhythm_target = 0;  // a total
  // The four weeks before this one.
  int weeks_kept = 0;
  int weeks_of = 0;
  State state = State::Building;
  bool returned = false;
};

struct Standing {
  Day today = 0;
  Mode mode = Mode::Weekday;
  int budget_minutes = 0;
  int planned_minutes = 0;
  int logged_minutes = 0;
  int noted_days_7 = 0;
  int noted_days_28 = 0;
  std::vector<TargetStanding> targets;  // goals in the profile's order, then limits
};

// The mode of a day (M2 to M4): its day note's, else camping inside a declared
// period, else weekend or weekday by the profile's weekend days.
Mode mode_of(const Profile& profile, const History& history, Day day);

Standing compute_standing(const Profile& profile, const History& history, Day today);

// The standing as JSON, in the shape of the `expected` object of a scenario
// (contracts/pocket-habit-presets/1/scenarios/).
std::string standing_json(const Standing& standing);

// A history from a scenario file: `in_use_since`, `camping`, `days`. Sets
// `today` and `profile_file` too. "" when read, else what is wrong.
std::string read_scenario(std::string_view json, History& history, Day& today,
                          std::string& profile_file);

// A history from what the reader's own pb_habit_summary tool answers
// (`structuredContent`): the days, their check-ins, sleep, priority and habit
// totals. That answer holds no mode and no period: pass the periods and the
// first day in use. "" when read, else what is wrong.
std::string read_summary(std::string_view structured_json, History& history);

// A history from the reader's own code (pb::memory::build_history), as a port to
// the firmware would take it: the notes on the card, no network and no JSON. It
// holds no mode and no period either. Build it with journals, or a day that
// holds nothing but a journal text is not seen as an entry.
void read_history(const pb::memory::HabitHistory& reader, History& history);

}  // namespace pb::profile
