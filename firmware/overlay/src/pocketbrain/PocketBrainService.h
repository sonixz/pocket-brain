// Pocket Brain: the agent server on the device (HTTPS, pairing, tokens, memory).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include <pb/mcp/pairing.hpp>
#include <pb/mcp/tokens.hpp>
#include <pb/memory/engine.hpp>

namespace pocketbrain {

inline constexpr std::uint16_t kPort = 8765;
inline constexpr const char* kHostName = "pocketbrain";  // mDNS: pocketbrain.local

struct ServiceStatus {
  std::size_t notesIndexed = 0;
  std::size_t notesSkipped = 0;
  std::size_t terms = 0;
  bool indexTruncated = false;
  unsigned long indexMs = 0;
  bool serverRunning = false;
  std::string pin;  // base64 SPKI SHA-256
  std::string error;
};

// One instance, created by PocketBrainActivity and destroyed when it exits.
// The HTTPS server runs in its own task: every access to shared state goes
// through `lock()`.
class PocketBrainService {
 public:
  PocketBrainService();
  ~PocketBrainService();
  PocketBrainService(const PocketBrainService&) = delete;
  PocketBrainService& operator=(const PocketBrainService&) = delete;

  // Loads (or creates) the identity and the tokens from NVS. Slow the first
  // time (key generation, about a second).
  bool loadSecrets();
  // Rebuilds the note index from the microSD card.
  void rebuildIndex();
  // Starts HTTPS on kPort and mDNS. `ip` is shown in the QR payload.
  bool startServer(const std::string& ip);
  void stopServer();

  // Device-side actions (UI thread).
  pb::mcp::PairingStart startPairing();
  void cancelPairing();
  std::optional<pb::mcp::PendingApproval> pendingApproval();
  bool approve();
  bool deny();
  bool pairingActive();
  std::vector<pb::mcp::TokenRecord> tokens();
  bool revoke(const std::string& tokenId);
  std::string qrPayload(const std::string& code) const;
  // Saves the token list to NVS when it changed (call from the UI loop).
  void persistIfChanged();

  const ServiceStatus& status() const { return status_; }
  const std::string& ip() const { return ip_; }

  struct Impl;

 private:
  std::unique_ptr<Impl> impl_;
  ServiceStatus status_;
  std::string ip_;
};

}  // namespace pocketbrain
