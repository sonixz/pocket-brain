// SPDX-License-Identifier: GPL-3.0-or-later
#include "PocketCheckInActivity.h"

#include <Arduino.h>
#include <GfxRenderer.h>
#include <HalClock.h>
#include <I18n.h>
#include <Logging.h>
#include <pb/memory/habits.hpp>
#include <pb/ui/canvas.hpp>

#include <ctime>
#include <optional>
#include <utility>

#include "MappedInputManager.h"
#include "activities/RenderLock.h"
#include "fontIds.h"
#include "pocketbrain/HalNoteStore.h"

namespace {

// The clock is only read this often: the screens change with the minute.
constexpr unsigned long kClockCheckMs = 5000;

pocketbrain::HalNoteStore& cardStore() {
  static pocketbrain::HalNoteStore store;
  return store;
}

pocketbrain::HalNoteReplacer& cardWriter() {
  static pocketbrain::HalNoteReplacer writer;
  return writer;
}

// pb::ui draws on a 480 x 800 page with the reader's interface fonts.
class ReaderCanvas final : public pb::ui::Canvas {
 public:
  explicit ReaderCanvas(GfxRenderer& target) : gfx(target) {}

  void fill_rect(int x, int y, int w, int h, pb::ui::Shade shade) override {
    switch (shade) {
      case pb::ui::Shade::Black:
        gfx.fillRect(x, y, w, h, true);
        break;
      case pb::ui::Shade::White:
        gfx.fillRect(x, y, w, h, false);
        break;
      case pb::ui::Shade::Light:
        gfx.fillRectDither(x, y, w, h, Color::LightGray);
        break;
      case pb::ui::Shade::Dark:
        gfx.fillRectDither(x, y, w, h, Color::DarkGray);
        break;
    }
  }

  void fill_round_rect(int x, int y, int w, int h, int radius, pb::ui::Shade shade) override {
    gfx.fillRoundedRect(x, y, w, h, radius, color(shade));
  }

  void frame(int x, int y, int w, int h, int radius, int line_width) override {
    if (radius > 0) {
      gfx.drawRoundedRect(x, y, w, h, line_width, radius, true);
    } else {
      gfx.drawRect(x, y, w, h, line_width, true);
    }
  }

  void fill_polygon(const int* xs, const int* ys, int count, pb::ui::Shade shade) override {
    gfx.fillPolygon(xs, ys, count, shade != pb::ui::Shade::White);
  }

  void text(pb::ui::Font font, int x, int y, const char* utf8, pb::ui::Shade shade) override {
    const int id = fontId(font);
    // The screens place text by its baseline. The reader places it by the top of the
    // font's own line, which is not the same height in every font.
    const int top = y + pb::ui::font_box(font).ascent - gfx.getFontAscenderSize(id);
    gfx.drawText(id, x, top, utf8, shade != pb::ui::Shade::White, style(font));
  }

  int text_width(pb::ui::Font font, const char* utf8) override {
    return gfx.getTextWidth(fontId(font), utf8, style(font));
  }

 private:
  static int fontId(pb::ui::Font font) {
    switch (font) {
      case pb::ui::Font::S:
        return SMALL_FONT_ID;
      case pb::ui::Font::M:
      case pb::ui::Font::Mb:
        return UI_10_FONT_ID;
      case pb::ui::Font::L:
      case pb::ui::Font::Lb:
        return UI_12_FONT_ID;
      case pb::ui::Font::XL:
        break;
    }
    return NOTOSANS_18_FONT_ID;
  }

  static EpdFontFamily::Style style(pb::ui::Font font) {
    const bool bold = font == pb::ui::Font::Mb || font == pb::ui::Font::Lb || font == pb::ui::Font::XL;
    return bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  }

  static Color color(pb::ui::Shade shade) {
    switch (shade) {
      case pb::ui::Shade::White:
        return Color::White;
      case pb::ui::Shade::Light:
        return Color::LightGray;
      case pb::ui::Shade::Dark:
        return Color::DarkGray;
      case pb::ui::Shade::Black:
        break;
    }
    return Color::Black;
  }

  GfxRenderer& gfx;
};

// Nothing is dated with a clock that was never set: the screens then say so.
std::optional<pb::memory::LocalStamp> localNow() {
  struct tm local {};
  if (!halClock.localTime(local)) {
    return std::nullopt;
  }
  const pb::memory::LocalStamp stamp{local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour,
                                     local.tm_min};
  return pb::memory::valid_stamp(stamp) ? std::optional<pb::memory::LocalStamp>(stamp) : std::nullopt;
}

pb::ui::Lang language() { return I18N.getLanguage() == Language::FR ? pb::ui::Lang::Fr : pb::ui::Lang::En; }

}  // namespace

PocketCheckInActivity::PocketCheckInActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("PocketHabit", renderer, mappedInput) {}

PocketCheckInActivity::~PocketCheckInActivity() = default;

void PocketCheckInActivity::onEnter() {
  Activity::onEnter();
  lastMinute = -1;
  requestUpdate();  // the loading page, while loop() reads the card
}

void PocketCheckInActivity::onExit() {
  // The manager holds the render lock here: nothing is drawing.
  app.reset();
  Activity::onExit();
}

void PocketCheckInActivity::loop() {
  if (!app) {
    // Read the card on this task, which has the large stack, with no lock held: the loading
    // page is being painted meanwhile. Then hand the screens over.
    const std::optional<pb::memory::LocalStamp> stamp = localNow();
    if (stamp) {
      // A power cut between two steps of a rewrite leaves the new note under its temporary name.
      cardWriter().recover(pb::memory::day_note_path(*stamp));
    }
    auto fresh = std::make_unique<pb::ui::HabitApp>(cardStore(), cardWriter());
    fresh->set_language(language());
    fresh->open(stamp);
    {
      RenderLock lock;
      app = std::move(fresh);
    }
    lastMinute = stamp ? stamp->minute : -1;
    lastClockCheck = millis();
    LOG_INF("PB", "Pocket Habit opened");  // entries are personal: never logged
    requestUpdate();
    return;
  }

  bool redraw = false;
  bool leave = false;
  int tapX = 0;
  int tapY = 0;
  const bool back = mappedInput.wasPressed(MappedInputManager::Button::Back);
  const bool tapped = !back && mappedInput.hasTouch() && mappedInput.wasScreenTapped(tapX, tapY);
  if (back || tapped) {
    // An entry is written to the card inside this call: the page is drawn after it is saved.
    RenderLock lock;
    const std::optional<pb::memory::LocalStamp> stamp = localNow();
    redraw = back ? app->back(stamp) : app->tap(tapX, tapY, stamp);
    leave = app->wants_close();
    lastMinute = stamp ? stamp->minute : lastMinute;
  } else if (millis() - lastClockCheck >= kClockCheckMs) {
    lastClockCheck = millis();
    const std::optional<pb::memory::LocalStamp> stamp = localNow();
    if (stamp && stamp->minute != lastMinute) {
      lastMinute = stamp->minute;
      RenderLock lock;
      redraw = app->tick(stamp);  // a running session shows its minutes
    }
  }
  if (leave) {
    finish();
    return;
  }
  if (redraw) {
    requestUpdate();
  }
}

void PocketCheckInActivity::render(RenderLock&&) {
  renderer.clearScreen();
  ReaderCanvas canvas(renderer);
  if (app) {
    app->draw(canvas);
  } else {
    pb::ui::HabitApp::draw_loading(canvas, language());
  }
  renderer.displayBuffer();
}
