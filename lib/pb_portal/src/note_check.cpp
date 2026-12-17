// SPDX-License-Identifier: MIT
#include "pb/portal/note_check.hpp"

#include <ArduinoJson.h>

#include <algorithm>
#include <optional>
#include <utility>

#include "pb/front_matter.hpp"
#include "pb/mcp/crypto.hpp"
#include "pb/memory/habits.hpp"
#include "pb/memory/index.hpp"
#include "pb/note_path.hpp"

namespace pb::portal {
namespace {

using pb::memory::LocalStamp;

constexpr std::string_view kConfigFolder = "Areas/Habits/config/";
constexpr std::string_view kDaySuffix = "-day.md";

bool ends_with(std::string_view text, std::string_view tail) noexcept {
  return text.size() >= tail.size() && text.substr(text.size() - tail.size()) == tail;
}

bool same_day(const LocalStamp& a, const LocalStamp& b) noexcept {
  return a.year == b.year && a.month == b.month && a.day == b.day;
}

NoteCheck refuse(NoteCheck check, std::string_view code, std::string detail) {
  check.ok = false;
  check.code = std::string(code);
  check.detail = std::move(detail);
  return check;
}

std::string_view front_matter_reason(pb::FrontMatterError error) noexcept {
  switch (error) {
    case pb::FrontMatterError::None:
      return "ok";
    case pb::FrontMatterError::Unterminated:
      return "the front matter opens with --- and never closes";
    case pb::FrontMatterError::TooLarge:
      return "the front matter is larger than 4 KB";
    case pb::FrontMatterError::TooManyKeys:
      return "the front matter has more than 32 keys";
    case pb::FrontMatterError::BadLine:
      return "a front matter line is not \"key: value\"";
    case pb::FrontMatterError::BadKey:
      return "a front matter key has a character that is not allowed";
    case pb::FrontMatterError::BadList:
      return "a front matter list is not closed, or has more than 32 items";
  }
  return "the front matter cannot be read";
}

// Areas/Habits/<yyyy-mm>/<yyyy-mm-dd>-<rest>.md: the day the file name gives, when
// the month folder agrees with it.
std::optional<LocalStamp> named_day(std::string_view path) {
  const std::string_view rest = path.substr(pb::memory::kHabitsFolder.size());
  // "2026-12/2026-12-17-x.md" is the shortest name: 7 + 1 + 10 + 1 + 1 + 3.
  if (rest.size() < 23 || rest[7] != '/' || rest.find('/', 8) != std::string_view::npos ||
      rest[18] != '-' || rest.substr(0, 7) != rest.substr(8, 7)) {
    return std::nullopt;
  }
  return pb::memory::parse_day(rest.substr(8, 10));
}

// Areas/Habits/config/habits-<yyyy-mm-dd>-<hhmm>.md, or with -2 to -4 before the
// extension: the day the name gives. The reader takes the configuration whose
// name sorts last as the one in force, so no other name is accepted here.
std::optional<LocalStamp> named_config_day(std::string_view path) {
  const std::string_view name = path.substr(kConfigFolder.size());
  constexpr std::string_view kPrefix = "habits-";
  // "habits-2026-12-10-0800.md" has 25 characters; "-2" adds two.
  if ((name.size() != 25 && name.size() != 27) || name.substr(0, kPrefix.size()) != kPrefix ||
      name[17] != '-') {
    return std::nullopt;
  }
  const std::string_view time = name.substr(18, 4);
  if (!std::all_of(time.begin(), time.end(), [](char c) { return c >= '0' && c <= '9'; }) ||
      time.substr(0, 2) > "23" || time.substr(2, 2) > "59") {
    return std::nullopt;
  }
  if (name.size() == 27 && (name[22] != '-' || name[23] < '2' || name[23] > '4')) {
    return std::nullopt;
  }
  return pb::memory::parse_day(name.substr(kPrefix.size(), 10));
}

NoteCheck check_habit_note(NoteCheck check, std::string_view path, std::string_view content) {
  if (!ends_with(path, ".md")) {
    return refuse(std::move(check), "bad_habit_path", "a Pocket Habit note is a .md file");
  }
  if (content.size() > kMaxPortalHabitNoteBytes) {
    return refuse(std::move(check), "too_large", "a Pocket Habit note is at most 16 KB");
  }
  if (path.substr(0, kConfigFolder.size()) == kConfigFolder) {
    const std::optional<LocalStamp> config_day = named_config_day(path);
    if (!config_day) {
      return refuse(std::move(check), "bad_habit_path",
                    "a habit configuration is named "
                    "Areas/Habits/config/habits-<yyyy-mm-dd>-<hhmm>.md");
    }
    const auto habits = pb::memory::parse_habit_config(content);
    if (!habits) {
      return refuse(std::move(check), "bad_habit_note",
                    "this is not a habit configuration (type: habit-config)");
    }
    if (std::string reason = pb::memory::check_habits(*habits); !reason.empty()) {
      return refuse(std::move(check), "bad_habit_note", std::move(reason));
    }
    const pb::FrontMatter fm = pb::parse_front_matter(content);
    const pb::FrontMatterField* date = fm.find("date");
    const std::optional<LocalStamp> written =
        date != nullptr ? pb::memory::parse_day(date->value) : std::nullopt;
    if (!written || !same_day(*written, *config_day)) {
      return refuse(std::move(check), "bad_habit_note",
                    "the date in the note is not the date in its file name");
    }
    check.kind = NoteKind::HabitConfig;
    check.ok = true;
    return check;
  }
  const std::optional<LocalStamp> day = named_day(path);
  if (!day) {
    return refuse(std::move(check), "bad_habit_path",
                  "a Pocket Habit note is named Areas/Habits/<yyyy-mm>/<yyyy-mm-dd>-<name>.md");
  }
  const auto wrong_day = [&](NoteCheck c) {
    return refuse(std::move(c), "bad_habit_note",
                  "the date in the note is not the date in its file name");
  };
  if (ends_with(path, kDaySuffix)) {
    const auto note = pb::memory::parse_day_note(content);
    if (!note) {
      return refuse(std::move(check), "bad_habit_note", "this is not a day note (type: habit-day)");
    }
    if (std::string reason = pb::memory::check_day_note(*note); !reason.empty()) {
      return refuse(std::move(check), "bad_habit_note", std::move(reason));
    }
    if (!same_day(note->when, *day)) {
      return wrong_day(std::move(check));
    }
    check.kind = NoteKind::HabitDay;
  } else if (const auto checkin = pb::memory::parse_checkin(content); checkin.has_value()) {
    if (!same_day(checkin->when, *day)) {
      return wrong_day(std::move(check));
    }
    check.kind = NoteKind::HabitCheckIn;
  } else if (const auto log = pb::memory::parse_habit_log(content); log.has_value()) {
    if (!same_day(log->when, *day)) {
      return wrong_day(std::move(check));
    }
    check.kind = NoteKind::HabitLog;
  } else {
    return refuse(std::move(check), "bad_habit_note",
                  "this is not a check-in, a day note or a habit log");
  }
  check.ok = true;
  return check;
}

}  // namespace

std::string note_revision(std::string_view content) {
  return pb::mcp::to_hex(pb::mcp::Sha256::hash(content));
}

bool is_revision(std::string_view text) noexcept {
  return text.size() == 64 && std::all_of(text.begin(), text.end(), [](char c) {
           return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
         });
}

bool valid_utf8(std::string_view text) noexcept {
  std::size_t i = 0;
  const auto byte = [&](std::size_t at) { return static_cast<unsigned char>(text[at]); };
  const auto tail = [&](std::size_t at) { return at < text.size() && (byte(at) & 0xC0U) == 0x80U; };
  while (i < text.size()) {
    const unsigned char c = byte(i);
    if (c < 0x80U) {
      i += 1;
    } else if (c >= 0xC2U && c <= 0xDFU) {
      if (!tail(i + 1)) {
        return false;
      }
      i += 2;
    } else if (c >= 0xE0U && c <= 0xEFU) {
      if (!tail(i + 1) || !tail(i + 2)) {
        return false;
      }
      const unsigned char second = byte(i + 1);
      if ((c == 0xE0U && second < 0xA0U) || (c == 0xEDU && second > 0x9FU)) {
        return false;  // overlong, or a surrogate
      }
      i += 3;
    } else if (c >= 0xF0U && c <= 0xF4U) {
      if (!tail(i + 1) || !tail(i + 2) || !tail(i + 3)) {
        return false;
      }
      const unsigned char second = byte(i + 1);
      if ((c == 0xF0U && second < 0x90U) || (c == 0xF4U && second > 0x8FU)) {
        return false;  // overlong, or above U+10FFFF
      }
      i += 4;
    } else {
      return false;
    }
  }
  return true;
}

std::string_view kind_name(NoteKind kind) noexcept {
  switch (kind) {
    case NoteKind::Markdown:
      return "markdown";
    case NoteKind::Json:
      return "json";
    case NoteKind::HabitCheckIn:
      return "habit-checkin";
    case NoteKind::HabitDay:
      return "habit-day";
    case NoteKind::HabitLog:
      return "habit-log";
    case NoteKind::HabitConfig:
      return "habit-config";
  }
  return "markdown";
}

NoteCheck check_note(std::string_view path, std::string_view content) {
  NoteCheck check;
  const pb::PathCheck where = pb::validate_note_path(path);
  if (!where.ok()) {
    return refuse(std::move(check), "bad_path", std::string(pb::describe(where.error)));
  }
  if (content.size() > kMaxPortalNoteBytes) {
    return refuse(std::move(check), "too_large", "the portal writes notes of at most 64 KB");
  }
  if (!valid_utf8(content)) {
    return refuse(std::move(check), "bad_utf8", "the text is not valid UTF-8");
  }
  const bool control = std::any_of(content.begin(), content.end(), [](char c) {
    const auto u = static_cast<unsigned char>(c);
    return (u < 0x20U && c != '\t' && c != '\n' && c != '\r') || u == 0x7FU;
  });
  if (control) {
    return refuse(std::move(check), "control_character",
                  "the text holds a control character (only tab and line ends are allowed)");
  }
  if (pb::memory::is_habit_path(path)) {
    return check_habit_note(std::move(check), path, content);
  }
  if (ends_with(path, ".json")) {
    JsonDocument doc;
    if (deserializeJson(doc, content) != DeserializationError::Ok ||
        !(doc.is<JsonObjectConst>() || doc.is<JsonArrayConst>())) {
      return refuse(std::move(check), "bad_json",
                    "the file is not a JSON object or array (at most 10 levels deep)");
    }
    check.kind = NoteKind::Json;
    check.ok = true;
    return check;
  }
  const pb::FrontMatter fm = pb::parse_front_matter(content);
  if (!fm.ok()) {
    return refuse(std::move(check), "bad_front_matter", std::string(front_matter_reason(fm.error)));
  }
  if (!fm.present) {
    check.warnings.emplace_back("no front matter: the file name is used as the title");
  }
  if (content.size() > pb::memory::kMaxIndexedBytesPerNote) {
    check.warnings.emplace_back("only the first 32 KB of a note are searched");
  }
  check.kind = NoteKind::Markdown;
  check.ok = true;
  return check;
}

}  // namespace pb::portal
