// SPDX-License-Identifier: MIT
#include "pb/portal/service.hpp"

#include <ArduinoJson.h>

#include <algorithm>
#include <cstdio>
#include <utility>
#include <vector>

#include "pb/memory/engine.hpp"
#include "pb/note_path.hpp"
#include "pb/para.hpp"

namespace pb::portal {
namespace {

using pb::mcp::HttpRequest;
using pb::mcp::HttpResponse;
using pb::memory::StoreStatus;

HttpResponse json_response(int status, const JsonDocument& doc) {
  HttpResponse response;
  response.status = status;
  response.headers.emplace_back("Content-Type", "application/json");
  serializeJson(doc, response.body);
  add_security_headers(response, kApiCsp);
  return response;
}

HttpResponse error(int status, std::string_view code, std::string_view message) {
  JsonDocument doc;
  doc["error"] = code;
  doc["message"] = message;
  return json_response(status, doc);
}

HttpResponse method_not_allowed(const char* allow) {
  HttpResponse response = error(405, "method_not_allowed", "this route does not take this method");
  response.headers.emplace_back("Allow", allow);
  return response;
}

HttpResponse storage_error() { return error(500, "storage_error", "the card refused the request"); }

bool is_json(std::string_view content_type) {
  std::string base;
  for (char c : content_type.substr(0, content_type.find(';'))) {
    if (c != ' ') {
      base.push_back(c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c);
    }
  }
  return base == "application/json";
}

// "Bearer <token>" -> token, or "".
std::string_view bearer(std::string_view authorization) {
  constexpr std::string_view kScheme = "bearer ";
  if (authorization.size() <= kScheme.size()) {
    return {};
  }
  for (std::size_t i = 0; i < kScheme.size(); ++i) {
    const char c = authorization[i];
    if ((c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c) != kScheme[i]) {
      return {};
    }
  }
  std::string_view token = authorization.substr(kScheme.size());
  while (!token.empty() && token.front() == ' ') {
    token.remove_prefix(1);
  }
  return token;
}

std::string session_cookie(std::string_view token) {
  // __Host-: the browser keeps it only from HTTPS, for this host alone, for every path.
  // HttpOnly: the page's script cannot read it. SameSite=Strict: no other site sends it.
  std::string cookie(kSessionCookie);
  cookie += "=";
  cookie += token;
  cookie += "; Path=/; Secure; HttpOnly; SameSite=Strict";
  if (token.empty()) {
    cookie += "; Max-Age=0";
  }
  return cookie;
}

void add_limits(JsonObject limits) {
  limits["note_bytes"] = kMaxPortalNoteBytes;
  limits["habit_note_bytes"] = kMaxPortalHabitNoteBytes;
  limits["read_bytes"] = pb::memory::kMaxNoteReadBytes;
  limits["body_bytes"] = kMaxPortalBodyBytes;
  limits["list_page"] = kListPageMax;
}

// The body of a POST as a JSON object; false when it is not one.
bool parse_object(std::string_view body, JsonDocument& doc) {
  return deserializeJson(doc, body) == DeserializationError::Ok && doc.is<JsonObjectConst>();
}

HttpResponse bad_request(std::string_view message) { return error(400, "bad_request", message); }

// Where the version a write replaces is kept: the note's own path under the
// history folder, with the start of its revision before the extension, e.g.
// ".pocketbrain/history/Projects/plan.3f2a9c0d1b7e.md".
std::string history_path(std::string_view folder, std::string_view path,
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

}  // namespace

PortalPage page_from_html(std::string html) {
  const auto inline_text = [&html](std::string_view open, std::string_view close) {
    const std::size_t start = html.find(open);
    if (start == std::string::npos) {
      return std::string();
    }
    const std::size_t from = start + open.size();
    const std::size_t end = html.find(close, from);
    return end == std::string::npos ? std::string() : csp_hash(html.substr(from, end - from));
  };
  PortalPage page;
  page.csp = page_csp(inline_text("<script>", "</script>"), inline_text("<style>", "</style>"));
  page.body = std::move(html);
  return page;
}

bool PortalService::owns(std::string_view path) noexcept {
  return path == kPagePath ||
         (path.size() > kPagePath.size() && path.substr(0, kPagePath.size()) == kPagePath &&
          path[kPagePath.size()] == '/');
}

PortalService::Caller PortalService::caller_of(const HttpRequest& request) {
  Caller caller;
  const std::string_view authorization = request.header("authorization");
  if (!authorization.empty()) {
    // A client that sends Authorization is judged on it alone, never on a cookie.
    caller.token = std::string(bearer(authorization));
    return caller;
  }
  caller.token = std::string(cookie_value(request.header("cookie"), kSessionCookie));
  caller.via_cookie = true;
  return caller;
}

HttpResponse PortalService::handle(const HttpRequest& request) {
  const GuardVerdict verdict = check_request_origin(request, config_.guard);
  if (verdict == GuardVerdict::BadHost) {
    return error(421, "wrong_host", describe(verdict));
  }
  const bool page_route = request.path == kPagePath || request.path == "/portal/";
  // A link on another site may open the page: the page holds no data, cannot be
  // framed, and the browser sends no session cookie with such a load. What the
  // page then asks, it asks from its own origin.
  const bool link_to_page =
      verdict == GuardVerdict::CrossSite && page_route && request.method == "GET";
  if (verdict != GuardVerdict::Ok && !link_to_page) {
    return error(403, "forbidden_origin", describe(verdict));
  }
  if (page_route) {
    return request.method == "GET" ? page() : method_not_allowed("GET");
  }
  if (request.path.size() <= kApiPrefix.size() ||
      std::string_view(request.path).substr(0, kApiPrefix.size()) != kApiPrefix) {
    return error(404, "not_found", "unknown path");
  }
  const std::string_view route = std::string_view(request.path).substr(kApiPrefix.size());
  if (route == "session") {
    return request.method == "GET" ? session_status(request) : method_not_allowed("GET");
  }
  const bool known = route == "session/login" || route == "session/logout" ||
                     route == "notes/list" || route == "notes/read" || route == "notes/write" ||
                     route == "import/check";
  if (!known) {
    return error(404, "not_found", "unknown path");
  }
  if (request.method != "POST") {
    return method_not_allowed("POST");
  }
  if (request.body.size() > kMaxPortalBodyBytes) {
    return error(413, "too_large", "the request body is larger than the portal accepts");
  }
  // A form on another site can post text/plain or a form encoding without asking;
  // it cannot post application/json.
  if (!is_json(request.header("content-type"))) {
    return error(415, "unsupported_media_type", "Content-Type must be application/json");
  }
  if (route == "session/login") {
    return login(request, request.body);
  }

  const Caller caller = caller_of(request);
  switch (auth_.check(caller.token, caller.via_cookie, request.header(kCsrfHeader))) {
    case SessionCheck::Ok:
      if (idle_ != nullptr) {
        idle_->activity();
      }
      break;
    case SessionCheck::BadCsrf:
      return error(403, "bad_csrf", "send the CSRF token of the session in X-PB-CSRF");
    case SessionCheck::Expired: {
      HttpResponse response = error(401, "session_expired", "the session ended; sign in again");
      response.headers.emplace_back("WWW-Authenticate", "Bearer realm=\"pocket-brain-portal\"");
      return response;
    }
    case SessionCheck::NoSession: {
      HttpResponse response =
          error(401, "unauthorized",
                "No portal session. Start the portal on the device and sign in with its code.");
      response.headers.emplace_back("WWW-Authenticate", "Bearer realm=\"pocket-brain-portal\"");
      return response;
    }
  }
  if (route == "session/logout") {
    return logout(caller);
  }
  if (route == "notes/list") {
    return list_notes(request.body);
  }
  if (route == "notes/read") {
    return read_note(request.body);
  }
  if (route == "notes/write") {
    return write_note(request.body);
  }
  return check_import(request.body);
}

HttpResponse PortalService::page() const {
  if (page_.body.empty()) {
    return error(503, "no_page", "this build carries no portal page");
  }
  HttpResponse response;
  response.status = 200;
  response.headers.emplace_back("Content-Type", "text/html; charset=utf-8");
  if (page_.gzip) {
    response.headers.emplace_back("Content-Encoding", "gzip");
  }
  response.body = page_.body;
  add_security_headers(response, page_.csp.empty() ? page_csp({}, {}) : page_.csp);
  return response;
}

HttpResponse PortalService::session_status(const HttpRequest& request) {
  const Caller caller = caller_of(request);
  JsonDocument doc;
  doc["api"] = kApiName;
  // A look at the session, not a use of it: the idle deadline does not move, and
  // the CSRF token is not asked for, because this answer is how a reloaded page
  // gets it back. Another origin cannot read this answer.
  if (auth_.check(caller.token, false, {}, false) != SessionCheck::Ok) {
    doc["authenticated"] = false;
    doc["login_open"] = auth_.login_open();
    return json_response(200, doc);
  }
  const SessionStatus status = auth_.status();
  doc["authenticated"] = true;
  doc["csrf"] = auth_.csrf();
  doc["idle_left_s"] = status.idle_left_ms / 1000;
  doc["expires_in_s"] = status.max_left_ms / 1000;
  JsonObject device = doc["device"].to<JsonObject>();
  device["name"] = config_.device_name;
  device["firmware"] = config_.firmware;
  if (local_clock_) {
    const std::optional<pb::memory::LocalStamp> now = local_clock_();
    if (now && pb::memory::valid_stamp(*now)) {
      char stamp[24];
      std::snprintf(stamp, sizeof stamp, "%04d-%02d-%02dT%02d:%02d", now->year, now->month,
                    now->day, now->hour, now->minute);
      device["time"] = std::string(stamp);
    }
  }
  add_limits(doc["limits"].to<JsonObject>());
  return json_response(200, doc);
}

HttpResponse PortalService::login(const HttpRequest& request, std::string_view body) {
  if (limiter_ != nullptr) {
    const std::uint64_t wait_ms = limiter_->retry_after_ms(request.client);
    if (wait_ms > 0) {
      HttpResponse response =
          error(429, "too_many_attempts", "too many wrong codes from this address; wait and retry");
      response.headers.emplace_back("Retry-After", std::to_string((wait_ms + 999) / 1000));
      return response;
    }
  }
  JsonDocument in;
  if (!parse_object(body, in) || !in["code"].is<std::string_view>()) {
    return bad_request("body must be a JSON object with a \"code\" string");
  }
  const std::string_view transport =
      in["transport"].is<std::string_view>() ? in["transport"].as<std::string_view>() : "cookie";
  if (transport != "cookie" && transport != "bearer") {
    return bad_request("\"transport\" is \"cookie\" or \"bearer\"");
  }
  LoginResult result = auth_.login(in["code"].as<std::string_view>());
  if (result.error != LoginError::None) {
    JsonDocument doc;
    int status = 403;
    switch (result.error) {
      case LoginError::Closed:
        status = 409;
        doc["error"] = "login_closed";
        doc["message"] = "Start the portal on the device to get a code.";
        break;
      case LoginError::Expired:
        status = 410;
        doc["error"] = "code_expired";
        doc["message"] = "This code is too old. Ask the device for a new one.";
        break;
      default:
        if (limiter_ != nullptr) {
          limiter_->record_failure(request.client);
        }
        doc["error"] = "wrong_code";
        doc["message"] = "This is not the code the device shows.";
        doc["attempts_left"] = result.attempts_left;
        break;
    }
    return json_response(status, doc);
  }
  if (!result.grant.has_value()) {
    // PortalAuth gives a grant with every success; this keeps a future mistake from being a crash.
    return error(500, "internal_error", "the session could not be made");
  }
  const SessionGrant& grant = *result.grant;
  if (limiter_ != nullptr) {
    limiter_->record_success(request.client);
  }
  if (idle_ != nullptr) {
    idle_->activity();
  }
  JsonDocument doc;
  doc["authenticated"] = true;
  doc["transport"] = transport;
  doc["csrf"] = grant.csrf;
  doc["idle_timeout_s"] = kSessionIdleMs / 1000;
  doc["max_session_s"] = kSessionMaxMs / 1000;
  if (transport == "bearer") {
    // For a client that is not a browser (the Desktop Hub): shown once, never stored here.
    doc["token"] = grant.token;
    return json_response(200, doc);
  }
  HttpResponse response = json_response(200, doc);
  response.headers.emplace_back("Set-Cookie", session_cookie(grant.token));
  return response;
}

HttpResponse PortalService::logout(const Caller& caller) {
  auth_.logout(caller.token);
  JsonDocument doc;
  doc["authenticated"] = false;
  HttpResponse response = json_response(200, doc);
  if (caller.via_cookie) {
    response.headers.emplace_back("Set-Cookie", session_cookie({}));
  }
  return response;
}

HttpResponse PortalService::list_notes(std::string_view body) {
  JsonDocument in;
  if (!parse_object(body, in)) {
    return bad_request("body must be a JSON object");
  }
  const std::string_view folder =
      in["folder"].is<std::string_view>() ? in["folder"].as<std::string_view>() : "";
  if (!folder.empty() && !pb::place_from_folder(folder)) {
    return error(400, "bad_folder",
                 "folder is Inbox, Projects, Areas, Resources, Archives, or empty for all");
  }
  const std::string_view after =
      in["after"].is<std::string_view>() ? in["after"].as<std::string_view>() : "";
  std::size_t limit = kListPageDefault;
  if (in["limit"].is<int>()) {
    const int asked = in["limit"].as<int>();
    if (asked < 1) {
      return bad_request("\"limit\" is at least 1");
    }
    limit = std::min(static_cast<std::size_t>(asked), kListPageMax);
  }

  std::vector<pb::memory::NoteInfo> notes;
  for (pb::Place place : pb::kAllPlaces) {
    if (folder.empty() || folder == pb::folder_name(place)) {
      store_.list(pb::folder_name(place), pb::kMaxDepth, pb::memory::kMaxListedNotes, notes);
    }
  }
  const bool card_truncated = notes.size() >= pb::memory::kMaxListedNotes;
  // Only what the path guard accepts is a note: temporary files and other types stay out.
  notes.erase(std::remove_if(notes.begin(), notes.end(),
                             [](const pb::memory::NoteInfo& n) {
                               return !pb::validate_note_path(n.path).ok();
                             }),
              notes.end());
  std::sort(
      notes.begin(), notes.end(),
      [](const pb::memory::NoteInfo& a, const pb::memory::NoteInfo& b) { return a.path < b.path; });

  JsonDocument doc;
  doc["total"] = notes.size();
  doc["truncated"] = card_truncated;
  JsonArray out = doc["notes"].to<JsonArray>();
  std::size_t sent = 0;
  std::string_view last;
  bool more = false;
  for (const pb::memory::NoteInfo& note : notes) {
    if (!after.empty() && note.path <= after) {
      continue;
    }
    if (sent == limit) {
      more = true;
      break;
    }
    JsonObject item = out.add<JsonObject>();
    item["path"] = note.path;
    item["size"] = note.size;
    last = note.path;
    ++sent;
  }
  if (more) {
    doc["next"] = last;  // send it back as "after" for the following page
  } else {
    doc["next"] = nullptr;
  }
  return json_response(200, doc);
}

HttpResponse PortalService::read_note(std::string_view body) {
  JsonDocument in;
  if (!parse_object(body, in) || !in["path"].is<std::string_view>()) {
    return bad_request("body must be a JSON object with a \"path\" string");
  }
  const std::string_view path = in["path"].as<std::string_view>();
  const pb::PathCheck where = pb::validate_note_path(path);
  if (!where.ok()) {
    return error(400, "bad_path", pb::describe(where.error));
  }
  std::string text;
  switch (store_.read(path, pb::memory::kMaxNoteReadBytes, text)) {
    case StoreStatus::Ok:
      break;
    case StoreStatus::NotFound:
      return error(404, "not_found", "no note at this path");
    case StoreStatus::TooLarge:
      return error(413, "too_large", "the note is larger than 256 KB");
    default:
      return storage_error();
  }
  if (!valid_utf8(text)) {
    return error(422, "not_text", "the file is not UTF-8 text");
  }
  JsonDocument doc;
  doc["path"] = path;
  doc["size"] = text.size();
  doc["revision"] = note_revision(text);
  doc["writable"] = text.size() <= kMaxPortalNoteBytes;
  doc["content"] = text;
  return json_response(200, doc);
}

HttpResponse PortalService::write_note(std::string_view body) {
  JsonDocument in;
  if (!parse_object(body, in) || !in["path"].is<std::string_view>() ||
      !in["content"].is<std::string_view>()) {
    return bad_request("body must be a JSON object with \"path\" and \"content\" strings");
  }
  const std::string_view path = in["path"].as<std::string_view>();
  const std::string_view content = in["content"].as<std::string_view>();
  std::string_view base;
  if (!in["base_revision"].isNull()) {
    base = in["base_revision"].is<std::string_view>() ? in["base_revision"].as<std::string_view>()
                                                      : std::string_view("?");
    if (!is_revision(base)) {
      return bad_request("\"base_revision\" is the revision that was read, or null to create");
    }
  }
  const NoteCheck check = check_note(path, content);
  if (!check.ok) {
    JsonDocument doc;
    doc["error"] = "invalid_note";
    doc["code"] = check.code;
    doc["message"] = check.detail;
    return json_response(422, doc);
  }

  const std::string revision = note_revision(content);
  std::string current;
  const StoreStatus found = store_.read(path, pb::memory::kMaxNoteReadBytes, current);
  if (found == StoreStatus::TooLarge) {
    return error(413, "too_large", "the note on the card is larger than 256 KB; it is left alone");
  }
  if (found != StoreStatus::Ok && found != StoreStatus::NotFound) {
    return storage_error();
  }
  const bool exists = found == StoreStatus::Ok;
  const std::string current_revision = exists ? note_revision(current) : std::string();

  const auto conflict = [&](std::string_view code, std::string_view message) {
    JsonDocument doc;
    doc["error"] = code;
    doc["message"] = message;
    if (exists) {
      doc["current_revision"] = current_revision;
    } else {
      doc["current_revision"] = nullptr;
    }
    return json_response(409, doc);
  };
  JsonDocument doc;
  doc["path"] = path;
  doc["size"] = content.size();
  doc["revision"] = revision;
  doc["kind"] = kind_name(check.kind);
  doc["created"] = !exists;
  doc["unchanged"] = false;
  doc["previous_kept"] = false;
  if (exists && revision == current_revision) {
    // The card already holds these bytes: nothing to write, whatever revision the
    // client read. This is what makes a write safe to send again after a lost answer.
    doc["unchanged"] = true;
    return json_response(200, doc);
  }
  if (base.empty() && exists) {
    return conflict("exists", "a note already has this path; read it and send its revision");
  }
  if (!base.empty() && (!exists || base != current_revision)) {
    return conflict("revision_mismatch", exists
                                             ? "the note changed since it was read; read it again"
                                             : "the note is no longer on the card");
  }
  if (!exists) {
    const StoreStatus made = store_.create(path, content);
    if (made == StoreStatus::Exists) {
      return conflict("exists", "a note already has this path; read it and send its revision");
    }
    if (made != StoreStatus::Ok) {
      return storage_error();
    }
  } else {
    if (!config_.history_folder.empty()) {
      // No overwrite without a copy of what is replaced.
      const StoreStatus saved =
          store_.create(history_path(config_.history_folder, path, current_revision), current);
      if (saved != StoreStatus::Ok && saved != StoreStatus::Exists) {
        return error(500, "storage_error",
                     "the previous version could not be kept; nothing was changed");
      }
      doc["previous_kept"] = true;
    }
    if (replacer_.replace(path, content) != StoreStatus::Ok) {
      return storage_error();
    }
  }
  if (indexer_ != nullptr) {
    indexer_->note_written(path, content);
  }
  return json_response(200, doc);
}

HttpResponse PortalService::check_import(std::string_view body) {
  JsonDocument in;
  if (!parse_object(body, in) || !in["path"].is<std::string_view>() ||
      !in["content"].is<std::string_view>()) {
    return bad_request("body must be a JSON object with \"path\" and \"content\" strings");
  }
  const std::string_view path = in["path"].as<std::string_view>();
  const std::string_view content = in["content"].as<std::string_view>();
  const NoteCheck check = check_note(path, content);
  JsonDocument doc;
  doc["ok"] = check.ok;
  doc["kind"] = kind_name(check.kind);
  if (!check.ok) {
    doc["code"] = check.code;
    doc["message"] = check.detail;
  }
  JsonArray warnings = doc["warnings"].to<JsonArray>();
  for (const std::string& warning : check.warnings) {
    warnings.add(warning);
  }
  doc["revision"] = note_revision(content);
  // What a write would meet on the card. Only for a path the guard accepts.
  doc["exists"] = false;
  doc["same"] = false;
  doc["current_revision"] = nullptr;
  if (pb::validate_note_path(path).ok()) {
    std::string current;
    const StoreStatus found = store_.read(path, pb::memory::kMaxNoteReadBytes, current);
    if (found == StoreStatus::Ok) {
      const std::string current_revision = note_revision(current);
      doc["exists"] = true;
      doc["same"] = current == content;
      doc["current_revision"] = current_revision;
    } else if (found == StoreStatus::TooLarge) {
      doc["exists"] = true;
    }
  }
  return json_response(200, doc);
}

}  // namespace pb::portal
