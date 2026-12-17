// Pocket Habit on the device (D-029, D-032): the life dashboard.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <pb/ui/habit_app.hpp>

#include <memory>

#include "activities/Activity.h"

/**
 * Hosts the Pocket Habit screens of lib/pb_ui: the Today page with its tiles,
 * the morning and evening routines, the quick check-in, timed sessions and the
 * trends. This class only connects them to the reader: it draws through the
 * renderer, passes taps and Back, and gives the time. Everything shown and
 * everything saved is decided by pb::ui::HabitApp, which the host tests drive
 * with the same taps.
 * No Wi-Fi and no server. Each entry is on the card before the page shows it.
 */
class PocketCheckInActivity final : public Activity {
 public:
  explicit PocketCheckInActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  ~PocketCheckInActivity() override;
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  // Null while the card is being read: render() then shows the loading page.
  // Written by loop() under a RenderLock, read by render().
  std::unique_ptr<pb::ui::HabitApp> app;
  unsigned long lastClockCheck = 0;
  int lastMinute = -1;
};
