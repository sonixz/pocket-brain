// Pocket Brain MCP: back-off for clients that keep presenting bad credentials.
// SPDX-License-Identifier: MIT
//
// Tokens have 256 bits and pairing codes expire after 2 minutes with 5 tries,
// so guessing is already hopeless; this limit keeps a noisy or hostile client
// on the LAN from burning the device's CPU on TLS handshakes and hashing.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "pb/mcp/crypto.hpp"

namespace pb::mcp {

class AuthRateLimiter {
 public:
  static constexpr std::size_t kMaxClients = 32;     // oldest entry is evicted beyond this
  static constexpr std::uint32_t kFreeFailures = 5;  // failures allowed before any wait
  static constexpr std::uint64_t kBaseDelayMs = 1000;
  static constexpr std::uint64_t kMaxDelayMs = 5 * 60 * 1000;
  static constexpr std::uint64_t kForgetAfterMs = 15 * 60 * 1000;

  explicit AuthRateLimiter(const Clock& clock) : clock_(clock) {}

  // Milliseconds this client must still wait; 0 when it may try.
  [[nodiscard]] std::uint64_t retry_after_ms(std::string_view client) const;
  void record_failure(std::string_view client);
  void record_success(std::string_view client);
  [[nodiscard]] std::size_t tracked() const { return entries_.size(); }

 private:
  struct Entry {
    std::string client;
    std::uint32_t failures = 0;
    std::uint64_t last_ms = 0;
    std::uint64_t blocked_until_ms = 0;
  };
  Entry* find(std::string_view client);
  [[nodiscard]] const Entry* find(std::string_view client) const;

  const Clock& clock_;
  std::vector<Entry> entries_;
};

}  // namespace pb::mcp
