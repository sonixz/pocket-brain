// Pocket Brain MCP: individual, revocable bearer tokens with permissions.
// SPDX-License-Identifier: MIT
//
// Each paired agent gets its own token. Only the SHA-256 of a token is kept;
// the token itself is shown once, at pairing, and never stored or logged.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "pb/mcp/crypto.hpp"

namespace pb::mcp {

// Permission bits. Read is the default; Write must be granted on the device.
// Habits covers the daily check-ins under Areas/Habits/ (health data, D-029):
// read alone does not show them.
enum Scope : std::uint8_t {
  kScopeNone = 0,
  kScopeRead = 1U << 0,
  kScopeWrite = 1U << 1,
  kScopeHabits = 1U << 2,
};
inline constexpr std::uint8_t kAllScopes = kScopeRead | kScopeWrite | kScopeHabits;

std::string scopes_to_string(std::uint8_t scopes);  // e.g. "read write"
// Parses "read", "write", "habits" items; unknown words are rejected (nullopt).
std::optional<std::uint8_t> scopes_from_words(const std::vector<std::string_view>& words);

inline constexpr std::size_t kMaxTokens = 16;
inline constexpr std::size_t kMaxClientNameBytes = 48;
inline constexpr std::string_view kTokenPrefix = "pbt_";

struct TokenRecord {
  std::string id;           // public handle, e.g. "tk_ABCDEFGH" (safe to show and log)
  std::string client_name;  // what the agent called itself at pairing
  std::uint8_t scopes = kScopeRead;
  std::string hash_hex;  // SHA-256 of the token, lowercase hex
  std::uint64_t created_ms = 0;
  std::uint64_t last_used_ms = 0;
};

struct Principal {
  std::string token_id;
  std::string client_name;
  std::uint8_t scopes = kScopeNone;

  [[nodiscard]] bool can(Scope scope) const noexcept { return (scopes & scope) != 0; }
};

struct IssuedToken {
  std::string token;  // plaintext, give to the agent once and forget
  TokenRecord record;
};

class TokenStore {
 public:
  TokenStore(RandomSource& random, const Clock& clock) : random_(random), clock_(clock) {}

  // Creates a token. Fails (nullopt) when the store is full or the name is empty.
  std::optional<IssuedToken> issue(std::string_view client_name, std::uint8_t scopes);

  // Checks a bearer token; on success updates last_used_ms.
  std::optional<Principal> authenticate(std::string_view bearer_token);

  bool revoke(std::string_view token_id);
  [[nodiscard]] const std::vector<TokenRecord>& list() const noexcept { return records_; }

  // Persistence: JSON with hashes only. from_json replaces the content;
  // returns false (and keeps the store empty) on malformed input.
  [[nodiscard]] std::string to_json() const;
  bool from_json(std::string_view json);

 private:
  RandomSource& random_;
  const Clock& clock_;
  std::vector<TokenRecord> records_;
};

// Sanitises a client-supplied name for display: printable ASCII, trimmed,
// at most kMaxClientNameBytes. Returns an empty string if nothing is left.
std::string sanitize_client_name(std::string_view name);

}  // namespace pb::mcp
