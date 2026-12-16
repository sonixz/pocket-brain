// SPDX-License-Identifier: MIT
#include "pb/mcp/http.hpp"

#include <ArduinoJson.h>

#include <algorithm>
#include <cctype>

namespace pb::mcp {
namespace {

constexpr std::string_view kPairPrefix = "/pair/";

std::string lower(std::string_view text) {
  std::string out(text);
  std::transform(out.begin(), out.end(), out.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return out;
}

HttpResponse json_response(int status, const JsonDocument& doc) {
  HttpResponse response;
  response.status = status;
  response.headers.emplace_back("Content-Type", "application/json");
  response.headers.emplace_back("Cache-Control", "no-store");
  serializeJson(doc, response.body);
  return response;
}

HttpResponse simple_error(int status, const char* error, const char* message) {
  JsonDocument doc;
  doc["error"] = error;
  doc["message"] = message;
  return json_response(status, doc);
}

// "Bearer <token>" -> token, or "".
std::string_view bearer_token(std::string_view authorization) {
  constexpr std::string_view kScheme = "bearer ";
  if (authorization.size() <= kScheme.size()) {
    return {};
  }
  if (lower(authorization.substr(0, kScheme.size())) != kScheme) {
    return {};
  }
  std::string_view token = authorization.substr(kScheme.size());
  while (!token.empty() && token.front() == ' ') {
    token.remove_prefix(1);
  }
  return token;
}

bool media_type_is(std::string_view header, std::string_view type) {
  const std::string value = lower(header);
  const std::size_t semicolon = value.find(';');
  std::string_view base = std::string_view(value).substr(0, semicolon);
  while (!base.empty() && base.back() == ' ') {
    base.remove_suffix(1);
  }
  return base == type;
}

}  // namespace

std::string_view HttpRequest::header(std::string_view lowercase_name) const {
  for (const auto& [name, value] : headers) {
    if (name == lowercase_name) {
      return value;
    }
  }
  return {};
}

std::string_view HttpResponse::header(std::string_view name) const {
  for (const auto& [key, value] : headers) {
    if (lower(key) == lower(name)) {
      return value;
    }
  }
  return {};
}

HttpResponse HttpService::handle(const HttpRequest& request) {
  const std::string_view origin = request.header("origin");
  if (!origin.empty() && std::find(config_.allowed_origins.begin(), config_.allowed_origins.end(),
                                   origin) == config_.allowed_origins.end()) {
    return simple_error(403, "forbidden_origin", "requests from this browser origin are refused");
  }
  if (request.body.size() > kMaxBodyBytes) {
    return simple_error(413, "too_large", "request body is larger than 64 KB");
  }
  const bool needs_auth =
      (request.path == "/mcp" || request.path == "/pair") && request.method == "POST";
  if (needs_auth && limiter_ != nullptr) {
    const std::uint64_t wait_ms = limiter_->retry_after_ms(request.client);
    if (wait_ms > 0) {
      HttpResponse response = simple_error(
          429, "too_many_attempts", "too many failed attempts from this address; wait and retry");
      response.headers.emplace_back("Retry-After", std::to_string((wait_ms + 999) / 1000));
      return response;
    }
  }
  if (request.path == "/mcp") {
    if (request.method == "POST") {
      return handle_mcp(request);
    }
    HttpResponse response = simple_error(405, "method_not_allowed", "use POST on /mcp");
    response.headers.emplace_back("Allow", "POST");
    return response;
  }
  if (request.path == "/pair" && request.method == "POST") {
    return handle_pair_request(request);
  }
  if (request.path.rfind(kPairPrefix, 0) == 0 && request.method == "GET") {
    return handle_pair_poll(std::string_view(request.path).substr(kPairPrefix.size()));
  }
  if (request.path == "/.well-known/pocket-brain" && request.method == "GET") {
    return discovery();
  }
  return simple_error(404, "not_found", "unknown path");
}

HttpResponse HttpService::handle_mcp(const HttpRequest& request) {
  const std::optional<Principal> caller =
      tokens_.authenticate(bearer_token(request.header("authorization")));
  if (!caller) {
    if (limiter_ != nullptr) {
      limiter_->record_failure(request.client);
    }
    HttpResponse response = simple_error(
        401, "unauthorized",
        "Missing or invalid bearer token. To pair this agent: on the device choose "
        "Pocket Brain > Pair agent, then POST /pair with the code shown in the QR code. "
        "See GET /.well-known/pocket-brain.");
    response.headers.emplace_back("WWW-Authenticate", "Bearer realm=\"pocket-brain\"");
    return response;
  }
  if (limiter_ != nullptr) {
    limiter_->record_success(request.client);
  }
  if (!media_type_is(request.header("content-type"), "application/json")) {
    return simple_error(415, "unsupported_media_type", "Content-Type must be application/json");
  }
  const std::string accept = lower(request.header("accept"));
  if (!accept.empty() && accept.find("application/json") == std::string::npos &&
      accept.find("*/*") == std::string::npos) {
    return simple_error(406, "not_acceptable", "Accept must include application/json");
  }
  const RpcResponse rpc = server_.handle(
      RpcRequest{request.body, request.header("mcp-protocol-version"), request.header("mcp-method"),
                 request.header("mcp-name"), &*caller});
  HttpResponse response;
  response.status = rpc.http_status;
  if (!rpc.body.empty()) {
    response.headers.emplace_back("Content-Type", "application/json");
    response.body = rpc.body;
  }
  return response;
}

HttpResponse HttpService::handle_pair_request(const HttpRequest& request) {
  if (!media_type_is(request.header("content-type"), "application/json")) {
    return simple_error(415, "unsupported_media_type", "Content-Type must be application/json");
  }
  JsonDocument body;
  if (deserializeJson(body, request.body) != DeserializationError::Ok ||
      !body.is<JsonObjectConst>()) {
    return simple_error(400, "bad_request", "body must be a JSON object");
  }
  std::vector<std::string_view> words;
  if (body["scopes"].is<JsonArrayConst>()) {
    for (JsonVariantConst item : body["scopes"].as<JsonArrayConst>()) {
      words.push_back(item.as<std::string_view>());
    }
  } else {
    words.push_back("read");  // read-only unless asked otherwise
  }
  const std::optional<std::uint8_t> scopes = scopes_from_words(words);
  const PairingRequestResult result =
      pairing_.request(body["code"].as<std::string_view>(),
                       body["client_name"].as<std::string_view>(), scopes.value_or(kScopeNone));
  if (result.error == PairingRequestError::WrongCode && limiter_ != nullptr) {
    limiter_->record_failure(request.client);
  }
  if (result.error != PairingRequestError::None) {
    const int status = result.error == PairingRequestError::WrongCode          ? 403
                       : result.error == PairingRequestError::AlreadyRequested ? 409
                       : result.error == PairingRequestError::Expired          ? 410
                       : result.error == PairingRequestError::NoSession        ? 409
                                                                               : 400;
    JsonDocument doc;
    doc["error"] = "pairing_refused";
    doc["message"] = describe(result.error);
    return json_response(status, doc);
  }
  JsonDocument doc;
  doc["status"] = "pending";
  doc["request_id"] = result.request_id;
  doc["poll"] = std::string(kPairPrefix) + result.request_id;
  doc["message"] = "Confirm on the device, then poll this URL.";
  return json_response(202, doc);
}

HttpResponse HttpService::handle_pair_poll(std::string_view request_id) {
  PairingPoll poll = pairing_.poll(request_id);
  JsonDocument doc;
  switch (poll.status) {
    case PairingStatus::Pending:
      doc["status"] = "pending";
      return json_response(200, doc);
    case PairingStatus::Approved: {
      if (!poll.token) {
        return simple_error(500, "internal_error", "approved request without a token");
      }
      doc["status"] = "approved";
      doc["token"] = poll.token->token;
      doc["token_id"] = poll.token->record.id;
      doc["scopes"] = scopes_to_string(poll.token->record.scopes);
      // Plain HTTP only for a server without TLS (unit tests); devices serve HTTPS.
      doc["mcp_url"] = std::string(config_.tls_pin.empty() ? "http" : "https") + "://" +
                       config_.host + ":" + std::to_string(config_.port) + "/mcp";
      doc["message"] = "Store this token now: it is shown only once.";
      return json_response(200, doc);
    }
    case PairingStatus::Denied:
      doc["status"] = "denied";
      return json_response(403, doc);
    case PairingStatus::Expired:
      doc["status"] = "expired";
      return json_response(410, doc);
    case PairingStatus::Unknown:
      break;
  }
  return simple_error(404, "unknown_request", "no pairing request with this id");
}

HttpResponse HttpService::discovery() const {
  JsonDocument doc;
  doc["name"] = config_.device_name;
  doc["mcp_endpoint"] = "/mcp";
  doc["pair_endpoint"] = "/pair";
  JsonArray versions = doc["mcp_protocol_versions"].to<JsonArray>();
  versions.add(kModernVersion);
  versions.add(kLegacyVersion);
  versions.add(kLegacyVersionOlder);
  doc["auth"] = "bearer token from device-confirmed pairing";
  doc["pairing_open"] = pairing_.active();
  if (!config_.tls_pin.empty()) {
    doc["scheme"] = "https";
    doc["tls_pin"] = "sha256//" + config_.tls_pin;
  }
  return json_response(200, doc);
}

MdnsService make_mdns_service(const DeviceConfig& config) {
  MdnsService service;
  std::string host = config.host;
  const std::size_t dot = host.find('.');
  service.hostname = host.substr(0, dot);
  service.port = config.port;
  service.txt = {
      {"path", "/mcp"}, {"pair", "/pair"}, {"proto", std::string(kModernVersion)}, {"v", "1"}};
  return service;
}

}  // namespace pb::mcp
