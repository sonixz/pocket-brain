// Pocket Brain portal: Pocket Habit for the owner's page. History by day, the
// notes that make up one day, and the day note as fields a form can correct.
// SPDX-License-Identifier: MIT
//
// Nothing here reads or writes the note formats itself: the history is
// pb::memory::build_history (what agents get through pb_habit_summary), a day
// note is read by parse_day_note and written back by day_note_markdown, the
// reader's own writer. habits/day/render writes nothing: it answers the text,
// and the page saves it through notes/write like any other note.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "pb/memory/engine.hpp"
#include "pb/memory/habits.hpp"
#include "pb/note_path.hpp"
#include "pb/portal/service.hpp"
#include "service_internal.hpp"

namespace pb::portal {
namespace {

using detail::bad_request;
using detail::conflict;
using detail::error;
using detail::json_response;
using detail::parse_object;
using detail::storage_error;
using pb::mcp::HttpResponse;
using pb::memory::DayNote;
using pb::memory::HabitDef;
using pb::memory::LocalStamp;
using pb::memory::StoreStatus;

std::string date_text(const LocalStamp& when) {
  char text[40];
  std::snprintf(text, sizeof text, "%04d-%02d-%02d", when.year, when.month, when.day);
  return text;
}

std::string minute_text(int minute_of_day) {
  char text[32];
  std::snprintf(text, sizeof text, "%02d:%02d", minute_of_day / 60, minute_of_day % 60);
  return text;
}

std::string time_text(const LocalStamp& when) { return minute_text(when.hour * 60 + when.minute); }

double round1(double value) { return std::round(value * 10.0) / 10.0; }

void habits_json(JsonArray out, const std::vector<HabitDef>& habits) {
  for (const HabitDef& habit : habits) {
    JsonObject item = out.add<JsonObject>();
    item["key"] = habit.key;
    item["label"] = habit.label;
    item["unit"] = pb::memory::unit_name(habit.unit);
    item["kind"] = habit.bad ? "bad" : "good";
    if (habit.step > 0) {
      item["step"] = habit.step;
    }
  }
}

void day_fields_json(JsonObject out, const DayNote& note) {
  out["time"] = time_text(note.when);
  JsonObject values = out["values"].to<JsonObject>();
  for (const auto& [key, value] : note.values) {
    values[key] = value;
  }
  const auto answer = [&out](const char* key, const std::optional<int>& value) {
    if (value) {
      out[key] = *value;
    } else {
      out[key] = nullptr;
    }
  };
  answer("sleep_hours", note.sleep_hours);
  if (note.pain_place) {
    out["pain_place"] = pb::memory::kPainPlaces[static_cast<std::size_t>(*note.pain_place)];
  } else {
    out["pain_place"] = nullptr;
  }
  answer("pain", note.pain);
  out["priority"] = note.priority;
  answer("kept", note.kept);
  answer("day", note.day_rating);
  out["evening"] = note.evening_done;
  // Shown, not edited: a form carries them over as they are.
  JsonArray sessions = out["sessions"].to<JsonArray>();
  for (const pb::memory::Session& session : note.sessions) {
    JsonObject item = sessions.add<JsonObject>();
    item["habit"] = session.habit;
    item["start"] = minute_text(session.start);
    item["minutes"] = session.minutes;
    item["satisfaction"] = session.satisfaction;
  }
  out["running"] = note.running.has_value();
}

// An optional whole number in `fields`: absent or null clears the answer.
// False when the value is there and is not a whole number.
bool optional_int(JsonObjectConst fields, const char* key, std::optional<int>& out) {
  out.reset();
  if (fields[key].isNull()) {
    return true;
  }
  if (!fields[key].is<int>()) {
    return false;
  }
  out = fields[key].as<int>();
  return true;
}

HttpResponse invalid_day(std::string_view message) {
  JsonDocument doc;
  doc["error"] = "invalid_note";
  doc["code"] = "bad_habit_note";
  doc["message"] = message;
  return json_response(422, doc);
}

}  // namespace

HttpResponse PortalService::habit_summary(std::string_view body) {
  JsonDocument in;
  if (!parse_object(body, in)) {
    return bad_request("body must be a JSON object");
  }
  int days = 30;
  if (!in["days"].isNull()) {
    if (!in["days"].is<int>()) {
      return bad_request("\"days\" is a number from 1 to 90");
    }
    days = in["days"].as<int>();
  }
  if (days < 1 || days > pb::memory::kMaxHistoryDays) {
    return bad_request("\"days\" is a number from 1 to 90");
  }
  std::optional<LocalStamp> today;
  if (!in["until"].isNull()) {
    if (in["until"].is<std::string_view>()) {
      today = pb::memory::parse_day(in["until"].as<std::string_view>());
    }
    if (!today) {
      return bad_request("\"until\" is a date, YYYY-MM-DD");
    }
  } else if (local_clock_) {
    today = local_clock_();
  }
  if (!today || !pb::memory::valid_stamp(*today)) {
    return error(409, "clock_not_set",
                 "the reader's clock is not set: send \"until\" (YYYY-MM-DD)");
  }
  const pb::memory::HabitHistory history = pb::memory::build_history(store_, *today, days, false);

  JsonDocument doc;
  doc["from"] = date_text(history.days.front().date);
  doc["to"] = date_text(history.days.back().date);
  habits_json(doc["habits"].to<JsonArray>(), history.habits);
  // The gauges of a check-in, in the order the reader asks and shows them.
  JsonArray gauges = doc["gauges"].to<JsonArray>();
  for (const std::size_t index : pb::memory::kGaugeOrder) {
    gauges.add(pb::memory::kGaugeKeys[index]);
  }
  JsonArray rows = doc["days"].to<JsonArray>();
  for (const pb::memory::DaySummary& day : history.days) {
    JsonObject row = rows.add<JsonObject>();
    row["date"] = date_text(day.date);
    row["checkins"] = day.checkins;
    for (std::size_t g = 0; g < pb::memory::kGaugeCount; ++g) {
      if (const auto& value = day.gauges[g]; value.has_value()) {
        row[pb::memory::kGaugeKeys[g]] = round1(*value);
      }
    }
    const auto answer = [&row](const char* key, const std::optional<int>& value) {
      if (value) {
        row[key] = *value;
      }
    };
    answer("readiness", day.readiness);
    answer("sleep_hours", day.sleep_hours);
    if (day.pain_place) {
      row["pain_place"] = pb::memory::kPainPlaces[static_cast<std::size_t>(*day.pain_place)];
    }
    answer("pain", day.pain);
    if (!day.priority.empty()) {
      row["priority"] = day.priority;
    }
    answer("priority_kept", day.kept);
    answer("day_rating", day.day_rating);
    JsonObject sessions = row["sessions"].to<JsonObject>();
    JsonObject values = row["habits"].to<JsonObject>();
    for (std::size_t h = 0; h < history.habits.size(); ++h) {
      if (day.sessions[h] > 0) {
        JsonObject item = sessions[history.habits[h].key].to<JsonObject>();
        item["count"] = day.sessions[h];
        item["satisfying"] = day.satisfying[h];
      }
      if (const auto& value = day.habits[h]; value.has_value()) {
        values[history.habits[h].key] = *value;
      }
    }
  }
  doc["notes_read"] = history.notes_read;
  return json_response(200, doc);
}

HttpResponse PortalService::habit_day(std::string_view body) {
  JsonDocument in;
  if (!parse_object(body, in) || !in["date"].is<std::string_view>()) {
    return bad_request("body must be a JSON object with a \"date\" (YYYY-MM-DD)");
  }
  const std::optional<LocalStamp> date = pb::memory::parse_day(in["date"].as<std::string_view>());
  if (!date) {
    return bad_request("\"date\" is a date, YYYY-MM-DD");
  }
  const std::string day_path = pb::memory::day_note_path(*date);
  JsonDocument doc;
  doc["date"] = date_text(*date);
  doc["path"] = day_path;
  habits_json(doc["habits"].to<JsonArray>(), pb::memory::load_habits(store_));

  // Every note of that day: Areas/Habits/<yyyy-mm>/<yyyy-mm-dd>-<rest>.
  const std::string prefix =
      day_path.substr(0, day_path.size() - std::string_view("day.md").size());
  std::vector<pb::memory::NoteInfo> notes;
  store_.list("Areas", pb::kMaxDepth, pb::memory::kMaxListedNotes, notes);
  notes.erase(std::remove_if(notes.begin(), notes.end(),
                             [&prefix](const pb::memory::NoteInfo& note) {
                               return note.path.compare(0, prefix.size(), prefix) != 0 ||
                                      !pb::validate_note_path(note.path).ok();
                             }),
              notes.end());
  std::sort(
      notes.begin(), notes.end(),
      [](const pb::memory::NoteInfo& a, const pb::memory::NoteInfo& b) { return a.path < b.path; });

  doc["day_note"] = nullptr;
  JsonArray entries = doc["entries"].to<JsonArray>();
  std::string text;
  for (const pb::memory::NoteInfo& note : notes) {
    JsonObject entry = entries.add<JsonObject>();
    entry["path"] = note.path;
    entry["size"] = note.size;
    if (store_.read(note.path, kMaxPortalHabitNoteBytes, text) != StoreStatus::Ok) {
      entry["ok"] = false;
      entry["kind"] = "unknown";
      entry["message"] = "the note is too large for a habit note, or cannot be read";
      continue;
    }
    const NoteCheck check = check_note(note.path, text);
    entry["ok"] = check.ok;
    entry["kind"] = kind_name(check.kind);
    entry["revision"] = note_revision(text);
    if (!check.ok) {
      // On the card, and not counted: the trends skip what their parsers refuse.
      entry["message"] = check.detail;
      if (note.path == day_path) {
        JsonObject day_note = doc["day_note"].to<JsonObject>();
        day_note["revision"] = note_revision(text);
        day_note["readable"] = false;
      }
      continue;
    }
    if (check.kind == NoteKind::HabitDay) {
      if (const std::optional<DayNote> parsed = pb::memory::parse_day_note(text); parsed) {
        entry["time"] = time_text(parsed->when);
        JsonObject day_note = doc["day_note"].to<JsonObject>();
        day_note["revision"] = note_revision(text);
        day_note["readable"] = true;
        day_fields_json(day_note["fields"].to<JsonObject>(), *parsed);
      }
    } else if (check.kind == NoteKind::HabitCheckIn) {
      if (const auto checkin = pb::memory::parse_checkin(text); checkin) {
        entry["time"] = time_text(checkin->when);
        JsonObject values = entry["values"].to<JsonObject>();
        for (std::size_t g = 0; g < pb::memory::kGaugeCount; ++g) {
          if (checkin->gauges[g]) {
            values[pb::memory::kGaugeKeys[g]] = *checkin->gauges[g];
          }
        }
      }
    } else if (check.kind == NoteKind::HabitLog) {
      if (const auto log = pb::memory::parse_habit_log(text); log) {
        entry["time"] = time_text(log->when);
        entry["source"] = log->source;
        entry["journal"] = !log->journal.empty();
        JsonObject values = entry["values"].to<JsonObject>();
        for (const auto& [key, value] : log->values) {
          values[key] = value;
        }
      }
    }
  }
  return json_response(200, doc);
}

HttpResponse PortalService::render_habit_day(std::string_view body) {
  JsonDocument in;
  if (!parse_object(body, in) || !in["date"].is<std::string_view>() ||
      !in["fields"].is<JsonObjectConst>()) {
    return bad_request("body must be a JSON object with a \"date\" and a \"fields\" object");
  }
  const std::optional<LocalStamp> date = pb::memory::parse_day(in["date"].as<std::string_view>());
  if (!date) {
    return bad_request("\"date\" is a date, YYYY-MM-DD");
  }
  std::string_view base;
  if (!in["base_revision"].isNull()) {
    base = in["base_revision"].is<std::string_view>() ? in["base_revision"].as<std::string_view>()
                                                      : std::string_view("?");
    if (!is_revision(base)) {
      return bad_request(
          "\"base_revision\" is the day note's revision, or null when there is none");
    }
  }
  const JsonObjectConst fields = in["fields"].as<JsonObjectConst>();
  if (!fields["values"].isNull() && !fields["values"].is<JsonObjectConst>()) {
    return bad_request("\"fields.values\" is an object of habit values");
  }

  // The form corrects the day note it was shown: the same rule as a write.
  const std::string path = pb::memory::day_note_path(*date);
  std::string current;
  const StoreStatus found = store_.read(path, kMaxPortalHabitNoteBytes, current);
  if (found != StoreStatus::Ok && found != StoreStatus::NotFound) {
    return found == StoreStatus::TooLarge
               ? error(413, "too_large", "the day note on the card is too large; it is left alone")
               : storage_error();
  }
  const bool exists = found == StoreStatus::Ok;
  const std::string current_revision = exists ? note_revision(current) : std::string();
  if (exists ? base != current_revision : !base.empty()) {
    return conflict("revision_mismatch",
                    exists ? "the day note changed since it was read; read it again"
                           : "the day note is no longer on the card",
                    exists, current_revision);
  }

  DayNote note;
  if (exists) {
    const std::optional<DayNote> parsed = pb::memory::parse_day_note(current);
    if (!parsed) {
      return invalid_day("the day note on the card cannot be read as one; edit it as text");
    }
    note = *parsed;  // sessions and a running session are carried over
  }
  note.when.year = date->year;
  note.when.month = date->month;
  note.when.day = date->day;
  if (local_clock_) {
    // "time" is when the note was last written.
    if (const std::optional<LocalStamp> now = local_clock_();
        now && pb::memory::valid_stamp(*now)) {
      note.when.hour = now->hour;
      note.when.minute = now->minute;
    }
  }

  const std::vector<HabitDef> habits = pb::memory::load_habits(store_);
  // Values: those the note already had keep their place, new ones follow.
  std::vector<std::pair<std::string, int>> values;
  const JsonObjectConst sent = fields["values"].as<JsonObjectConst>();
  for (JsonPairConst pair : sent) {
    if (!pair.value().is<int>()) {
      return bad_request("a habit value is a whole number");
    }
  }
  for (const auto& [key, old_value] : note.values) {
    (void)old_value;
    if (!sent[key].isNull()) {
      values.emplace_back(key, sent[key].as<int>());
    }
  }
  for (JsonPairConst pair : sent) {
    const std::string key(pair.key().c_str());
    if (std::none_of(values.begin(), values.end(),
                     [&key](const auto& value) { return value.first == key; })) {
      values.emplace_back(key, pair.value().as<int>());
    }
  }
  for (const auto& [key, value] : values) {
    for (const HabitDef& habit : habits) {
      if (habit.key == key && (value < 0 || value > pb::memory::max_value(habit.unit))) {
        return invalid_day("\"" + key + "\" is out of range for " +
                           std::string(pb::memory::unit_name(habit.unit)));
      }
    }
  }
  note.values = std::move(values);

  if (!optional_int(fields, "sleep_hours", note.sleep_hours) ||
      !optional_int(fields, "pain", note.pain) || !optional_int(fields, "kept", note.kept) ||
      !optional_int(fields, "day", note.day_rating)) {
    return bad_request("an answer is a whole number, or null when it was not given");
  }
  note.pain_place.reset();
  if (!fields["pain_place"].isNull()) {
    const std::string_view place = fields["pain_place"].is<std::string_view>()
                                       ? fields["pain_place"].as<std::string_view>()
                                       : std::string_view();
    for (std::size_t i = 0; i < pb::memory::kPainPlaces.size(); ++i) {
      if (pb::memory::kPainPlaces[i] == place) {
        note.pain_place = static_cast<int>(i);
      }
    }
    if (!note.pain_place) {
      return invalid_day("\"pain_place\" is none, head, back, neck, joints or other");
    }
  }
  note.priority.clear();
  if (!fields["priority"].isNull()) {
    if (!fields["priority"].is<std::string_view>()) {
      return bad_request("\"priority\" is a habit's key, \"none\", or empty");
    }
    note.priority = std::string(fields["priority"].as<std::string_view>());
  }
  note.evening_done = fields["evening"].is<bool>() && fields["evening"].as<bool>();

  if (const std::string problem = pb::memory::check_day_note(note); !problem.empty()) {
    return invalid_day(problem);
  }
  const std::string content = pb::memory::day_note_markdown(note, habits);
  // The writer and the check are both Pocket Habit's; they must agree.
  const NoteCheck check = check_note(path, content);
  if (!check.ok) {
    return error(500, "internal_error",
                 "the day note the reader wrote does not pass its own check");
  }
  JsonDocument doc;
  doc["path"] = path;
  doc["kind"] = kind_name(check.kind);
  doc["content"] = content;
  doc["size"] = content.size();
  doc["revision"] = note_revision(content);
  doc["exists"] = exists;
  doc["same"] = exists && content == current;
  return json_response(200, doc);
}

}  // namespace pb::portal
