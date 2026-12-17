// SPDX-License-Identifier: MIT
#include "pb/memory/memory_tools.hpp"

#include <ArduinoJson.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <utility>

#include "pb/memory/habits.hpp"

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

// Habit notes (Areas/Habits/) need the habits permission: without it they are
// left out of searches and lists, and reading one is refused.
bool hidden(std::string_view path, const Principal& caller) {
  return is_habit_path(path) && !caller.can(pb::mcp::kScopeHabits);
}

ToolOutput search_tool(MemoryEngine& engine, std::string_view json, const Principal& caller) {
  JsonDocument args;
  if (!parse_args(json, args) || !args["query"].is<const char*>()) {
    return error("query is required");
  }
  const std::string_view query = args["query"].as<std::string_view>();
  if (query.empty() || query.size() > 512) {
    return error("query must be 1 to 512 bytes");
  }
  const std::size_t limit = std::min<std::size_t>(args["limit"] | 8U, kMaxSearchResults);
  std::vector<SearchResult> results =
      engine.search(query, caller.can(pb::mcp::kScopeHabits) ? limit : kMaxSearchResults);
  results.erase(std::remove_if(results.begin(), results.end(),
                               [&caller](const SearchResult& r) { return hidden(r.path, caller); }),
                results.end());
  if (results.size() > limit) {
    results.resize(limit);
  }

  JsonDocument structured;
  JsonArray list = structured["results"].to<JsonArray>();
  std::string text = results.empty() ? "No note matches." : "";
  for (const SearchResult& r : results) {
    JsonObject item = list.add<JsonObject>();
    item["path"] = r.path;
    item["title"] = r.title;
    item["score"] = static_cast<double>(static_cast<long>(r.score * 1000.0)) / 1000.0;
    item["excerpt"] = r.excerpt;
    char score[32];
    std::snprintf(score, sizeof score, "%.2f", r.score);
    text += "- " + r.path + " (" + r.title + ", score " + score + "): " + r.excerpt + "\n";
  }
  ToolOutput out;
  out.text = text;
  serializeJson(structured, out.structured_json);
  return out;
}

ToolOutput read_tool(MemoryEngine& engine, std::string_view json, const Principal& caller) {
  JsonDocument args;
  if (!parse_args(json, args) || !args["path"].is<const char*>()) {
    return error("path is required, for example Projects/pocket-brain.md");
  }
  if (hidden(args["path"].as<std::string_view>(), caller)) {
    return error("this note needs the habits permission, granted on the device at pairing");
  }
  ReadResult result = engine.read(args["path"].as<std::string_view>());
  if (!result.ok) {
    return error(result.error);
  }
  ToolOutput out;
  out.text = std::move(result.text);
  return out;
}

ToolOutput list_tool(MemoryEngine& engine, std::string_view json, const Principal& caller) {
  JsonDocument args;
  if (!parse_args(json, args)) {
    return error("arguments must be an object");
  }
  const std::string_view folder = args["folder"] | "";
  const std::size_t limit = std::min<std::size_t>(args["limit"] | 200U, kMaxListedNotes);
  bool truncated = false;
  std::vector<NoteInfo> notes = engine.list(folder, kMaxListedNotes, truncated);
  notes.erase(std::remove_if(notes.begin(), notes.end(),
                             [&caller](const NoteInfo& n) { return hidden(n.path, caller); }),
              notes.end());
  if (notes.size() > limit) {
    notes.resize(limit);
    truncated = true;
  }
  JsonDocument structured;
  JsonArray list = structured["notes"].to<JsonArray>();
  std::string text;
  for (const NoteInfo& n : notes) {
    JsonObject item = list.add<JsonObject>();
    item["path"] = n.path;
    item["size"] = n.size;
    text += n.path + "\n";
  }
  structured["truncated"] = truncated;
  if (notes.empty()) {
    text = "No notes.";
  } else if (truncated) {
    text += "(more notes not shown; raise limit or pick a folder)\n";
  }
  ToolOutput out;
  out.text = text;
  serializeJson(structured, out.structured_json);
  return out;
}

ToolOutput checkins_tool(MemoryEngine& engine, std::string_view json) {
  JsonDocument args;
  if (!parse_args(json, args)) {
    return error("arguments must be an object");
  }
  const std::size_t limit = std::clamp<std::size_t>(args["limit"] | 14U, 1U, kMaxCheckinsListed);
  bool truncated = false;
  std::vector<NoteInfo> notes = engine.list("Areas", kMaxListedNotes, truncated);
  notes.erase(std::remove_if(notes.begin(), notes.end(),
                             [](const NoteInfo& n) { return !is_habit_path(n.path); }),
              notes.end());
  // Paths sort by date and time: newest first.
  std::sort(notes.begin(), notes.end(),
            [](const NoteInfo& a, const NoteInfo& b) { return a.path > b.path; });
  JsonDocument structured;
  JsonArray list = structured["checkins"].to<JsonArray>();
  std::string text;
  std::size_t shown = 0;
  for (const NoteInfo& n : notes) {
    if (shown == limit) {
      break;
    }
    const ReadResult note = engine.read(n.path);
    const std::optional<CheckIn> checkin = note.ok ? parse_checkin(note.text) : std::nullopt;
    if (!checkin) {
      continue;
    }
    ++shown;
    char when[24];
    std::snprintf(when, sizeof when, "%04d-%02d-%02d %02d:%02d", checkin->when.year,
                  checkin->when.month, checkin->when.day, checkin->when.hour, checkin->when.minute);
    JsonObject item = list.add<JsonObject>();
    item["path"] = n.path;
    item["date"] = std::string_view(when, 10);
    item["time"] = std::string_view(when + 11, 5);
    text += when;
    for (std::size_t i = 0; i < kGaugeCount; ++i) {
      if (const auto& gauge = checkin->gauges[i]; gauge.has_value()) {
        item[kGaugeKeys[i]] = *gauge;
        text += " " + std::string(kGaugeKeys[i]) + " " + std::to_string(*gauge);
      }
    }
    const Readiness r = readiness(*checkin);
    item["recorded"] = r.recorded;
    if (r.score) {
      item["readiness"] = *r.score;
      text += ", readiness " + std::to_string(*r.score);
    }
    text += "\n";
  }
  structured["truncated"] = notes.size() > shown;
  if (shown == 0) {
    text = "No check-ins yet.";
  }
  ToolOutput out;
  out.text = text;
  serializeJson(structured, out.structured_json);
  return out;
}

ToolDefinition make(const char* name, const char* title, const char* description,
                    const char* schema) {
  ToolDefinition tool;
  tool.name = name;
  tool.title = title;
  tool.description = description;
  tool.input_schema_json = schema;
  tool.required_scope = pb::mcp::kScopeRead;
  tool.read_only_hint = true;
  return tool;
}

}  // namespace

void register_memory_tools(pb::mcp::McpServer& server, MemoryEngine& engine) {
  ToolDefinition search = make(
      "pb_memory_search", "Search the notebook",
      "Find notes in the Pocket Brain notebook by words (titles and tags count more). "
      "Returns ranked note paths with a short excerpt. Search runs on the device.",
      R"({"type":"object","properties":{"query":{"type":"string","description":"Words to look for"},"limit":{"type":"integer","minimum":1,"maximum":20}},"required":["query"],"additionalProperties":false})");
  search.run = [&engine](std::string_view args, const Principal& caller) {
    return search_tool(engine, args, caller);
  };
  server.add_tool(std::move(search));

  ToolDefinition read = make(
      "pb_read_note", "Read a note", "Return the Markdown text of one note, by its path.",
      R"({"type":"object","properties":{"path":{"type":"string","description":"Card-relative path such as Projects/pocket-brain.md"}},"required":["path"],"additionalProperties":false})");
  read.run = [&engine](std::string_view args, const Principal& caller) {
    return read_tool(engine, args, caller);
  };
  server.add_tool(std::move(read));

  ToolDefinition list = make(
      "pb_list_notes", "List notes",
      "List note paths, in one PARA folder (Inbox, Projects, Areas, Resources, Archives) or all.",
      R"({"type":"object","properties":{"folder":{"type":"string","enum":["Inbox","Projects","Areas","Resources","Archives"]},"limit":{"type":"integer","minimum":1,"maximum":4000}},"additionalProperties":false})");
  list.run = [&engine](std::string_view args, const Principal& caller) {
    return list_tool(engine, args, caller);
  };
  server.add_tool(std::move(list));

  ToolDefinition checkins = make(
      "pb_habit_checkins", "Daily check-ins",
      "The owner's daily check-ins from the device, newest first: energy, recovery (sleep "
      "quality), mood, comfort (body), calm and motivation from 1 to 10 (10 is the favourable "
      "state; a missing key was skipped), and a "
      "readiness score 0-100 when at least 3 were answered. Subjective self-reports: describe "
      "trends and associations, never causes or diagnoses.",
      R"({"type":"object","properties":{"limit":{"type":"integer","minimum":1,"maximum":200}},"additionalProperties":false})");
  checkins.required_scope = pb::mcp::kScopeHabits;
  checkins.run = [&engine](std::string_view args, const Principal&) {
    return checkins_tool(engine, args);
  };
  server.add_tool(std::move(checkins));
}

}  // namespace pb::memory
