// Pocket Brain screen inside CrossPoint's File Transfer menu.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <string>

#include "activities/Activity.h"

namespace pocketbrain {
class PocketBrainService;
}

enum class PocketBrainState { PREPARING, WIFI, STARTING, READY, PAIRING, AGENTS, ERROR };

/**
 * The agent server for coding agents, as one screen:
 * - PREPARING: loads the device identity and tokens from NVS, indexes the card;
 * - WIFI: joins Wi-Fi with CrossPoint's own Wi-Fi screen;
 * - READY: shows the HTTPS address, the certificate pin, notes and agents;
 *   Confirm = pair an agent, Right = agents, Back = exit;
 * - PAIRING: shows the code and a QR code (host, port, code, pin, IP); when an
 *   agent asks, shows its name and permission: Confirm = approve, Back = deny;
 * - AGENTS: paired agents; Left/Right select, Confirm twice = revoke.
 *
 * CrossPoint's own file-transfer web server (plain HTTP, no authentication) is
 * never started from here, so it is off while the agent server runs.
 */
class PocketBrainActivity final : public Activity {
 public:
  explicit PocketBrainActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  ~PocketBrainActivity() override;
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool skipLoopDelay() override { return state == PocketBrainState::PAIRING; }
  bool preventAutoSleep() override;

 private:
  void prepare();
  void onWifiResult(bool connected, const std::string& ip);
  void renderReady(int top);
  void renderPairing(int top);
  void renderAgents(int top);

  PocketBrainState state = PocketBrainState::PREPARING;
  std::unique_ptr<pocketbrain::PocketBrainService> service;
  std::string pairingCode;
  unsigned long pairingUntil = 0;
  bool pendingShown = false;
  int agentIndex = 0;
  bool revokeArmed = false;
  unsigned long lastPersist = 0;
};
