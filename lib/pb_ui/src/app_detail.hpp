// Pocket Brain screens: helpers shared by the Pocket Habit sources. Not a public header.
// SPDX-License-Identifier: MIT
#pragma once

#include <array>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <string>

#include "pb/memory/habits.hpp"

namespace pb::ui::detail {

inline constexpr int kNone = -1;         // a question left without an answer
inline constexpr int kNoPriority = 100;  // the answer "No priority"
// Today and the 30 days before it: the week on the tiles and the 30-day averages.
inline constexpr int kHistoryDays = 31;

inline std::size_t sz(int i) noexcept { return static_cast<std::size_t>(i); }

// Replaces {0}, {1}, ... in a pattern.
std::string fmt(const char* pattern, std::initializer_list<std::string> args);
std::string hhmm(int minutes);           // 14:32
std::string short_minutes(int minutes);  // 45m, 1h30: for a compact tile
std::string lower_first(std::string s);
// 0..100 from the answers given (kNone = skipped), with at least three of them.
std::optional<int> readiness_of(const std::array<int, pb::memory::kGaugeCount>& gauges);
long day_of(const pb::memory::LocalStamp& s);

}  // namespace pb::ui::detail
