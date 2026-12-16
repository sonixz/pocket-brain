// SPDX-License-Identifier: MIT
#include "pb/mcp/notebook_tools.hpp"

#include <ArduinoJson.h>

#include "pb/para.hpp"

namespace pb::mcp {
namespace {

// Keeps a front-matter value on one line and free of quotes.
std::string single_line(std::string_view text, std::size_t max_bytes) {
  std::string out;
  for (char c : text) {
    if (out.size() >= max_bytes) {
      break;
    }
    if (c == '\n' || c == '\r' || c == '\t') {
      out.push_back(' ');
    } else if (c == '"') {
      out.push_back('\'');
    } else if (static_cast<unsigned char>(c) >= 0x20) {
      out.push_back(c);
    }
  }
  return out;
}

ToolOutput list_places() {
  JsonDocument structured;
  JsonArray places = structured["places"].to<JsonArray>();
  std::string text = "PARA places on the card:";
  for (pb::Place place : pb::kAllPlaces) {
    const std::string folder(pb::folder_name(place));
    places.add<JsonObject>()["folder"] = folder;
    text += "\n- " + folder + "/";
  }
  ToolOutput output;
  output.text = text;
  serializeJson(structured, output.structured_json);
  return output;
}

ToolOutput capture(NoteSink& sink, std::string_view arguments_json, const Principal& caller) {
  JsonDocument args;
  ToolOutput output;
  if (deserializeJson(args, arguments_json.data(), arguments_json.size()) !=
      DeserializationError::Ok) {
    output.is_error = true;
    output.text = "arguments must be a JSON object";
    return output;
  }
  const std::string_view text = args["text"].as<std::string_view>();
  const std::string_view title = args["title"].as<std::string_view>();
  if (text.empty()) {
    output.is_error = true;
    output.text = "text is required and must not be empty";
    return output;
  }
  if (text.size() > kMaxCaptureBytes) {
    output.is_error = true;
    output.text = "text is larger than 8 KB; split it into several notes";
    return output;
  }
  const CaptureResult result = sink.capture(single_line(title, kMaxTitleBytes),
                                            capture_markdown(title, text, caller.client_name));
  if (!result.ok) {
    output.is_error = true;
    output.text = "capture failed: " + result.error;
    return output;
  }
  JsonDocument structured;
  structured["path"] = result.path;
  serializeJson(structured, output.structured_json);
  output.text = "Captured into " + result.path;
  return output;
}

}  // namespace

std::string capture_markdown(std::string_view title, std::string_view body,
                             std::string_view client_name) {
  std::string out = "---\n";
  const std::string clean_title = single_line(title, kMaxTitleBytes);
  if (!clean_title.empty()) {
    out += "title: \"" + clean_title + "\"\n";
  }
  out += "source: \"" + single_line(client_name, 48) + "\"\n";
  out += "tags: [inbox, captured]\n";
  out += "---\n";
  out += body;
  if (body.empty() || body.back() != '\n') {
    out += '\n';
  }
  return out;
}

void register_notebook_tools(McpServer& server, NoteSink& sink) {
  ToolDefinition places;
  places.name = "pb_list_places";
  places.title = "List PARA places";
  places.description = "List the top-level PARA folders of the Pocket Brain notebook.";
  places.input_schema_json = R"({"type":"object","properties":{},"additionalProperties":false})";
  places.required_scope = kScopeRead;
  places.read_only_hint = true;
  places.run = [](std::string_view, const Principal&) { return list_places(); };
  server.add_tool(std::move(places));

  ToolDefinition capture_tool;
  capture_tool.name = "pb_capture_note";
  capture_tool.title = "Capture a note into Inbox";
  capture_tool.description =
      "Create a new Markdown note in the Inbox of the Pocket Brain notebook. Needs a token with "
      "write permission.";
  capture_tool.input_schema_json =
      R"({"type":"object","properties":{"text":{"type":"string","description":"Markdown body, up to 8 KB"},"title":{"type":"string","description":"Optional short title"}},"required":["text"],"additionalProperties":false})";
  capture_tool.required_scope = kScopeWrite;
  capture_tool.read_only_hint = false;
  capture_tool.run = [&sink](std::string_view arguments, const Principal& caller) {
    return capture(sink, arguments, caller);
  };
  server.add_tool(std::move(capture_tool));
}

}  // namespace pb::mcp
