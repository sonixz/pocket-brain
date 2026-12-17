// SPDX-License-Identifier: MIT
#include "pb/memory/habit_tools.hpp"

#include <ArduinoJson.h>

#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace pb::memory {
namespace {

using pb::mcp::Principal;
using pb::mcp::ToolDefinition;
using pb::mcp::ToolOutput;

ToolOutput error(std::string text) {
  ToolOutput out;
  out.is_error = true;
  out.text = std::move(text);
  return out;
}

bool parse_args(std::string_view json, JsonDocument& args) {
  return deserializeJson(args, json.data(), json.size()) == DeserializationError::Ok &&
         args.is<JsonObjectConst>();
}

double round1(double value) { return std::round(value * 10.0) / 10.0; }

std::string date_text(const LocalStamp& w) {
  char text[16];
  std::snprintf(text, sizeof text, "%04d-%02d-%02d", w.year, w.month, w.day);
  return text;
}

// "date" (YYYY-MM-DD) and "time" (HH:MM) from the arguments, else the clock.
std::optional<LocalStamp> when_from(JsonDocument& args, const LocalClock& clock,
                                    std::string& problem) {
  std::optional<LocalStamp> when = clock();
  const char* date = args["date"] | static_cast<const char*>(nullptr);
  const char* time = args["time"] | static_cast<const char*>(nullptr);
  if (date != nullptr) {
    when = parse_day(date);
    if (!when) {
      problem = "date must be a valid YYYY-MM-DD";
      return std::nullopt;
    }
    when->hour = 12;  // noon unless a time is given
  }
  if (time != nullptr) {
    const auto hm = parse_hour_minute(time);
    if (!when || !hm) {
      problem = "time must be HH:MM, with a date when the device clock is not set";
      return std::nullopt;
    }
    when->hour = hm->first;
    when->minute = hm->second;
  }
  if (!when || !valid_stamp(*when)) {
    problem = when ? "not a valid date or time"
                   : "the device clock is not set: pass date (YYYY-MM-DD) and time (HH:MM)";
    return std::nullopt;
  }
  return when;
}

void habits_json(JsonArray out, const std::vector<HabitDef>& habits) {
  for (const HabitDef& h : habits) {
    JsonObject item = out.add<JsonObject>();
    item["key"] = h.key;
    item["label"] = h.label;
    item["unit"] = unit_name(h.unit);
    item["kind"] = h.bad ? "bad" : "good";
    if (h.step > 0) {
      item["step"] = h.step;
    }
  }
}

ToolOutput summary_tool(MemoryEngine& engine, const LocalClock& clock, std::string_view json) {
  JsonDocument args;
  if (!parse_args(json, args)) {
    return error("arguments must be an object");
  }
  const int days = args["days"] | 7;
  if (days < 1 || days > kMaxHistoryDays) {
    return error("days must be 1 to 90");
  }
  std::optional<LocalStamp> today;
  if (const char* until = args["until"] | static_cast<const char*>(nullptr); until != nullptr) {
    today = parse_day(until);
  } else {
    today = clock();
  }
  if (!today || !valid_stamp(*today)) {
    return error("the device clock is not set: pass until (YYYY-MM-DD)");
  }
  const bool journals = args["journal"] | true;
  const HabitHistory history = build_history(engine.store(), *today, days, journals);

  JsonDocument structured;
  structured["from"] = date_text(history.days.front().date);
  structured["to"] = date_text(history.days.back().date);
  habits_json(structured["habits"].to<JsonArray>(), history.habits);
  JsonArray rows = structured["days"].to<JsonArray>();
  std::array<double, kGaugeCount> gauge_sum{};
  std::array<int, kGaugeCount> gauge_days{};
  std::vector<int> habit_total(history.habits.size(), 0);
  std::vector<int> habit_days(history.habits.size(), 0);
  int checkin_days = 0;
  std::string text;
  for (const DaySummary& day : history.days) {
    bool any = day.checkins > 0 || !day.journals.empty() || !day.priority.empty();
    std::string line = date_text(day.date) + ":";
    JsonObject row = rows.add<JsonObject>();
    row["date"] = date_text(day.date);
    row["checkins"] = day.checkins;
    checkin_days += day.checkins > 0 ? 1 : 0;
    for (std::size_t g = 0; g < kGaugeCount; ++g) {
      if (const auto& value = day.gauges[g]; value.has_value()) {
        row[kGaugeKeys[g]] = round1(*value);
        gauge_sum[g] += *value;
        ++gauge_days[g];
        char part[32];
        std::snprintf(part, sizeof part, " %s %.1f", std::string(kGaugeKeys[g]).c_str(),
                      round1(*value));
        line += part;
      }
    }
    if (day.readiness) {
      row["readiness"] = *day.readiness;
      line += " readiness " + std::to_string(*day.readiness);
    }
    // What the owner answered on the device that day (the day note).
    const auto answer = [&](const char* key, const std::optional<int>& value) {
      if (value) {
        row[key] = *value;
        line += std::string(" ") + key + " " + std::to_string(*value);
        any = true;
      }
    };
    answer("sleep_hours", day.sleep_hours);
    if (day.pain_place) {
      row["pain_place"] = kPainPlaces[static_cast<std::size_t>(*day.pain_place)];
      line += " pain_place " + std::string(kPainPlaces[static_cast<std::size_t>(*day.pain_place)]);
      any = true;
    }
    answer("pain", day.pain);
    if (!day.priority.empty()) {
      row["priority"] = day.priority;
      line += " priority " + day.priority;
    }
    answer("priority_kept", day.kept);
    answer("day_rating", day.day_rating);
    JsonObject session_counts = row["sessions"].to<JsonObject>();
    for (std::size_t h = 0; h < history.habits.size(); ++h) {
      if (day.sessions[h] > 0) {
        JsonObject item = session_counts[history.habits[h].key].to<JsonObject>();
        item["count"] = day.sessions[h];
        item["satisfying"] = day.satisfying[h];
      }
    }
    JsonObject habit_values = row["habits"].to<JsonObject>();
    for (std::size_t h = 0; h < history.habits.size(); ++h) {
      if (const auto& value = day.habits[h]; value.has_value()) {
        habit_values[history.habits[h].key] = *value;
        habit_total[h] += *value;
        habit_days[h] += *value > 0 ? 1 : 0;
        line += " " + history.habits[h].key + " " + std::to_string(*value);
        any = true;
      }
    }
    if (!day.journals.empty()) {
      JsonArray notes = row["journal"].to<JsonArray>();
      for (const std::string& entry : day.journals) {
        notes.add(entry);
        line += "\n  journal " + entry;
      }
    }
    if (any) {
      text += line + "\n";
    }
  }
  JsonObject averages = structured["averages"].to<JsonObject>();
  for (std::size_t g = 0; g < kGaugeCount; ++g) {
    if (gauge_days[g] > 0) {
      averages[kGaugeKeys[g]] = round1(gauge_sum[g] / gauge_days[g]);
    }
  }
  JsonObject totals = structured["totals"].to<JsonObject>();
  for (std::size_t h = 0; h < history.habits.size(); ++h) {
    JsonObject total = totals[history.habits[h].key].to<JsonObject>();
    total["sum"] = habit_total[h];
    total["days"] = habit_days[h];
  }
  structured["days_with_checkin"] = checkin_days;
  text = std::string("From ") + structured["from"].as<const char*>() + " to " +
         structured["to"].as<const char*>() + ", check-ins on " + std::to_string(checkin_days) +
         " of " + std::to_string(days) + " days.\n" + text;
  ToolOutput out;
  out.text = text;
  serializeJson(structured, out.structured_json);
  return out;
}

ToolOutput log_tool(MemoryEngine& engine, const LocalClock& clock, std::string_view json,
                    const Principal& caller) {
  if (!caller.can(pb::mcp::kScopeWrite)) {
    return error("logging needs the write permission as well as habits");
  }
  JsonDocument args;
  if (!parse_args(json, args)) {
    return error("arguments must be an object");
  }
  std::string problem;
  const std::optional<LocalStamp> when = when_from(args, clock, problem);
  if (!when) {
    return error(problem);
  }
  HabitLog log;
  log.when = *when;
  log.source = caller.client_name;
  if (args["values"].is<JsonObjectConst>()) {
    for (JsonPairConst pair : args["values"].as<JsonObjectConst>()) {
      int value = -1;
      if (pair.value().is<bool>()) {
        value = pair.value().as<bool>() ? 1 : 0;
      } else if (pair.value().is<int>()) {
        value = pair.value().as<int>();
      } else {
        return error("habit values are whole numbers (or true/false for yes/no habits)");
      }
      log.values.emplace_back(std::string(pair.key().c_str()), value);
    }
  } else if (!args["values"].isNull()) {
    return error("values must be an object such as {\"exercise\": 30}");
  }
  log.journal = args["journal"] | "";
  const HabitHistory current = build_history(engine.store(), *when, 1, false);
  const pb::mcp::CaptureResult result = save_habit_log(
      [&engine](std::string_view path, std::string_view content) {
        return engine.create_note(path, content);
      },
      log, current.habits);
  if (!result.ok) {
    return error(result.error);
  }
  ToolOutput out;
  out.text = "Saved " + result.path;
  JsonDocument structured;
  structured["path"] = result.path;
  serializeJson(structured, out.structured_json);
  return out;
}

ToolOutput setup_tool(MemoryEngine& engine, const LocalClock& clock, std::string_view json,
                      const Principal& caller) {
  if (!caller.can(pb::mcp::kScopeWrite)) {
    return error("changing the habits needs the write permission as well as habits");
  }
  JsonDocument args;
  if (!parse_args(json, args) || !args["habits"].is<JsonArrayConst>()) {
    return error("habits is required: a list of {key, label, unit}");
  }
  std::vector<HabitDef> habits;
  for (JsonObjectConst item : args["habits"].as<JsonArrayConst>()) {
    const std::optional<HabitUnit> unit = unit_from_name(item["unit"] | "");
    if (!unit) {
      return error("unit must be minutes, count or yes/no");
    }
    HabitDef habit{item["key"] | "", item["label"] | "", *unit, false, 0};
    const char* kind = item["kind"] | static_cast<const char*>(nullptr);
    if (kind != nullptr && std::string_view(kind) != "good" && std::string_view(kind) != "bad") {
      return error("kind must be good or bad");
    }
    habit.bad = kind != nullptr ? std::string_view(kind) == "bad" : default_bad(habit.key);
    habit.step = item["step"] | default_step(habit.key, *unit);
    habits.push_back(std::move(habit));
  }
  std::string problem;
  JsonDocument none;
  const std::optional<LocalStamp> when = when_from(none, clock, problem);
  if (!when) {
    return error(problem);
  }
  const pb::mcp::CaptureResult result = save_habit_config(
      [&engine](std::string_view path, std::string_view content) {
        return engine.create_note(path, content);
      },
      habits, *when);
  if (!result.ok) {
    return error(result.error);
  }
  ToolOutput out;
  out.text = "Habits saved in " + result.path + "; the device uses them from now on.";
  JsonDocument structured;
  structured["path"] = result.path;
  habits_json(structured["habits"].to<JsonArray>(), habits);
  serializeJson(structured, out.structured_json);
  return out;
}

}  // namespace

void register_habit_tools(pb::mcp::McpServer& server, MemoryEngine& engine,
                          const LocalClock& clock) {
  ToolDefinition summary;
  summary.name = "pb_habit_summary";
  summary.title = "Habit and well-being summary";
  summary.description =
      "Day by day for the last N days (default 7, at most 90): the mean of the day's check-in "
      "gauges (energy, recovery = sleep quality, mood, comfort = body, calm, motivation, 1-10, 10 "
      "favourable), readiness 0-100, the habits tracked (good ones and bad ones to watch, with "
      "units), timed sessions, journal entries, and what the owner answered on the device: "
      "sleep_hours (5 = under 6, 9 = 9 or more), pain_place and pain (0-10), the priority of the "
      "day and priority_kept (0 no, 1 partly, 2 yes), day_rating (1-10); plus averages and totals. "
      "A habit at 0 is a logged zero; a habit left out was not logged. Days with no data are left "
      "out of the averages, never counted as zero. Subjective self-reports: describe trends and "
      "associations, never causes or diagnoses.";
  summary.input_schema_json =
      R"json({"type":"object","properties":{"days":{"type":"integer","minimum":1,"maximum":90},"until":{"type":"string","description":"Last day, YYYY-MM-DD; default today on the device"},"journal":{"type":"boolean","description":"Include journal texts (default true)"}},"additionalProperties":false})json";
  summary.required_scope = pb::mcp::kScopeHabits;
  summary.read_only_hint = true;
  summary.run = [&engine, clock](std::string_view args, const Principal&) {
    return summary_tool(engine, clock, args);
  };
  server.add_tool(std::move(summary));

  ToolDefinition log;
  log.name = "pb_habit_log";
  log.title = "Log habits or a journal entry";
  log.description =
      "Save what the owner tells you: habit values (keys from pb_habit_summary's habits, for "
      "example {\"exercise\": 30} for 30 minutes) and/or a journal text (thoughts, context, up "
      "to 4000 bytes). Saved as a new dated note on the device; never edits earlier entries. "
      "date and time default to now on the device; give them for a past moment. Only log what "
      "the owner said.";
  log.input_schema_json =
      R"json({"type":"object","properties":{"values":{"type":"object","additionalProperties":{"type":["integer","boolean"]}},"journal":{"type":"string","maxLength":4000},"date":{"type":"string","description":"YYYY-MM-DD"},"time":{"type":"string","description":"HH:MM"}},"additionalProperties":false})json";
  log.required_scope = pb::mcp::kScopeHabits;
  log.read_only_hint = false;
  log.run = [&engine, clock](std::string_view args, const Principal& caller) {
    return log_tool(engine, clock, args, caller);
  };
  server.add_tool(std::move(log));

  ToolDefinition setup;
  setup.name = "pb_habit_setup";
  setup.title = "Choose the habits to track";
  setup.description =
      "Replace the list of habits the device tracks (1 to 12). Each has a key (a-z, 0-9, _), a "
      "label shown on the device (up to 32 bytes, no commas) and a unit: minutes, count or "
      "yes/no. Optional: kind (good, or bad for a habit to watch) and step (minutes one tap "
      "adds, 0 to 120). Read the current list first with pb_habit_summary and send it back "
      "whole: the list replaces the earlier one. Earlier entries are kept. Only change it when "
      "the owner asks.";
  setup.input_schema_json =
      R"json({"type":"object","properties":{"habits":{"type":"array","minItems":1,"maxItems":12,"items":{"type":"object","properties":{"key":{"type":"string"},"label":{"type":"string"},"unit":{"type":"string","enum":["minutes","count","yes/no"]},"kind":{"type":"string","enum":["good","bad"]},"step":{"type":"integer","minimum":0,"maximum":120}},"required":["key","label","unit"],"additionalProperties":false}}},"required":["habits"],"additionalProperties":false})json";
  setup.required_scope = pb::mcp::kScopeHabits;
  setup.read_only_hint = false;
  setup.run = [&engine, clock](std::string_view args, const Principal& caller) {
    return setup_tool(engine, clock, args, caller);
  };
  server.add_tool(std::move(setup));
}

}  // namespace pb::memory
