// SPDX-License-Identifier: MIT
#include "pb/mcp/tunnel.hpp"

#include <ArduinoJson.h>

#include <cctype>
#include <limits>

namespace pb::mcp::tunnel {
namespace {

std::string header_value(const Headers& headers, std::string_view name) {
  for (const auto& [key, values] : headers) {
    if (key.size() != name.size() || values.empty()) {
      continue;
    }
    bool same = true;
    for (std::size_t i = 0; i < key.size(); ++i) {
      if (std::tolower(static_cast<unsigned char>(key[i])) !=
          std::tolower(static_cast<unsigned char>(name[i]))) {
        same = false;
        break;
      }
    }
    if (same) {
      return values.front();
    }
  }
  return {};
}

}  // namespace

std::optional<std::uint64_t> parse_response_timeout(std::string_view value) {
  std::size_t digits = 0;
  while (digits < value.size() && value[digits] >= '0' && value[digits] <= '9') {
    ++digits;
  }
  if (digits == 0 || digits > 15) {
    return std::nullopt;
  }
  std::uint64_t number = 0;
  for (std::size_t i = 0; i < digits; ++i) {
    number = number * 10 + static_cast<std::uint64_t>(value[i] - '0');
  }
  const std::string_view unit = value.substr(digits);
  if (unit == "ns") {
    return number / 1'000'000;
  }
  if (unit == "us") {
    return number / 1'000;
  }
  if (unit == "ms") {
    return number;
  }
  if (unit == "s") {
    return number * 1'000;
  }
  if (unit == "m") {
    return number * 60'000;
  }
  if (unit == "h") {
    return number * 3'600'000;
  }
  return std::nullopt;
}

PollResult parse_poll_response(std::string_view body) {
  PollResult result;
  JsonDocument doc;
  if (deserializeJson(doc, body.data(), body.size()) != DeserializationError::Ok) {
    result.error = "poll body is not valid JSON";
    return result;
  }
  if (!doc["commands"].is<JsonArrayConst>()) {
    result.error = "poll body has no commands array";
    return result;
  }
  for (JsonVariantConst item : doc["commands"].as<JsonArrayConst>()) {
    Command command;
    command.type_name = item["command_type"] | "jsonrpc";  // OpenAPI default
    command.type = command.type_name == "jsonrpc"               ? CommandType::JsonRpc
                   : command.type_name == "session_termination" ? CommandType::SessionTermination
                                                                : CommandType::Unknown;
    command.request_id = item["request_id"] | "";
    command.shard_token = item["shard_token"] | "";
    command.channel = item["channel"] | "main";
    if (command.request_id.empty() || command.shard_token.empty()) {
      continue;  // cannot be answered: skip, keep polling
    }
    if (item["response_timeout"].is<const char*>()) {
      command.response_timeout_ms =
          parse_response_timeout(item["response_timeout"].as<std::string_view>());
    }
    if (item["headers"].is<JsonObjectConst>()) {
      for (JsonPairConst pair : item["headers"].as<JsonObjectConst>()) {
        std::vector<std::string> values;
        for (JsonVariantConst v : pair.value().as<JsonArrayConst>()) {
          values.emplace_back(v.as<std::string>());
        }
        command.headers.emplace_back(pair.key().c_str(), std::move(values));
      }
    }
    if (command.type == CommandType::JsonRpc) {
      if (!item["jsonrpc"].is<JsonObjectConst>()) {
        continue;  // required by the schema
      }
      serializeJson(item["jsonrpc"], command.jsonrpc_json);
    }
    result.commands.push_back(std::move(command));
  }
  result.ok = true;
  return result;
}

Response handle_command(const McpServer& server, const Principal& caller, const Command& command) {
  Response response;
  if (command.type == CommandType::Unknown) {
    return response;  // log and keep polling; never reinterpret as JSON-RPC
  }
  response.send = true;
  response.shard_token = command.shard_token;

  JsonDocument payload;
  payload["request_id"] = command.request_id;
  payload["channel"] = command.channel;

  if (command.type == CommandType::SessionTermination) {
    // Pocket Brain issues no MCP sessions: nothing to close.
    payload["resp_code"] = 204;
    payload["resp_type"] = "session_termination_response";
    serializeJson(payload, response.body_json);
    return response;
  }

  // The tunnel delivers the JSON-RPC message; MCP headers may or may not be
  // forwarded in `headers`. When absent they are derived from the message,
  // because the control plane has already authenticated the request.
  JsonDocument message;
  deserializeJson(message, command.jsonrpc_json);
  std::string version = header_value(command.headers, "MCP-Protocol-Version");
  std::string method = header_value(command.headers, "Mcp-Method");
  std::string name = header_value(command.headers, "Mcp-Name");
  if (version.empty()) {
    version = message["params"]["_meta"]["io.modelcontextprotocol/protocolVersion"] | "";
  }
  if (method.empty()) {
    method = message["method"] | "";
  }
  if (name.empty() && method == "tools/call") {
    name = message["params"]["name"] | "";
  }
  const RpcResponse rpc =
      server.handle(RpcRequest{command.jsonrpc_json, version, method, name, &caller});

  payload["resp_code"] = rpc.http_status;
  if (rpc.body.empty()) {
    payload["resp_type"] = "notify_ack";
  } else {
    JsonDocument result;
    deserializeJson(result, rpc.body);
    payload["resp_json"] = result.as<JsonVariantConst>();
    payload["resp_headers"]["Content-Type"].add("application/json");
    payload["resp_type"] = "jsonrpc_response";
  }
  serializeJson(payload, response.body_json);
  return response;
}

std::vector<std::pair<std::string, std::string>> control_plane_headers(std::string_view api_key,
                                                                       std::string_view version) {
  return {{"Authorization", "Bearer " + std::string(api_key)},
          {"X-Tunnel-Client-Name", std::string(kClientName)},
          {"X-Tunnel-Client-Version", std::string(version)},
          {"X-Tunnel-MCP-Server-Info", std::string(kServerInfoV1)}};
}

std::string poll_path(std::string_view tunnel_id, unsigned limit, unsigned timeout_ms) {
  return "/v1/tunnels/" + std::string(tunnel_id) + "/poll?limit=" + std::to_string(limit) +
         "&timeout_ms=" + std::to_string(timeout_ms);
}

}  // namespace pb::mcp::tunnel
