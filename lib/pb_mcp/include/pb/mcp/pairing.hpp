// Pocket Brain MCP: pairing an agent with a temporary code confirmed on the device.
// SPDX-License-Identifier: MIT
//
// Flow:
//   1. The owner chooses "Pair agent" on the device: start() creates a one-time
//      code valid for kPairingWindowMs and the device shows it as a QR code.
//   2. The agent sends the code with its name and wanted permissions: request().
//   3. The device shows "Allow <name> (read/write)?". The owner approves (possibly
//      downgrading to read-only) or denies.
//   4. The agent polls: poll() returns the token exactly once after approval.
// Wrong codes count as attempts; after kMaxPairingAttempts the session closes.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "pb/mcp/crypto.hpp"
#include "pb/mcp/tokens.hpp"

namespace pb::mcp {

inline constexpr std::uint64_t kPairingWindowMs = 120'000;
inline constexpr std::uint64_t kTokenPickupWindowMs = 60'000;
inline constexpr int kMaxPairingAttempts = 5;

struct PairingStart {
  std::string code;  // 8 base32 characters (40 bits), shown on the device
  std::uint64_t expires_at_ms = 0;
};

enum class PairingRequestError {
  None,
  NoSession,  // pairing was not started on the device, or it closed
  Expired,
  WrongCode,
  AlreadyRequested,  // another agent already used this session
  BadName,
  BadScopes,
};

struct PairingRequestResult {
  PairingRequestError error = PairingRequestError::None;
  std::string request_id;  // to poll with
};

enum class PairingStatus { Unknown, Pending, Approved, Denied, Expired };

struct PairingPoll {
  PairingStatus status = PairingStatus::Unknown;
  std::optional<IssuedToken> token;  // set once, on the first poll after approval
};

// What the device screen shows while a request waits for the owner.
struct PendingApproval {
  std::string client_name;
  std::uint8_t requested_scopes = kScopeRead;
};

class PairingManager {
 public:
  PairingManager(TokenStore& tokens, RandomSource& random, const Clock& clock)
      : tokens_(tokens), random_(random), clock_(clock) {}

  // Device side.
  PairingStart start();
  void cancel();
  [[nodiscard]] std::optional<PendingApproval> pending() const;
  // Grants `granted_scopes` (must be non-empty and within the requested ones).
  bool approve(std::uint8_t granted_scopes);
  bool deny();

  // Agent side.
  PairingRequestResult request(std::string_view code, std::string_view client_name,
                               std::uint8_t requested_scopes);
  PairingPoll poll(std::string_view request_id);

  [[nodiscard]] bool active() const;

 private:
  enum class State { Idle, WaitingForAgent, WaitingForOwner, Approved, Denied };
  void expire_if_needed();
  void reset();

  TokenStore& tokens_;
  RandomSource& random_;
  const Clock& clock_;

  State state_ = State::Idle;
  std::string code_;
  std::string request_id_;
  std::string client_name_;
  std::uint8_t requested_scopes_ = kScopeNone;
  std::optional<IssuedToken> issued_;
  std::uint64_t deadline_ms_ = 0;
  int attempts_ = 0;
};

std::string_view describe(PairingRequestError error) noexcept;

// The text encoded in the pairing QR code, e.g.
// "pocketbrain://pair?host=pocketbrain.local&port=8765&code=ABCDEFGH"
// `pin` is the certificate pin in URL-safe base64 without padding (empty: omitted).
std::string pairing_qr_payload(std::string_view host, std::uint16_t port, std::string_view code,
                               std::string_view pin = {});

}  // namespace pb::mcp
