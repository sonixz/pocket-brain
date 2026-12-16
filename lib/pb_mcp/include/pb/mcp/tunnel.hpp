// Pocket Brain MCP: prototype of an OpenAI Secure MCP Tunnel client (message layer).
// SPDX-License-Identifier: MIT
//
// Study prototype, Loop 002. It implements only the JSON message layer of the
// tunnel wire protocol published in github.com/openai/tunnel-client
// (docs/protocol.md and docs/openapi.json, read 2026-12-15):
//   GET  /v1/tunnels/{id}/poll      -> PolledCommandList (200) or 204
//   POST /v1/tunnels/{id}/response  <- TunnelResponsePayload + X-Tunnel-Shard-Token
// The HTTPS transport, backoff, routing hints (wrong-cluster-v1) and
// notifications streaming are NOT implemented. Nothing here opens a socket.
// Compatibility with the live service is unverified (see
// docs/secure-mcp-tunnel-study.md).
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "pb/mcp/server.hpp"

namespace pb::mcp::tunnel {

inline constexpr std::string_view kClientName = "pocket-brain-tunnel";
// The X-Tunnel-MCP-Server-Info v1 declaration: one "main" channel, no
// stateless or proc_affinity capability (the conservative choice).
inline constexpr std::string_view kServerInfoV1 = R"({"version":1,"channels":[{"name":"main"}]})";

using Headers = std::vector<std::pair<std::string, std::vector<std::string>>>;

enum class CommandType { JsonRpc, SessionTermination, Unknown };

struct Command {
  CommandType type = CommandType::Unknown;
  std::string type_name;  // raw discriminator, for logging unknown types
  std::string request_id;
  std::string shard_token;  // goes back in the X-Tunnel-Shard-Token header, never in the body
  std::string channel = "main";
  std::string jsonrpc_json;  // raw JSON-RPC message (JsonRpc only)
  Headers headers;
  std::optional<std::uint64_t> response_timeout_ms;  // absent or invalid -> fail open
};

struct PollResult {
  bool ok = false;
  std::string error;
  std::vector<Command> commands;
};

// Decodes a 200 poll body. Unknown fields are ignored (forward compatibility).
PollResult parse_poll_response(std::string_view body);

// "15s", "250ms", "2m", "0s"... -> milliseconds. nullopt if missing or invalid.
std::optional<std::uint64_t> parse_response_timeout(std::string_view value);

struct Response {
  bool send = false;        // false: post nothing (unknown command type)
  std::string shard_token;  // header value for the POST
  std::string body_json;    // TunnelResponsePayload
};

// Runs one command against the MCP server as `caller` (the principal the owner
// grants to the tunnel) and builds the response to POST.
Response handle_command(const McpServer& server, const Principal& caller, const Command& command);

// Headers for poll and response requests. The API key is passed in and never
// stored here. The wire-protocol-version header is deliberately not sent:
// "A missing header means legacy/backfill semantics" (protocol.md), which is
// the safe choice until the newer contract is fully implemented.
std::vector<std::pair<std::string, std::string>> control_plane_headers(std::string_view api_key,
                                                                       std::string_view version);

std::string poll_path(std::string_view tunnel_id, unsigned limit, unsigned timeout_ms);

}  // namespace pb::mcp::tunnel
