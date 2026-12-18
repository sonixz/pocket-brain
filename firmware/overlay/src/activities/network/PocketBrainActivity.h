// Pocket Brain screen inside CrossPoint's File Transfer menu.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "components/OptionPopup.h"

namespace pocketbrain {
class PocketBrainService;
}

enum class PocketBrainState { PREPARING, WIFI, STARTING, READY, PAIRING, AGENTS, PORTAL, ERROR };

/**
 * The agent server for coding agents, as one screen:
 * - PREPARING: loads the device identity and tokens from NVS, indexes the card;
 * - WIFI: joins Wi-Fi with CrossPoint's own Wi-Fi screen;
 * - READY: shows the HTTPS address, the certificate pin, notes, agents and
 *   the automatic stop;
 *   Confirm = pair an agent, Right = agents, Left = web portal, Back = exit;
 * - PAIRING: shows the code and a QR code (host, port, code, pin, IP); when an
 *   agent asks, shows its name and permission: Confirm = approve, Back = deny;
 * - AGENTS: paired agents; Left/Right select, Confirm twice = revoke;
 * - PORTAL: the web portal for the owner's browser, on the same server. Shows a
 *   one-time code in large type, the address, and a QR code of the address with
 *   the code after '#', and the certificate's SHA-256 fingerprint for a person
 *   to compare with the browser's (D-041); once a browser is signed in, says so and shows the time
 *   left before the idle stop. Confirm = new code, Right = disconnect, Back =
 *   READY: leaving this screen closes the code and signs the browser out (D-042).
 *
 * The server stops by itself after a quiet time in which nobody proved who
 * they are and no key was pressed (D-042): the screen then closes exactly as
 * when the owner leaves it, so Wi-Fi goes off and the reader may sleep again.
 * That time is the owner's setting (D-054): 15 minutes unless he chose 30
 * minutes, 1 hour, 2 hours or no automatic stop (what RC5 does). It is chosen
 * in the READY menu, "Automatic stop", shown on READY, and kept in NVS. A
 * browser's session ends after its own 15 quiet minutes whatever it says.
 *
 * Touch boards (the X4 Pro has no Confirm or Back key): a tap on READY opens a
 * menu (pair an agent, agents, web portal, automatic stop); a tap on PORTAL opens a menu (new
 * code, disconnect); a pending request opens an Approve/Deny popup
 * by itself; a tap on AGENTS opens the list of agents to revoke, then asks
 * again before revoking. Every choice goes through CrossPoint's OptionPopup,
 * which also answers the side keys.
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
  void renderPortal(int top);
  // The certificate's fingerprint under a one-line note; returns the next free line.
  int renderCertificate(int y, int lineCount, const std::vector<std::string>& lines);
  void renderTouchHint(StrId hint);
  void startPairing();
  void openPortal();
  void leavePortal();
  void showPortalPopup();
  // True when the screen closed because the server had been quiet for too long.
  bool checkIdleStop(bool keyPressed);
  void showMenuPopup();
  void showIdleStopPopup();
  // "15 min", "1 h", or the word for no automatic stop.
  std::string idleStopText() const;
  void showApprovalPopup();
  void showRevokePopup();
  void confirmRevoke(int index);

  PocketBrainState state = PocketBrainState::PREPARING;
  std::unique_ptr<pocketbrain::PocketBrainService> service;
  std::string pairingCode;
  unsigned long pairingUntil = 0;
  bool pendingShown = false;
  int agentIndex = 0;
  bool revokeArmed = false;
  unsigned long lastPersist = 0;
  OptionPopup popup;
  bool approvalPopupShown = false;  // one automatic popup per pending request
  // Web portal: what the screen last drew, so it is drawn again only when that changes.
  std::string portalCode;
  bool portalCodeOpen = false;
  bool portalSignedIn = false;
  unsigned portalMinutesShown = 0;
  unsigned long lastPortalPoll = 0;
  unsigned long lastIdleCheck = 0;
};
