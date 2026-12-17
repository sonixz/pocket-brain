// Pocket Brain portal: what the route files share. Not part of the public API.
// SPDX-License-Identifier: MIT
#pragma once

#include <ArduinoJson.h>

#include <string>
#include <string_view>

#include "pb/mcp/http.hpp"
#include "pb/portal/guard.hpp"

namespace pb::portal::detail {

inline pb::mcp::HttpResponse json_response(int status, const JsonDocument& doc) {
  pb::mcp::HttpResponse response;
  response.status = status;
  response.headers.emplace_back("Content-Type", "application/json");
  serializeJson(doc, response.body);
  add_security_headers(response, kApiCsp);
  return response;
}

inline pb::mcp::HttpResponse error(int status, std::string_view code, std::string_view message) {
  JsonDocument doc;
  doc["error"] = code;
  doc["message"] = message;
  return json_response(status, doc);
}

inline pb::mcp::HttpResponse storage_error() {
  return error(500, "storage_error", "the card refused the request");
}

inline pb::mcp::HttpResponse bad_request(std::string_view message) {
  return error(400, "bad_request", message);
}

// The body of a POST as a JSON object; false when it is not one.
inline bool parse_object(std::string_view body, JsonDocument& doc) {
  return deserializeJson(doc, body) == DeserializationError::Ok && doc.is<JsonObjectConst>();
}

// A 409 that tells the client what is on the card now (null when nothing is).
inline pb::mcp::HttpResponse conflict(std::string_view code, std::string_view message, bool exists,
                                      std::string_view current_revision) {
  JsonDocument doc;
  doc["error"] = code;
  doc["message"] = message;
  if (exists) {
    doc["current_revision"] = current_revision;
  } else {
    doc["current_revision"] = nullptr;
  }
  return json_response(409, doc);
}

// Where a version the portal sets aside is kept: the note's own path under
// `folder`, with the start of its revision before the extension, e.g.
// ".pocketbrain/history/Projects/plan.3f2a9c0d1b7e.md".
inline std::string kept_path(std::string_view folder, std::string_view path,
                             std::string_view revision) {
  const std::size_t dot = path.rfind('.');  // a checked note path always has an extension
  std::string out(folder);
  out += '/';
  out += path.substr(0, dot);
  out += '.';
  out += revision.substr(0, 12);
  out += path.substr(dot);
  return out;
}

// The reverse: "Projects/plan.3f2a9c0d1b7e.md" gives "Projects/plan.md" and
// "3f2a9c0d1b7e". False when the name has not that shape.
inline bool split_kept(std::string_view kept, std::string& path, std::string& prefix) {
  constexpr std::size_t kPrefix = 12;
  const std::size_t dot = kept.rfind('.');
  if (dot == std::string_view::npos || dot < kPrefix + 2 || kept[dot - kPrefix - 1] != '.') {
    return false;
  }
  const std::string_view hex = kept.substr(dot - kPrefix, kPrefix);
  for (const char c : hex) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
      return false;
    }
  }
  prefix = std::string(hex);
  path = std::string(kept.substr(0, dot - kPrefix - 1));
  path += kept.substr(dot);
  return true;
}

}  // namespace pb::portal::detail
