// SPDX-License-Identifier: MIT
#include "pb/memory/habits.hpp"

#include <cstdio>

#include "pb/front_matter.hpp"
#include "pb/note_path.hpp"

namespace pb::memory {
namespace {

constexpr std::array<const char*, kGaugeCount> kGaugeLabels = {"Energy", "Recovery", "Mood",
                                                               "Comfort", "Motivation"};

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

// 2026-12-17-0742 (file name) or 2026-12-17 07:42 (title).
std::string stamp_name(const LocalStamp& w) {
  char text[32];
  std::snprintf(text, sizeof text, "%04d-%02d/%04d-%02d-%02d-%02d%02d", w.year, w.month, w.year,
                w.month, w.day, w.hour, w.minute);
  return text;
}

std::string stamp_title(const LocalStamp& w) {
  char text[40];
  std::snprintf(text, sizeof text, "Check-in %04d-%02d-%02d %02d:%02d", w.year, w.month, w.day,
                w.hour, w.minute);
  return text;
}

}  // namespace

bool valid_stamp(const LocalStamp& w) noexcept {
  return w.year >= 2024 && w.year <= 2099 && w.month >= 1 && w.month <= 12 && w.day >= 1 &&
         w.day <= days_in_month(w.year, w.month) && w.hour >= 0 && w.hour <= 23 && w.minute >= 0 &&
         w.minute <= 59;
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
  const LocalStamp& w = checkin.when;
  const std::string title = stamp_title(w);
  std::string text = "---\ntitle: " + title + "\ntype: checkin\n";
  char when[48];
  std::snprintf(when, sizeof when, "date: %04d-%02d-%02d\ntime: \"%02d:%02d\"\n", w.year, w.month,
                w.day, w.hour, w.minute);
  text += when;
  for (std::size_t i = 0; i < kGaugeCount; ++i) {
    if (const auto& gauge = checkin.gauges[i]; gauge.has_value()) {
      text += std::string(kGaugeKeys[i]) + ": " + std::to_string(*gauge) + "\n";
    }
  }
  text += "tags: [checkin, habits]\n---\n# " + title + "\n\n";
  for (std::size_t i = 0; i < kGaugeCount; ++i) {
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
  const pb::FrontMatterField* type = fm.find("type");
  const pb::FrontMatterField* date = fm.find("date");
  const pb::FrontMatterField* time = fm.find("time");
  if (!fm.ok() || type == nullptr || type->value != "checkin" || date == nullptr ||
      time == nullptr || date->value.size() != 10 || time->value.size() != 5 ||
      date->value[4] != '-' || date->value[7] != '-' || time->value[2] != ':') {
    return std::nullopt;
  }
  const auto year = parse_number(date->value.substr(0, 4), 4);
  const auto month = parse_number(date->value.substr(5, 2), 2);
  const auto day = parse_number(date->value.substr(8, 2), 2);
  const auto hour = parse_number(time->value.substr(0, 2), 2);
  const auto minute = parse_number(time->value.substr(3, 2), 2);
  if (!year || !month || !day || !hour || !minute) {
    return std::nullopt;
  }
  CheckIn checkin;
  checkin.when = LocalStamp{*year, *month, *day, *hour, *minute};
  if (!valid_stamp(checkin.when)) {
    return std::nullopt;
  }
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

pb::mcp::CaptureResult save_checkin(NoteStore& store, const CheckIn& checkin) {
  const std::string base = checkin_path(checkin.when);
  if (base.empty()) {
    return pb::mcp::CaptureResult{false, {}, "the clock does not give a valid date"};
  }
  const std::string markdown = checkin_markdown(checkin);
  for (int attempt = 1; attempt <= 4; ++attempt) {
    const std::string path =
        attempt == 1 ? base
                     : base.substr(0, base.size() - 3) + "-" + std::to_string(attempt) + ".md";
    if (!pb::validate_note_path(path).ok()) {
      return pb::mcp::CaptureResult{false, {}, "generated name is not a valid note path"};
    }
    const StoreStatus status = store.create(path, markdown);
    if (status == StoreStatus::Exists) {
      continue;
    }
    if (status != StoreStatus::Ok) {
      return pb::mcp::CaptureResult{false, {}, std::string(describe(status))};
    }
    return pb::mcp::CaptureResult{true, path, {}};
  }
  return pb::mcp::CaptureResult{false, {}, "four check-ins already saved this minute"};
}

}  // namespace pb::memory
