// SPDX-License-Identifier: GPL-3.0-or-later
#include "PocketBrainActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <esp_heap_caps.h>
#include <esp_random.h>

#include <cstdio>
#include <pb/memory/engine.hpp>

#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "pocketbrain/HalNoteStore.h"
#include "util/TaskWatchdog.h"

namespace {

class EspRandom final : public pb::mcp::RandomSource {
 public:
  void fill(std::uint8_t* out, std::size_t size) override { esp_fill_random(out, size); }
};

pocketbrain::HalNoteStore& noteStore() {
  static pocketbrain::HalNoteStore store;
  return store;
}

EspRandom& randomSource() {
  static EspRandom random;
  return random;
}

}  // namespace

PocketBrainActivity::PocketBrainActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("PocketBrain", renderer, mappedInput) {}

PocketBrainActivity::~PocketBrainActivity() = default;

void PocketBrainActivity::onEnter() {
  Activity::onEnter();
  engine = std::make_unique<pb::memory::MemoryEngine>(noteStore(), randomSource());
  state = PocketBrainState::INDEXING;
  requestUpdate();
}

void PocketBrainActivity::onExit() {
  Activity::onExit();
  engine.reset();  // frees the index (PSRAM)
}

void PocketBrainActivity::rebuild() {
  const unsigned long started = millis();
  const pb::memory::RebuildReport report = engine->rebuild();
  indexMs = millis() - started;
  indexed = report.indexed;
  skipped = report.skipped;
  truncated = report.truncated;
  terms = engine->stats().terms;
  LOG_INF("PB", "Indexed %u notes (%u skipped) in %lu ms", static_cast<unsigned>(indexed),
          static_cast<unsigned>(skipped), indexMs);
  state = PocketBrainState::READY;
  requestUpdate();
}

void PocketBrainActivity::loop() {
  if (state == PocketBrainState::INDEXING) {
    resetTaskWatchdogIfSubscribed();
    rebuild();
    return;
  }
  if (mappedInput.wasPressed(MappedInputManager::Button::Back)) {
    finish();
    return;
  }
  if (mappedInput.wasPressed(MappedInputManager::Button::Confirm)) {
    state = PocketBrainState::INDEXING;
    requestUpdate();
  }
}

void PocketBrainActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  const int pageHeight = renderer.getScreenHeight();
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, tr(STR_POCKET_BRAIN));

  const int line = renderer.getLineHeight(UI_12_FONT_ID) + metrics.verticalSpacing;
  if (state == PocketBrainState::INDEXING) {
    renderer.drawCenteredText(UI_12_FONT_ID, (pageHeight - line) / 2, tr(STR_PB_INDEXING));
  } else {
    char text[96];
    int y = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing * 3;
    const int x = metrics.contentSidePadding;
    std::snprintf(text, sizeof text, "%s: %u%s", tr(STR_PB_NOTES), static_cast<unsigned>(indexed),
                  truncated ? " +" : "");
    renderer.drawText(UI_12_FONT_ID, x, y, text, true, EpdFontFamily::BOLD);
    y += line;
    std::snprintf(text, sizeof text, "%s: %u", tr(STR_PB_SKIPPED), static_cast<unsigned>(skipped));
    renderer.drawText(UI_12_FONT_ID, x, y, text);
    y += line;
    std::snprintf(text, sizeof text, "%s: %u  (%lu ms)", tr(STR_PB_TERMS), static_cast<unsigned>(terms), indexMs);
    renderer.drawText(UI_12_FONT_ID, x, y, text);
    y += line;
    std::snprintf(text, sizeof text, "%s: %u KB + PSRAM %u KB", tr(STR_PB_MEMORY),
                  static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
                  static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
    renderer.drawText(UI_12_FONT_ID, x, y, text);
    y += line * 2;
    const std::string off = renderer.truncatedText(SMALL_FONT_ID, tr(STR_PB_SERVER_OFF),
                                                   pageWidth - metrics.contentSidePadding * 2, EpdFontFamily::REGULAR);
    renderer.drawText(SMALL_FONT_ID, x, y, off.c_str());
  }

  const auto labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_PB_REINDEX), "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
