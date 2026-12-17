// Pocket Brain memory: helpers shared by the habit sources. Not a public header.
// SPDX-License-Identifier: MIT
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "pb/front_matter.hpp"
#include "pb/memory/habits.hpp"

namespace pb::memory::detail {

inline constexpr std::string_view kConfigFolder = "Areas/Habits/config/";
inline constexpr std::size_t kMaxHabitNoteBytes = 16 * 1024;
inline constexpr std::string_view kDayNoteSuffix = "-day.md";

// Digits only, at most `max_digits` of them.
std::optional<int> parse_number(std::string_view text, std::size_t max_digits);
// The date and time fields of a habit note of `type`.
std::optional<LocalStamp> parse_when(const pb::FrontMatter& fm, std::string_view type);
std::string date_text(const LocalStamp& w);  // 2026-12-17
std::string time_text(const LocalStamp& w);  // 07:42
// title, type, date and time lines of the front matter.
std::string header(std::string_view title, std::string_view type, const LocalStamp& w);
// One line, no control characters: names and labels.
std::string one_line(std::string_view text, std::size_t max_bytes);
const HabitDef* find_habit(const std::vector<HabitDef>& habits, std::string_view key);
std::string value_text(int value, HabitUnit unit);  // "30 min", "yes", "3"

}  // namespace pb::memory::detail
