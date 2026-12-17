// SPDX-License-Identifier: GPL-3.0-or-later
#include "PocketBrainActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <WiFi.h>
#include <esp_heap_caps.h>

#include <cstdio>
#include <string>
#include <vector>

#include "MappedInputManager.h"
#include "SilentRestart.h"
#include "WifiSelectionActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "pocketbrain/PocketBrainService.h"
#include "util/QrUtils.h"
#include "util/TaskWatchdog.h"

namespace {

// "Read notes", "Read and write notes", plus "and daily check-ins" for the habits scope.
std::string scopeText(std::uint8_t scopes) {
  std::string text = (scopes & pb::mcp::kScopeWrite) != 0 ? tr(STR_PB_READ_WRITE) : tr(STR_PB_READ_ONLY);
  if ((scopes & pb::mcp::kScopeHabits) != 0) {
    text += " ";
    text += tr(STR_PB_READ_HABITS);
  }
  return text;
}

}  // namespace

PocketBrainActivity::PocketBrainActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("PocketBrain", renderer, mappedInput) {}

PocketBrainActivity::~PocketBrainActivity() = default;

bool PocketBrainActivity::preventAutoSleep() { return service && service->status().serverRunning; }

void PocketBrainActivity::onEnter() {
  Activity::onEnter();
  service = std::make_unique<pocketbrain::PocketBrainService>();
  state = PocketBrainState::PREPARING;
  requestUpdate();
}

void PocketBrainActivity::onExit() {
  Activity::onExit();
  popup.dismiss();  // its callbacks point at this screen
  if (service) {
    service->stopServer();  // also saves the token list
  }
  service.reset();
  if (WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(false);
    delay(30);
    silentRestart();  // same clean exit as CrossPoint's Calibre screen
  }
}

void PocketBrainActivity::prepare() {
  resetTaskWatchdogIfSubscribed();
  if (!service->loadSecrets()) {
    state = PocketBrainState::ERROR;
    requestUpdate();
    return;
  }
  resetTaskWatchdogIfSubscribed();
  service->rebuildIndex();
  LOG_INF("PB", "Indexed %u notes in %lu ms", static_cast<unsigned>(service->status().notesIndexed),
          service->status().indexMs);
  if (WiFi.status() == WL_CONNECTED) {
    onWifiResult(true, WiFi.localIP().toString().c_str());
    return;
  }
  state = PocketBrainState::WIFI;
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this](const ActivityResult& result) {
                           if (result.isCancelled) {
                             onWifiResult(false, "");
                           } else {
                             onWifiResult(true, std::get<WifiResult>(result.data).ip);
                           }
                         });
}

void PocketBrainActivity::onWifiResult(bool connected, const std::string& ip) {
  if (!connected) {
    finish();
    return;
  }
  state = PocketBrainState::STARTING;
  requestUpdateAndWait();
  state = service->startServer(ip) ? PocketBrainState::READY : PocketBrainState::ERROR;
  requestUpdate();
}

void PocketBrainActivity::loop() {
  if (state == PocketBrainState::PREPARING) {
    prepare();
    return;
  }
  if (!service) {
    return;
  }
  if (millis() - lastPersist > 2000) {
    lastPersist = millis();
    service->persistIfChanged();
  }
  if (popup.isActive()) {
    popup.handleInput(mappedInput, [this] { requestUpdate(); });
    return;
  }
  const bool touch = mappedInput.hasTouch();
  int tapX = 0;
  int tapY = 0;
  const bool tapped = touch && mappedInput.wasScreenTapped(tapX, tapY);
  const bool back = mappedInput.wasPressed(MappedInputManager::Button::Back);
  const bool confirm = mappedInput.wasPressed(MappedInputManager::Button::Confirm);
  const bool left = mappedInput.wasPressed(MappedInputManager::Button::Left) ||
                    mappedInput.wasPressed(MappedInputManager::Button::Up);
  const bool right = mappedInput.wasPressed(MappedInputManager::Button::Right) ||
                     mappedInput.wasPressed(MappedInputManager::Button::Down);

  switch (state) {
    case PocketBrainState::READY:
      if (back) {
        finish();
      } else if (tapped) {
        showMenuPopup();
      } else if (confirm) {
        startPairing();
      } else if (right) {
        agentIndex = 0;
        revokeArmed = false;
        state = PocketBrainState::AGENTS;
        requestUpdate();
      }
      break;
    case PocketBrainState::PAIRING: {
      const bool pending = service->pendingApproval().has_value();
      if (!pending) {
        approvalPopupShown = false;
      }
      if (touch && pending && (!approvalPopupShown || tapped)) {
        approvalPopupShown = true;
        pendingShown = true;
        showApprovalPopup();
      } else if (pending && confirm) {
        service->approve();
        service->persistIfChanged();
        state = PocketBrainState::READY;
        requestUpdate();
      } else if (back) {
        if (pending) {
          service->deny();
        } else {
          service->cancelPairing();
        }
        state = PocketBrainState::READY;
        requestUpdate();
      } else if (pending != pendingShown) {
        pendingShown = pending;  // an agent just asked: show its name
        requestUpdate();
      } else if (!pending && static_cast<long>(millis() - pairingUntil) > 0) {
        state = PocketBrainState::READY;  // the code expired
        requestUpdate();
      }
      break;
    }
    case PocketBrainState::AGENTS: {
      const auto agents = service->tokens();
      if (back) {
        state = PocketBrainState::READY;
        requestUpdate();
      } else if (tapped && !agents.empty()) {
        showRevokePopup();
      } else if ((left || right) && !agents.empty()) {
        const int count = static_cast<int>(agents.size());
        agentIndex = (agentIndex + (right ? 1 : count - 1)) % count;
        revokeArmed = false;
        requestUpdate();
      } else if (confirm && !agents.empty()) {
        if (!revokeArmed) {
          revokeArmed = true;  // second press revokes
        } else {
          service->revoke(agents[static_cast<std::size_t>(agentIndex) % agents.size()].id);
          agentIndex = 0;
          revokeArmed = false;
        }
        requestUpdate();
      }
      break;
    }
    case PocketBrainState::ERROR:
      if (back || confirm) {
        finish();
      }
      break;
    default:
      break;
  }
}

void PocketBrainActivity::startPairing() {
  const pb::mcp::PairingStart start = service->startPairing();
  pairingCode = start.code;
  pairingUntil = millis() + pb::mcp::kPairingWindowMs;
  pendingShown = false;
  approvalPopupShown = false;
  state = PocketBrainState::PAIRING;
  requestUpdate();
}

void PocketBrainActivity::showMenuPopup() {
  const char* options[] = {tr(STR_PB_PAIR_AGENT), tr(STR_PB_AGENTS)};
  popup.show(tr(STR_POCKET_BRAIN), options, 2, 0, [this](int index) {
    if (index == 0) {
      startPairing();
    } else {
      agentIndex = 0;
      revokeArmed = false;
      state = PocketBrainState::AGENTS;
      requestUpdate();
    }
  });
  requestUpdate();
}

void PocketBrainActivity::showApprovalPopup() {
  const auto pending = service->pendingApproval();
  if (!pending) {
    return;
  }
  const std::string headline = "\"" + pending->client_name + "\"\n" + scopeText(pending->requested_scopes);
  const char* options[] = {tr(STR_PB_DENY), tr(STR_PB_APPROVE)};
  // Deny is highlighted: approving takes a deliberate tap on Approve.
  popup.show(tr(STR_PB_AGENT_ASKS), headline.c_str(), options, 2, 0, [this](int index) {
    if (!service->pendingApproval()) {
      return;  // the request expired while the popup was open
    }
    if (index == 1) {
      service->approve();
      service->persistIfChanged();
    } else {
      service->deny();
    }
    state = PocketBrainState::READY;
    requestUpdate();
  });
  requestUpdate();
}

void PocketBrainActivity::showRevokePopup() {
  const auto agents = service->tokens();
  std::vector<std::string> names;
  names.reserve(agents.size());
  for (const auto& agent : agents) {
    names.push_back(agent.client_name + " (" + scopeText(agent.scopes) + ")");
  }
  popup.show(StrId::STR_PB_REVOKE, std::move(names), 0, [this](int index) { confirmRevoke(index); });
  requestUpdate();
}

void PocketBrainActivity::confirmRevoke(int index) {
  const auto agents = service->tokens();
  if (index < 0 || static_cast<std::size_t>(index) >= agents.size()) {
    return;
  }
  const std::string id = agents[static_cast<std::size_t>(index)].id;
  const std::string headline = "\"" + agents[static_cast<std::size_t>(index)].client_name + "\"";
  const char* options[] = {tr(STR_CANCEL), tr(STR_PB_REVOKE)};
  popup.show(tr(STR_PB_CONFIRM_REVOKE_TITLE), headline.c_str(), options, 2, 0, [this, id](int choice) {
    if (choice == 1) {
      service->revoke(id);
      agentIndex = 0;
      revokeArmed = false;
    }
    requestUpdate();
  });
  requestUpdate();
}

void PocketBrainActivity::renderTouchHint(StrId hint) {
  if (!mappedInput.hasTouch()) {
    return;
  }
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int y = renderer.getScreenHeight() - metrics.buttonHintsHeight - renderer.getLineHeight(UI_12_FONT_ID) * 2;
  renderer.drawCenteredText(UI_12_FONT_ID, y, I18N.get(hint), true, EpdFontFamily::BOLD);
}

void PocketBrainActivity::renderReady(int top) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int x = metrics.contentSidePadding;
  const int line = renderer.getLineHeight(UI_12_FONT_ID) + metrics.verticalSpacing;
  const auto& st = service->status();
  char text[128];
  int y = top;
  std::snprintf(text, sizeof text, "https://%s.local:%u", pocketbrain::kHostName,
                static_cast<unsigned>(pocketbrain::kPort));
  renderer.drawText(UI_12_FONT_ID, x, y, text, true, EpdFontFamily::BOLD);
  y += line;
  std::snprintf(text, sizeof text, "IP %s", service->ip().c_str());
  renderer.drawText(UI_12_FONT_ID, x, y, text);
  y += line;
  std::snprintf(text, sizeof text, "%s %.16s...", tr(STR_PB_PIN), st.pin.c_str());
  renderer.drawText(UI_12_FONT_ID, x, y, text);
  y += line;
  std::snprintf(text, sizeof text, "%s: %u%s  (%lu ms)", tr(STR_PB_NOTES), static_cast<unsigned>(st.notesIndexed),
                st.indexTruncated ? " +" : "", st.indexMs);
  renderer.drawText(UI_12_FONT_ID, x, y, text);
  y += line;
  std::snprintf(text, sizeof text, "%s: %u", tr(STR_PB_AGENTS), static_cast<unsigned>(service->tokens().size()));
  renderer.drawText(UI_12_FONT_ID, x, y, text);
  y += line;
  // The largest internal block matters most: a TLS handshake needs about 45 KB of it.
  std::snprintf(text, sizeof text, "%s: %u KB (max %u) + PSRAM %u KB", tr(STR_PB_MEMORY),
                static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
                static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024),
                static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
  renderer.drawText(SMALL_FONT_ID, x, y, text);
}

void PocketBrainActivity::renderPairing(int top) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  const int pageHeight = renderer.getScreenHeight();
  const int x = metrics.contentSidePadding;
  const int line = renderer.getLineHeight(UI_12_FONT_ID) + metrics.verticalSpacing;
  const auto pending = service->pendingApproval();
  if (pending) {
    int y = top + line;
    renderer.drawText(UI_12_FONT_ID, x, y, tr(STR_PB_AGENT_ASKS), true, EpdFontFamily::BOLD);
    y += line;
    const std::string name = renderer.truncatedText(UI_12_FONT_ID, ("\"" + pending->client_name + "\"").c_str(),
                                                    pageWidth - 2 * x, EpdFontFamily::BOLD);
    renderer.drawText(UI_12_FONT_ID, x, y, name.c_str(), true, EpdFontFamily::BOLD);
    y += line;
    renderer.drawText(UI_12_FONT_ID, x, y, scopeText(pending->requested_scopes).c_str());
    return;
  }
  char text[64];
  std::snprintf(text, sizeof text, "%s  %s", tr(STR_PB_CODE), pairingCode.c_str());
  renderer.drawCenteredText(UI_12_FONT_ID, top, text, true, EpdFontFamily::BOLD);
  const int qrTop = top + line + metrics.verticalSpacing;
  const int hintHeight = renderer.getLineHeight(SMALL_FONT_ID) * 2 + metrics.buttonHintsHeight;
  const int side = std::min(pageWidth - 2 * x, pageHeight - qrTop - hintHeight);
  QrUtils::drawQrCode(renderer, Rect{(pageWidth - side) / 2, qrTop, side, side}, service->qrPayload(pairingCode));
  renderer.drawCenteredText(SMALL_FONT_ID, qrTop + side + metrics.verticalSpacing, tr(STR_PB_PAIR_HINT));
}

void PocketBrainActivity::renderAgents(int top) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int x = metrics.contentSidePadding;
  const int pageWidth = renderer.getScreenWidth();
  const int line = renderer.getLineHeight(UI_12_FONT_ID) + metrics.verticalSpacing;
  const auto agents = service->tokens();
  if (agents.empty()) {
    renderer.drawText(UI_12_FONT_ID, x, top, tr(STR_PB_NO_AGENTS));
    return;
  }
  int y = top;
  for (std::size_t i = 0; i < agents.size(); ++i) {
    const bool selected = static_cast<int>(i) == agentIndex;
    std::string row = std::string(selected ? "> " : "  ") + agents[i].client_name + " (" +
                      scopeText(agents[i].scopes) + ")";
    row = renderer.truncatedText(UI_12_FONT_ID, row.c_str(), pageWidth - 2 * x, EpdFontFamily::REGULAR);
    renderer.drawText(UI_12_FONT_ID, x, y, row.c_str(), true, selected ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
    y += line;
  }
  if (revokeArmed) {
    renderer.drawText(UI_12_FONT_ID, x, y + line, tr(STR_PB_CONFIRM_REVOKE), true, EpdFontFamily::BOLD);
  }
}

void PocketBrainActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  const int pageHeight = renderer.getScreenHeight();
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, tr(STR_POCKET_BRAIN));
  const int top = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing * 3;
  const int middle = (pageHeight - renderer.getLineHeight(UI_12_FONT_ID)) / 2;
  const char* back = tr(STR_BACK);
  const char* confirm = "";
  const char* previous = "";
  const char* next = "";

  switch (state) {
    case PocketBrainState::PREPARING:
    case PocketBrainState::WIFI:
      renderer.drawCenteredText(UI_12_FONT_ID, middle, tr(STR_PB_INDEXING));
      break;
    case PocketBrainState::STARTING:
      renderer.drawCenteredText(UI_12_FONT_ID, middle, tr(STR_PB_STARTING));
      break;
    case PocketBrainState::READY:
      renderReady(top);
      renderTouchHint(StrId::STR_PB_TAP_MENU);
      confirm = tr(STR_PB_PAIR);
      next = tr(STR_PB_AGENTS);
      break;
    case PocketBrainState::PAIRING:
      renderPairing(top);
      if (service->pendingApproval()) {
        back = tr(STR_PB_DENY);
        confirm = tr(STR_PB_APPROVE);
      }
      break;
    case PocketBrainState::AGENTS:
      renderAgents(top);
      if (!service->tokens().empty()) {
        renderTouchHint(StrId::STR_PB_TAP_REVOKE);
      }
      confirm = tr(STR_PB_REVOKE);
      previous = "<";
      next = ">";
      break;
    case PocketBrainState::ERROR: {
      renderer.drawCenteredText(UI_12_FONT_ID, middle, tr(STR_CONNECTION_FAILED), true, EpdFontFamily::BOLD);
      if (service && !service->status().error.empty()) {
        renderer.drawCenteredText(SMALL_FONT_ID, middle + renderer.getLineHeight(UI_12_FONT_ID) * 2,
                                  service->status().error.c_str());
      }
      break;
    }
  }
  if (popup.processRender(renderer, mappedInput)) {
    return;  // the popup draws its own hints and refreshes the panel
  }
  const auto labels = mappedInput.mapLabels(back, confirm, previous, next);
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
