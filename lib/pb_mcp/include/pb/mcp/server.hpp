// Pocket Brain MCP: JSON-RPC handling for the Streamable HTTP transport.
// SPDX-License-Identifier: MIT
//
// Two protocol revisions are served (sources: modelcontextprotocol.io/specification):
//  - 2026-07-28, stateless: every request carries
//    _meta["io.modelcontextprotocol/protocolVersion"], the MCP-Protocol-Version,
//    Mcp-Method (and Mcp-Name for tools/call) headers must match the body,
//    server/discover replaces initialize, ping is removed.
//  - 2025-11-25 (and 2025-06-18), legacy: initialize, notifications/initialized
//    and ping. No session id is issued (the spec makes it optional).
// The transport (HTTP server, Wi-Fi, tunnel) is not part of this class.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "pb/mcp/tokens.hpp"

namespace pb::mcp {

inline constexpr std::string_view kModernVersion = "2026-07-28";
inline constexpr std::string_view kLegacyVersion = "2025-11-25";
inline constexpr std::string_view kLegacyVersionOlder = "2025-06-18";

// Result of a tool, independent of JSON: the server builds content and
// structuredContent from it.
struct ToolOutput {
  bool is_error = false;
  std::string text;             // human/model readable text content
  std::string structured_json;  // optional JSON object for structuredContent ("" = none)
};

struct ToolDefinition {
  std::string name;
  std::string title;
  std::string description;
  std::string input_schema_json;  // JSON Schema object
  Scope required_scope = kScopeRead;
  bool read_only_hint = true;
  // Called with the JSON text of params.arguments ("{}" when absent).
  std::function<ToolOutput(std::string_view arguments_json, const Principal& caller)> run;
};

struct ServerInfo {
  std::string name = "pocket-brain";
  std::string title = "Pocket Brain";
  std::string version = "0.7.0";
  std::string instructions =
      "Pocket Brain is a local-first notebook on an e-ink reader. Notes are Markdown files in "
      "PARA folders (Inbox, Projects, Areas, Resources, Archives). Tools that change notes need "
      "a token with write permission, granted on the device.";
};

// The HTTP layer extracts these from the request.
struct RpcRequest {
  std::string_view body;
  std::string_view protocol_version_header;  // MCP-Protocol-Version ("" if absent)
  std::string_view method_header;            // Mcp-Method
  std::string_view name_header;              // Mcp-Name
  const Principal* caller = nullptr;         // authenticated principal (required)
};

struct RpcResponse {
  int http_status = 200;  // 202 with an empty body for accepted notifications
  std::string body;       // JSON, or empty
};

class McpServer {
 public:
  explicit McpServer(ServerInfo info) : info_(std::move(info)) {}

  void add_tool(ToolDefinition tool) { tools_.push_back(std::move(tool)); }
  [[nodiscard]] const std::vector<ToolDefinition>& tools() const noexcept { return tools_; }
  // The text sent as `instructions`. The device completes the default with what it
  // knows only when it runs, such as when its server stops by itself.
  void set_instructions(std::string text) { info_.instructions = std::move(text); }
  [[nodiscard]] const ServerInfo& info() const noexcept { return info_; }

  RpcResponse handle(const RpcRequest& request) const;

  static constexpr std::uint32_t kListTtlMs = 60'000;
  static constexpr std::size_t kMaxBodyBytes = 64 * 1024;

 private:
  ServerInfo info_;
  std::vector<ToolDefinition> tools_;
};

// JSON-RPC and MCP error codes used here.
inline constexpr int kParseError = -32700;
inline constexpr int kInvalidRequest = -32600;
inline constexpr int kMethodNotFound = -32601;
inline constexpr int kInvalidParams = -32602;
inline constexpr int kHeaderMismatch = -32020;
inline constexpr int kUnsupportedProtocolVersion = -32022;

}  // namespace pb::mcp
