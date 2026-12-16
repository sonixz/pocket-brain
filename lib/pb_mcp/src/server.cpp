// SPDX-License-Identifier: MIT
#include "pb/mcp/server.hpp"

#include <ArduinoJson.h>

#include <utility>

namespace pb::mcp {
namespace {

constexpr const char* kMetaVersionKey = "io.modelcontextprotocol/protocolVersion";
constexpr const char* kMetaCapabilitiesKey = "io.modelcontextprotocol/clientCapabilities";
constexpr const char* kMetaServerInfoKey = "io.modelcontextprotocol/serverInfo";

std::string serialize(const JsonDocument& doc) {
  std::string out;
  serializeJson(doc, out);
  return out;
}

RpcResponse error_response(int http_status, JsonVariantConst id, int code, const char* message,
                           const JsonDocument* data = nullptr) {
  JsonDocument doc;
  doc["jsonrpc"] = "2.0";
  if (id.isNull()) {
    doc["id"] = nullptr;
  } else {
    doc["id"] = id;
  }
  JsonObject error = doc["error"].to<JsonObject>();
  error["code"] = code;
  error["message"] = message;
  if (data != nullptr) {
    error["data"] = data->as<JsonVariantConst>();
  }
  return RpcResponse{http_status, serialize(doc)};
}

RpcResponse result_response(JsonVariantConst id, const JsonDocument& result) {
  JsonDocument doc;
  doc["jsonrpc"] = "2.0";
  doc["id"] = id;
  doc["result"] = result.as<JsonVariantConst>();
  return RpcResponse{200, serialize(doc)};
}

bool is_legacy_version(std::string_view version) {
  return version == kLegacyVersion || version == kLegacyVersionOlder || version == "2025-03-26";
}

void add_server_info(JsonObject target, const ServerInfo& info) {
  target["name"] = info.name;
  target["title"] = info.title;
  target["version"] = info.version;
}

void add_capabilities(JsonObject target) {
  target["tools"].to<JsonObject>()["listChanged"] = false;
}

}  // namespace

RpcResponse McpServer::handle(const RpcRequest& request) const {
  const JsonVariantConst no_id;
  if (request.caller == nullptr) {
    return error_response(500, no_id, kInvalidRequest, "internal error: no caller");
  }
  if (request.body.size() > kMaxBodyBytes) {
    return error_response(413, no_id, kInvalidRequest, "request body too large");
  }

  JsonDocument req;
  if (deserializeJson(req, request.body.data(), request.body.size()) != DeserializationError::Ok) {
    return error_response(400, no_id, kParseError, "parse error: body is not valid JSON");
  }
  if (req.is<JsonArrayConst>()) {
    return error_response(400, no_id, kInvalidRequest, "JSON-RPC batching is not supported");
  }
  if (!req.is<JsonObjectConst>() || req["jsonrpc"] != "2.0") {
    return error_response(400, no_id, kInvalidRequest, "not a JSON-RPC 2.0 message");
  }

  const JsonVariantConst id = req["id"];
  // MCP forbids null ids, so "no id or null id" means a notification.
  const bool has_id = !id.isNull();
  if (!req["method"].is<const char*>()) {
    // A JSON-RPC response sent by the client: accepted and ignored (legacy only).
    if (req["result"].is<JsonVariantConst>() || req["error"].is<JsonVariantConst>()) {
      return RpcResponse{202, {}};
    }
    return error_response(400, id, kInvalidRequest, "missing method");
  }
  const std::string method = req["method"].as<std::string>();
  const JsonVariantConst params = req["params"];
  const JsonVariantConst meta = params["_meta"];
  const bool modern = meta[kMetaVersionKey].is<const char*>() && method != "initialize";

  // ---- Revision checks -------------------------------------------------------
  if (modern) {
    const std::string version = meta[kMetaVersionKey].as<std::string>();
    if (request.protocol_version_header != version) {
      return error_response(400, id, kHeaderMismatch,
                            "MCP-Protocol-Version header is missing or does not match "
                            "_meta io.modelcontextprotocol/protocolVersion");
    }
    if (version != kModernVersion) {
      JsonDocument data;
      JsonArray supported = data["supported"].to<JsonArray>();
      supported.add(kModernVersion);
      supported.add(kLegacyVersion);
      supported.add(kLegacyVersionOlder);
      data["requested"] = version;
      return error_response(400, id, kUnsupportedProtocolVersion, "unsupported protocol version",
                            &data);
    }
    if (request.method_header != method) {
      return error_response(400, id, kHeaderMismatch,
                            "Mcp-Method header is missing or does not match the method");
    }
    if (method == "tools/call" && request.name_header != params["name"].as<std::string_view>()) {
      return error_response(400, id, kHeaderMismatch,
                            "Mcp-Name header is missing or does not match params.name");
    }
    if (!meta[kMetaCapabilitiesKey].is<JsonObjectConst>()) {
      return error_response(400, id, kInvalidParams,
                            "_meta io.modelcontextprotocol/clientCapabilities is required");
    }
  } else if (!request.protocol_version_header.empty() &&
             !is_legacy_version(request.protocol_version_header) &&
             request.protocol_version_header != kModernVersion) {
    return error_response(400, id, kInvalidRequest, "unsupported MCP-Protocol-Version header");
  }

  if (!has_id) {
    return RpcResponse{202, {}};  // notification (e.g. notifications/initialized)
  }

  // ---- Methods ---------------------------------------------------------------
  JsonDocument result;
  if (modern && method == "server/discover") {
    result["resultType"] = "complete";
    JsonArray supported = result["supportedVersions"].to<JsonArray>();
    supported.add(kModernVersion);
    supported.add(kLegacyVersion);
    supported.add(kLegacyVersionOlder);
    add_capabilities(result["capabilities"].to<JsonObject>());
    add_server_info(result["_meta"].to<JsonObject>()[kMetaServerInfoKey].to<JsonObject>(), info_);
    result["instructions"] = info_.instructions;
    result["ttlMs"] = kListTtlMs;
    result["cacheScope"] = "private";
    return result_response(id, result);
  }
  if (!modern && method == "initialize") {
    const std::string requested = params["protocolVersion"].as<std::string>();
    result["protocolVersion"] = is_legacy_version(requested) && requested != "2025-03-26"
                                    ? requested
                                    : std::string(kLegacyVersion);
    add_capabilities(result["capabilities"].to<JsonObject>());
    add_server_info(result["serverInfo"].to<JsonObject>(), info_);
    result["instructions"] = info_.instructions;
    return result_response(id, result);
  }
  if (!modern && method == "ping") {
    result.to<JsonObject>();
    return result_response(id, result);
  }
  if (method == "tools/list") {
    JsonArray list = result["tools"].to<JsonArray>();
    for (const ToolDefinition& tool : tools_) {
      if (!request.caller->can(tool.required_scope)) {
        continue;  // a token only sees the tools it may call
      }
      JsonObject item = list.add<JsonObject>();
      item["name"] = tool.name;
      item["title"] = tool.title;
      item["description"] = tool.description;
      JsonDocument schema;
      deserializeJson(schema, tool.input_schema_json);
      item["inputSchema"] = schema.as<JsonVariantConst>();
      JsonObject annotations = item["annotations"].to<JsonObject>();
      annotations["readOnlyHint"] = tool.read_only_hint;
      annotations["destructiveHint"] = false;
    }
    if (modern) {
      result["resultType"] = "complete";
      result["ttlMs"] = kListTtlMs;
      result["cacheScope"] = "private";
    }
    return result_response(id, result);
  }
  if (method == "tools/call") {
    if (!params["name"].is<const char*>()) {
      return error_response(200, id, kInvalidParams, "params.name is required");
    }
    const std::string name = params["name"].as<std::string>();
    const ToolDefinition* found = nullptr;
    for (const ToolDefinition& tool : tools_) {
      if (tool.name == name) {
        found = &tool;
      }
    }
    if (found == nullptr) {
      return error_response(200, id, kInvalidParams, "unknown tool");
    }
    const JsonVariantConst arguments = params["arguments"];
    if (!arguments.isNull() && !arguments.is<JsonObjectConst>()) {
      return error_response(200, id, kInvalidParams, "params.arguments must be an object");
    }
    ToolOutput output;
    if (!request.caller->can(found->required_scope)) {
      output.is_error = true;
      output.text =
          "Permission denied: this token is read-only. Pair this agent again and allow write "
          "access on the device.";
    } else {
      std::string arguments_json = "{}";
      if (!arguments.isNull()) {
        arguments_json.clear();
        serializeJson(arguments, arguments_json);
      }
      output = found->run(arguments_json, *request.caller);
    }
    JsonArray content = result["content"].to<JsonArray>();
    JsonObject text = content.add<JsonObject>();
    text["type"] = "text";
    text["text"] = output.text;
    result["isError"] = output.is_error;
    if (!output.structured_json.empty()) {
      JsonDocument structured;
      if (deserializeJson(structured, output.structured_json) == DeserializationError::Ok) {
        result["structuredContent"] = structured.as<JsonVariantConst>();
      }
    }
    if (modern) {
      result["resultType"] = "complete";
    }
    return result_response(id, result);
  }
  return error_response(modern ? 404 : 200, id, kMethodNotFound, "method not found");
}

}  // namespace pb::mcp
