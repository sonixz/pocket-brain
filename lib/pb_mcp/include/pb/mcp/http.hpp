// Pocket Brain MCP: HTTP routing, authentication and pairing endpoints.
// SPDX-License-Identifier: MIT
//
// This layer takes a parsed HTTP request and returns a response. It does not
// own sockets: the host simulator (tools/pbsim) and, later, the firmware's
// web server feed it. Routes:
//   POST /mcp                      MCP Streamable HTTP endpoint (Bearer token)
//   GET|DELETE /mcp                405 (no server-initiated stream)
//   POST /pair                     agent sends the pairing code shown on the device
//   GET  /pair/<request_id>        agent polls for the owner's answer and its token
//   GET  /.well-known/pocket-brain discovery document (no secrets)
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "pb/mcp/pairing.hpp"
#include "pb/mcp/rate_limit.hpp"
#include "pb/mcp/server.hpp"
#include "pb/mcp/tokens.hpp"

namespace pb::mcp {

struct HttpRequest {
  std::string method;                                        // "GET", "POST"...
  std::string path;                                          // without the query string
  std::vector<std::pair<std::string, std::string>> headers;  // names in lowercase
  std::string body;
  std::string client;  // peer address, for the failed-authentication back-off

  // First value of a header (name in lowercase), or "".
  [[nodiscard]] std::string_view header(std::string_view lowercase_name) const;
};

struct HttpResponse {
  int status = 200;
  std::vector<std::pair<std::string, std::string>> headers;
  std::string body;

  [[nodiscard]] std::string_view header(std::string_view name) const;
};

struct DeviceConfig {
  std::string device_name = "Pocket Brain";
  std::string host = "pocketbrain.local";  // mDNS name the agent should use
  std::uint16_t port = 8765;
  // Browser origins allowed to call the device. Agents do not send Origin;
  // browsers do, and an unknown Origin is refused (DNS rebinding protection).
  std::vector<std::string> allowed_origins;
  // Base64 SHA-256 of the TLS certificate's public key; announced in discovery
  // and the pairing QR code so agents can pin it. Empty = no TLS (tests only).
  std::string tls_pin;
};

class HttpService {
 public:
  HttpService(McpServer& server, TokenStore& tokens, PairingManager& pairing, DeviceConfig config)
      : server_(server), tokens_(tokens), pairing_(pairing), config_(std::move(config)) {}

  HttpResponse handle(const HttpRequest& request);
  // Optional: back off clients that present bad tokens or pairing codes.
  void set_rate_limiter(AuthRateLimiter* limiter) { limiter_ = limiter; }

  static constexpr std::size_t kMaxBodyBytes = 64 * 1024;

 private:
  HttpResponse handle_mcp(const HttpRequest& request);
  HttpResponse handle_pair_request(const HttpRequest& request);
  HttpResponse handle_pair_poll(std::string_view request_id);
  HttpResponse discovery() const;

  McpServer& server_;
  TokenStore& tokens_;
  PairingManager& pairing_;
  DeviceConfig config_;
  AuthRateLimiter* limiter_ = nullptr;
};

// mDNS advertisement the firmware should publish (design; see docs).
struct MdnsService {
  std::string hostname;  // "pocketbrain" -> pocketbrain.local
  std::string service = "_pocketbrain";
  std::string protocol = "_tcp";
  std::uint16_t port = 8765;
  std::vector<std::pair<std::string, std::string>> txt;
};
MdnsService make_mdns_service(const DeviceConfig& config);

}  // namespace pb::mcp
