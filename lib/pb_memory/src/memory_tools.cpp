// SPDX-License-Identifier: MIT
#include "pb/memory/memory_tools.hpp"

#include <ArduinoJson.h>

#include <cstdio>
#include <string>
#include <utility>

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

ToolOutput search_tool(MemoryEngine& engine, std::string_view json) {
  JsonDocument args;
  if (!parse_args(json, args) || !args["query"].is<const char*>()) {
    return error("query is required");
  }
  const std::string_view query = args["query"].as<std::string_view>();
  if (query.empty() || query.size() > 512) {
    return error("query must be 1 to 512 bytes");
  }
  const std::size_t limit = std::min<std::size_t>(args["limit"] | 8U, kMaxSearchResults);
  const std::vector<SearchResult> results = engine.search(query, limit);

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

ToolOutput read_tool(MemoryEngine& engine, std::string_view json) {
  JsonDocument args;
  if (!parse_args(json, args) || !args["path"].is<const char*>()) {
    return error("path is required, for example Projects/pocket-brain.md");
  }
  ReadResult result = engine.read(args["path"].as<std::string_view>());
  if (!result.ok) {
    return error(result.error);
  }
  ToolOutput out;
  out.text = std::move(result.text);
  return out;
}

ToolOutput list_tool(MemoryEngine& engine, std::string_view json) {
  JsonDocument args;
  if (!parse_args(json, args)) {
    return error("arguments must be an object");
  }
  const std::string_view folder = args["folder"] | "";
  const std::size_t limit = std::min<std::size_t>(args["limit"] | 200U, kMaxListedNotes);
  bool truncated = false;
  const std::vector<NoteInfo> notes = engine.list(folder, limit, truncated);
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
  search.run = [&engine](std::string_view args, const Principal&) {
    return search_tool(engine, args);
  };
  server.add_tool(std::move(search));

  ToolDefinition read = make(
      "pb_read_note", "Read a note", "Return the Markdown text of one note, by its path.",
      R"({"type":"object","properties":{"path":{"type":"string","description":"Card-relative path such as Projects/pocket-brain.md"}},"required":["path"],"additionalProperties":false})");
  read.run = [&engine](std::string_view args, const Principal&) { return read_tool(engine, args); };
  server.add_tool(std::move(read));

  ToolDefinition list = make(
      "pb_list_notes", "List notes",
      "List note paths, in one PARA folder (Inbox, Projects, Areas, Resources, Archives) or all.",
      R"({"type":"object","properties":{"folder":{"type":"string","enum":["Inbox","Projects","Areas","Resources","Archives"]},"limit":{"type":"integer","minimum":1,"maximum":4000}},"additionalProperties":false})");
  list.run = [&engine](std::string_view args, const Principal&) { return list_tool(engine, args); };
  server.add_tool(std::move(list));
}

}  // namespace pb::memory
