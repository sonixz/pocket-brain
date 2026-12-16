// Pocket Brain daily check-in (Pocket Habit, D-029), in CrossPoint's File Transfer menu.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <pb/memory/habits.hpp>

#include <cstddef>
#include <string>

#include "activities/Activity.h"
#include "components/OptionPopup.h"

enum class CheckInState { ASKING, SAVED, ERROR };

/**
 * Asks the five gauges one by one (energy, sleep and recovery, mood, physical
 * comfort, motivation), each 1 to 10 or Skip, then writes one note under
 * Areas/Habits/ on the card. No Wi-Fi, no server: the Pocket Brain screen
 * indexes the note the next time it opens.
 *
 * Every question is a CrossPoint OptionPopup: a tap picks a value on touch
 * boards, the side keys move and Confirm picks elsewhere. Back (or a tap
 * outside the dialog) leaves without saving anything.
 */
class PocketCheckInActivity final : public Activity {
 public:
  explicit PocketCheckInActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void ask(std::size_t gauge);
  void save();

  CheckInState state = CheckInState::ASKING;
  pb::memory::CheckIn checkin;
  std::size_t current = 0;
  bool answered = false;  // set by the popup callback; false after the popup closes = cancelled
  std::string savedPath;
  StrId errorText = StrId::STR_PB_SAVE_FAILED;
  OptionPopup popup;
};
