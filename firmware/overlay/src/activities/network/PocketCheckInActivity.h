// Pocket Habit on the device (D-029): trends, daily check-in and habit log.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <pb/memory/habits.hpp>

#include <cstddef>
#include <string>

#include "activities/Activity.h"
#include "components/OptionPopup.h"

enum class CheckInState { LOADING, DASHBOARD, ASKING, SAVED, ERROR };

/**
 * Opens on the trends of the last 7, 30 or 90 days, read from the notes under
 * Areas/Habits/ on the card: one bar per day for each gauge, the readiness
 * score and each tracked habit, with the average or total. Days without data
 * stay empty, never zero. A tap (or Confirm) opens the menu:
 * - New check-in: the five gauges one by one, 1 to 10 or Skip, saved as a note;
 * - Log a habit: pick a habit, then a value; saved as a note;
 * - 7 / 30 / 90 days.
 * No Wi-Fi and no server. Back (or a tap outside a dialog) leaves the current
 * step without saving anything.
 */
class PocketCheckInActivity final : public Activity {
 public:
  explicit PocketCheckInActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  bool now(pb::memory::LocalStamp& out);
  void load();
  void showMenu();
  void ask(std::size_t gauge);
  void saveCheckIn();
  void chooseHabit();
  void chooseValue(std::size_t habit);
  void saveHabit(std::size_t habit, int value);
  void renderDashboard(int top);
  void renderCheckIn(int top);

  CheckInState state = CheckInState::LOADING;
  int period = 7;  // days shown
  pb::memory::HabitHistory history;
  pb::memory::CheckIn checkin;
  std::size_t current = 0;
  bool answered = false;  // set by popup callbacks; false after a popup closes = cancelled
  std::string savedPath;
  StrId errorText = StrId::STR_PB_SAVE_FAILED;
  OptionPopup popup;
};
