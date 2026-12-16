// SPDX-License-Identifier: GPL-3.0-or-later
#include "PocketCheckInActivity.h"

#include <GfxRenderer.h>
#include <HalClock.h>
#include <I18n.h>
#include <Logging.h>

#include <array>
#include <ctime>
#include <string>

#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "pocketbrain/HalNoteStore.h"

namespace {

// Same order as pb::memory::kGaugeKeys.
constexpr std::array<StrId, pb::memory::kGaugeCount> kGaugeLabels = {
    StrId::STR_PB_GAUGE_ENERGY, StrId::STR_PB_GAUGE_RECOVERY, StrId::STR_PB_GAUGE_MOOD,
    StrId::STR_PB_GAUGE_COMFORT, StrId::STR_PB_GAUGE_MOTIVATION};

// "Skip", then "1" to "10": the option index is the value, 0 = skipped.
constexpr int kOptionCount = 1 + pb::memory::kGaugeMax;

}  // namespace

PocketCheckInActivity::PocketCheckInActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("PocketCheckIn", renderer, mappedInput) {}

void PocketCheckInActivity::onEnter() {
  Activity::onEnter();
  struct tm now {};
  if (!halClock.localTime(now)) {
    now = {};
  }
  checkin.when = pb::memory::LocalStamp{now.tm_year + 1900, now.tm_mon + 1, now.tm_mday, now.tm_hour, now.tm_min};
  if (!pb::memory::valid_stamp(checkin.when)) {
    // A note filed under a wrong date would mislead every trend: refuse instead.
    state = CheckInState::ERROR;
    errorText = StrId::STR_PB_CLOCK_NOT_SET;
  } else {
    ask(0);
  }
  requestUpdate();
}

void PocketCheckInActivity::onExit() {
  popup.dismiss();
  Activity::onExit();
}

void PocketCheckInActivity::ask(std::size_t gauge) {
  current = gauge;
  answered = false;
  std::array<std::string, kOptionCount> labels;
  std::array<const char*, kOptionCount> options{};
  labels[0] = tr(STR_PB_SKIP);
  for (int i = 1; i < kOptionCount; ++i) {
    labels[static_cast<std::size_t>(i)] = std::to_string(i);
  }
  for (std::size_t i = 0; i < labels.size(); ++i) {
    options[i] = labels[i].c_str();
  }
  // show() copies the strings, so the arrays above may go out of scope.
  popup.show(I18N.get(kGaugeLabels[gauge]), tr(STR_PB_SCALE_HINT), options.data(), kOptionCount, 0, [this](int index) {
    answered = true;
    if (index > 0) {
      checkin.gauges[current] = static_cast<std::uint8_t>(index);
    }
    if (current + 1 < pb::memory::kGaugeCount) {
      ask(current + 1);
    } else {
      save();
    }
  });
}

void PocketCheckInActivity::save() {
  pocketbrain::HalNoteStore store;
  const pb::mcp::CaptureResult result = pb::memory::save_checkin(store, checkin);
  if (result.ok) {
    savedPath = result.path;
    state = CheckInState::SAVED;
    LOG_INF("PB", "Check-in saved");  // values are personal: never logged
  } else {
    state = CheckInState::ERROR;
    errorText = StrId::STR_PB_SAVE_FAILED;
    LOG_ERR("PB", "Check-in not saved: %s", result.error.c_str());
  }
}

void PocketCheckInActivity::loop() {
  if (state == CheckInState::ASKING) {
    if (popup.isActive()) {
      popup.handleInput(mappedInput, [this] { requestUpdate(); });
    }
    if (!popup.isActive() && state == CheckInState::ASKING && !answered) {
      finish();  // Back or a tap outside the dialog: leave, nothing saved
    }
    return;
  }
  int tapX = 0;
  int tapY = 0;
  const bool tapped = mappedInput.hasTouch() && mappedInput.wasScreenTapped(tapX, tapY);
  if (tapped || mappedInput.wasPressed(MappedInputManager::Button::Back) ||
      mappedInput.wasPressed(MappedInputManager::Button::Confirm)) {
    finish();
  }
}

void PocketCheckInActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  const int x = metrics.contentSidePadding;
  const int line = renderer.getLineHeight(UI_12_FONT_ID) + metrics.verticalSpacing;
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, tr(STR_PB_CHECKIN));
  int y = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing * 3;

  if (state == CheckInState::ERROR) {
    renderer.drawCenteredText(UI_12_FONT_ID, renderer.getScreenHeight() / 2, I18N.get(errorText), true,
                              EpdFontFamily::BOLD);
  } else {
    // While asking, the answers so far stay visible under the popup.
    if (state == CheckInState::SAVED) {
      renderer.drawText(UI_12_FONT_ID, x, y, tr(STR_PB_CHECKIN_SAVED), true, EpdFontFamily::BOLD);
      y += line;
    }
    for (std::size_t i = 0; i < pb::memory::kGaugeCount; ++i) {
      const auto& value = checkin.gauges[i];
      const std::string row = std::string(I18N.get(kGaugeLabels[i])) + ": " +
                              (value ? std::to_string(*value) + "/10" : std::string("-"));
      renderer.drawText(UI_12_FONT_ID, x, y, row.c_str());
      y += line;
    }
    if (state == CheckInState::SAVED) {
      const pb::memory::Readiness r = pb::memory::readiness(checkin);
      const std::string row = std::string(tr(STR_PB_READINESS)) + ": " +
                              (r.score ? std::to_string(*r.score) + "/100" : std::string(tr(STR_PB_NOT_ENOUGH)));
      y += metrics.verticalSpacing;
      renderer.drawText(UI_12_FONT_ID, x, y, row.c_str(), true, EpdFontFamily::BOLD);
      y += line;
      renderer.drawText(SMALL_FONT_ID, x, y, savedPath.c_str());
    }
  }
  if (state != CheckInState::ASKING && mappedInput.hasTouch()) {
    const int hintY =
        renderer.getScreenHeight() - metrics.buttonHintsHeight - renderer.getLineHeight(UI_12_FONT_ID) * 2;
    renderer.drawCenteredText(UI_12_FONT_ID, hintY, tr(STR_PB_TAP_TO_LEAVE), true, EpdFontFamily::BOLD);
  }
  if (popup.processRender(renderer, mappedInput)) {
    return;  // the popup draws its own hints and refreshes the panel
  }
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
