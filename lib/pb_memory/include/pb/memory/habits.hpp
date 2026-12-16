// Pocket Brain memory: daily check-ins (Pocket Habit, D-029).
// SPDX-License-Identifier: MIT
//
// A check-in is one Markdown note under Areas/Habits/<yyyy-mm>/, with the
// values in its front matter, so the notebook's search, reading and MCP
// access work on it as on any note. Five gauges, each 1 to 10 where 10 is the
// favourable state, and each one can be skipped. A skipped gauge is absent
// from the note: "not recorded" is never written as a number.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "pb/mcp/notebook_tools.hpp"
#include "pb/memory/note_store.hpp"

namespace pb::memory {

inline constexpr std::string_view kHabitsFolder = "Areas/Habits/";
inline constexpr std::size_t kGaugeCount = 5;
inline constexpr std::uint8_t kGaugeMin = 1;
inline constexpr std::uint8_t kGaugeMax = 10;
// The readiness score needs at least this many recorded gauges.
inline constexpr std::size_t kMinGaugesForReadiness = 3;

// Gauge keys, in the order they are asked and stored.
inline constexpr std::array<std::string_view, kGaugeCount> kGaugeKeys = {
    "energy", "recovery", "mood", "comfort", "motivation"};

// Local wall-clock time of the check-in.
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

// True for a plausible calendar date and time (years 2024 to 2099).
bool valid_stamp(const LocalStamp& when) noexcept;

// True when a card path holds habit data (needs the "habits" permission).
bool is_habit_path(std::string_view path) noexcept;

// Areas/Habits/2026-12/2026-12-17-0742.md, or "" for an invalid stamp.
std::string checkin_path(const LocalStamp& when);

// Mean of the recorded gauges on a 0..100 scale (1 -> 0, 10 -> 100).
Readiness readiness(const CheckIn& checkin) noexcept;

std::string checkin_markdown(const CheckIn& checkin);

// Reads a check-in back from its note; nullopt if it is not one.
std::optional<CheckIn> parse_checkin(std::string_view markdown);

// Writes the note; if the minute is taken, tries -2 to -4. The result's path
// is the note written.
pb::mcp::CaptureResult save_checkin(NoteStore& store, const CheckIn& checkin);

}  // namespace pb::memory
