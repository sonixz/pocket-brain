// Pocket Brain: the server on the device (HTTPS, pairing, tokens, memory), with two doors:
// /mcp and /pair for coding agents, /portal for the owner's browser (lib/pb_portal).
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
inline constexpr const char* kPortalPath = "/portal";

// "Move to the trash" in the web portal (proposed as D-049, not confirmed by the owner):
// the portal copies the note under .pocketbrain/trash/, checks the copy, then removes the
// note. Build with -DPB_PORTAL_TRASH=0 for a portal that cannot remove a note at all: the
// page then shows no such button and the route answers 501.
#ifndef PB_PORTAL_TRASH
#define PB_PORTAL_TRASH 1
#endif
inline constexpr bool kPortalTrash = PB_PORTAL_TRASH != 0;

struct ServiceStatus {
  std::size_t notesIndexed = 0;
  std::size_t notesSkipped = 0;
  std::size_t terms = 0;
  bool indexTruncated = false;
  unsigned long indexMs = 0;
  bool serverRunning = false;
  std::string pin;  // base64 SPKI SHA-256
  // SHA-256 of the certificate, 64 hexadecimal characters: what a browser shows as its
  // fingerprint, for the Web portal screen (D-041). Empty if it could not be computed.
  std::string certFingerprint;
  std::string error;
};

// The web portal as the screen shows it.
struct PortalState {
  bool codeOpen = false;         // a sign-in code is waiting to be typed
  bool signedIn = false;         // a browser holds the session
  std::uint64_t idleLeftMs = 0;  // of that session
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

  // The web portal, device side (UI thread). The portal answers only while the server runs.
  // Opens a sign-in window and returns its one-time code (8 characters, two minutes).
  std::string openPortal();
  // "Disconnect", and leaving the portal's screen: closes the sign-in window and ends
  // the browser's session.
  void closePortal();
  PortalState portalState();
  // https://<IP>:8765/portal (the address a phone can open without mDNS).
  std::string portalUrl() const;
  // The same address with the code after '#': a browser never sends that part to a server,
  // the page reads it and removes it from the address bar.
  std::string portalQrPayload(const std::string& code) const;

  // One idle timer for the whole server (D-042): fed by a key press or a tap here, by a
  // sign-in and each request of the signed-in browser, by each agent call with a valid
  // token. Traffic that proves nothing does not feed it.
  void activity();
  bool idleStopDue();
  std::uint64_t idleLeftMs();  // 0 when there is no automatic stop: ask idleStopMinutes()

  // How long the quiet time is (D-054): the owner's setting, in minutes, one of
  // pb::portal::kIdleStopChoices; 0 = no automatic stop, which is what RC5 does. It is
  // kept in NVS, read by loadSecrets() and changed only here, from the reader's screen:
  // neither door can change it. A stored value that is not a choice gives 15 minutes.
  std::uint16_t idleStopMinutes();
  // Applies at once, tells agents (MCP `instructions`) and saves. False when it could
  // not be saved: the choice then holds until this screen closes.
  bool setIdleStopMinutes(std::uint16_t minutes);

  const ServiceStatus& status() const { return status_; }
  const std::string& ip() const { return ip_; }

  struct Impl;

 private:
  std::unique_ptr<Impl> impl_;
  ServiceStatus status_;
  std::string ip_;
};

}  // namespace pocketbrain
