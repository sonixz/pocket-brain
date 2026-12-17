// SPDX-License-Identifier: GPL-3.0-or-later
#include "PocketCheckInActivity.h"

#include <GfxRenderer.h>
#include <HalClock.h>
#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>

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
constexpr int kGaugeOptions = 1 + pb::memory::kGaugeMax;
constexpr std::array<int, 9> kMinuteChoices = {5, 10, 15, 20, 30, 45, 60, 90, 120};
constexpr int kCountChoices = 10;  // 1 to 10

enum MenuItem { MENU_CHECKIN, MENU_HABIT, MENU_7, MENU_30, MENU_90, MENU_COUNT };

pocketbrain::HalNoteStore& cardStore() {
  static pocketbrain::HalNoteStore store;
  return store;
}

pb::memory::CreateNote createOnCard() {
  return [](std::string_view path, std::string_view content) { return cardStore().create(path, content); };
}

std::vector<int> choicesFor(pb::memory::HabitUnit unit) {
  switch (unit) {
    case pb::memory::HabitUnit::Minutes:
      return {kMinuteChoices.begin(), kMinuteChoices.end()};
    case pb::memory::HabitUnit::YesNo:
      return {1};
    case pb::memory::HabitUnit::Count:
      break;
  }
  std::vector<int> counts;
  for (int i = 1; i <= kCountChoices; ++i) counts.push_back(i);
  return counts;
}

std::string valueText(int value, pb::memory::HabitUnit unit) {
  if (unit == pb::memory::HabitUnit::Minutes) return std::to_string(value) + " min";
  if (unit == pb::memory::HabitUnit::YesNo) return value != 0 ? tr(STR_PB_YES) : "-";
  return std::to_string(value);
}

std::string oneDecimal(double value) {
  char text[16];
  std::snprintf(text, sizeof text, "%.1f", value);
  return text;
}

}  // namespace

PocketCheckInActivity::PocketCheckInActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("PocketHabit", renderer, mappedInput) {}

void PocketCheckInActivity::onEnter() {
  Activity::onEnter();
  state = CheckInState::LOADING;
  requestUpdate();
}

void PocketCheckInActivity::onExit() {
  popup.dismiss();
  Activity::onExit();
}

bool PocketCheckInActivity::now(pb::memory::LocalStamp& out) {
  struct tm local {};
  if (!halClock.localTime(local)) {
    return false;
  }
  out = pb::memory::LocalStamp{local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min};
  // A note filed under a wrong date would mislead every trend: refuse instead.
  return pb::memory::valid_stamp(out);
}

void PocketCheckInActivity::load() {
  pb::memory::LocalStamp today;
  if (!now(today)) {
    state = CheckInState::ERROR;
    errorText = StrId::STR_PB_CLOCK_NOT_SET;
  } else {
    // Bounded: at most 90 days of small notes, read one at a time from the card.
    history = pb::memory::build_history(cardStore(), today, period, false);
    state = CheckInState::DASHBOARD;
  }
  requestUpdate();
}

void PocketCheckInActivity::showMenu() {
  const std::array<const char*, MENU_COUNT> options = {tr(STR_PB_CHECKIN), tr(STR_PB_ADD_HABIT), tr(STR_PB_DAYS_7),
                                                       tr(STR_PB_DAYS_30), tr(STR_PB_DAYS_90)};
  answered = false;
  popup.show(tr(STR_PB_HABIT), options.data(), MENU_COUNT, 0, [this](int index) {
    answered = true;
    switch (index) {
      case MENU_CHECKIN:
        checkin = {};
        if (!now(checkin.when)) {
          state = CheckInState::ERROR;
          errorText = StrId::STR_PB_CLOCK_NOT_SET;
          return;
        }
        state = CheckInState::ASKING;
        ask(0);
        return;
      case MENU_HABIT:
        chooseHabit();
        return;
      case MENU_7:
      case MENU_30:
      case MENU_90:
        period = index == MENU_7 ? 7 : (index == MENU_30 ? 30 : 90);
        state = CheckInState::LOADING;
        return;
      default:
        return;
    }
  });
}

void PocketCheckInActivity::ask(std::size_t gauge) {
  current = gauge;
  answered = false;
  std::array<std::string, kGaugeOptions> labels;
  std::array<const char*, kGaugeOptions> options{};
  labels[0] = tr(STR_PB_SKIP);
  for (int i = 1; i < kGaugeOptions; ++i) {
    labels[static_cast<std::size_t>(i)] = std::to_string(i);
  }
  for (std::size_t i = 0; i < labels.size(); ++i) {
    options[i] = labels[i].c_str();
  }
  // show() copies the strings, so the arrays above may go out of scope.
  popup.show(I18N.get(kGaugeLabels[gauge]), tr(STR_PB_SCALE_HINT), options.data(), kGaugeOptions, 0, [this](int index) {
    answered = true;
    if (index > 0) {
      checkin.gauges[current] = static_cast<std::uint8_t>(index);
    }
    if (current + 1 < pb::memory::kGaugeCount) {
      ask(current + 1);
    } else {
      saveCheckIn();
    }
  });
}

void PocketCheckInActivity::saveCheckIn() {
  const pb::mcp::CaptureResult result = pb::memory::save_checkin(createOnCard(), checkin);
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

void PocketCheckInActivity::chooseHabit() {
  std::vector<std::string> labels;
  std::vector<const char*> options;
  for (const auto& habit : history.habits) labels.push_back(habit.label);
  for (const auto& label : labels) options.push_back(label.c_str());
  answered = false;
  popup.show(tr(STR_PB_ADD_HABIT), options.data(), static_cast<int>(options.size()), 0, [this](int index) {
    answered = true;
    chooseValue(static_cast<std::size_t>(index));
  });
}

void PocketCheckInActivity::chooseValue(std::size_t habit) {
  if (habit >= history.habits.size()) return;
  const auto& def = history.habits[habit];
  const std::vector<int> values = choicesFor(def.unit);
  std::vector<std::string> labels;
  std::vector<const char*> options;
  for (const int value : values) labels.push_back(valueText(value, def.unit));
  for (const auto& label : labels) options.push_back(label.c_str());
  answered = false;
  popup.show(def.label.c_str(), options.data(), static_cast<int>(options.size()), 0, [this, habit, values](int index) {
    answered = true;
    saveHabit(habit, values[static_cast<std::size_t>(index)]);
  });
}

void PocketCheckInActivity::saveHabit(std::size_t habit, int value) {
  pb::memory::HabitLog log;
  if (!now(log.when)) {
    state = CheckInState::ERROR;
    errorText = StrId::STR_PB_CLOCK_NOT_SET;
    return;
  }
  log.values.emplace_back(history.habits[habit].key, value);
  log.source = "device";
  const pb::mcp::CaptureResult result = pb::memory::save_habit_log(createOnCard(), log, history.habits);
  if (!result.ok) {
    state = CheckInState::ERROR;
    errorText = StrId::STR_PB_SAVE_FAILED;
    LOG_ERR("PB", "Habit not saved: %s", result.error.c_str());
    return;
  }
  state = CheckInState::LOADING;  // the dashboard shows it at once
}

void PocketCheckInActivity::loop() {
  if (state == CheckInState::LOADING) {
    load();
    return;
  }
  if (popup.isActive()) {
    popup.handleInput(mappedInput, [this] { requestUpdate(); });
    if (!popup.isActive() && !answered) {
      // Back or a tap outside the dialog: drop the step, nothing saved.
      if (state == CheckInState::ASKING) {
        state = CheckInState::DASHBOARD;
      }
      requestUpdate();
    }
    return;
  }
  int tapX = 0;
  int tapY = 0;
  const bool tapped = mappedInput.hasTouch() && mappedInput.wasScreenTapped(tapX, tapY);
  const bool back = mappedInput.wasPressed(MappedInputManager::Button::Back);
  const bool confirm = mappedInput.wasPressed(MappedInputManager::Button::Confirm);
  switch (state) {
    case CheckInState::DASHBOARD:
      if (back) {
        finish();
      } else if (tapped || confirm) {
        showMenu();
        requestUpdate();
      }
      break;
    case CheckInState::SAVED:
    case CheckInState::ERROR:
      if (back && state == CheckInState::ERROR) {
        finish();
      } else if (tapped || confirm || back) {
        state = CheckInState::LOADING;
        requestUpdate();
      }
      break;
    default:
      break;
  }
}

void PocketCheckInActivity::renderCheckIn(int top) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int x = metrics.contentSidePadding;
  const int line = renderer.getLineHeight(UI_12_FONT_ID) + metrics.verticalSpacing;
  int y = top;
  if (state == CheckInState::SAVED) {
    renderer.drawText(UI_12_FONT_ID, x, y, tr(STR_PB_CHECKIN_SAVED), true, EpdFontFamily::BOLD);
    y += line;
  }
  for (std::size_t i = 0; i < pb::memory::kGaugeCount; ++i) {
    const auto& value = checkin.gauges[i];
    const std::string row =
        std::string(I18N.get(kGaugeLabels[i])) + ": " + (value ? std::to_string(*value) + "/10" : std::string("-"));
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

void PocketCheckInActivity::renderDashboard(int top) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  const int x = metrics.contentSidePadding;
  const int lineHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int rowHeight = lineHeight + metrics.verticalSpacing * 2;
  const int labelWidth = pageWidth * 34 / 100;
  const int valueWidth = pageWidth * 18 / 100;
  const int chartX = x + labelWidth;
  const int chartWidth = pageWidth - 2 * x - labelWidth - valueWidth;
  const int days = static_cast<int>(history.days.size());
  if (days == 0) return;
  const int slot = std::max(1, chartWidth / days);
  const int barWidth = std::max(1, slot - (slot > 3 ? 2 : 0));

  std::size_t filled = 0;
  for (const auto& day : history.days) filled += day.checkins > 0 ? 1 : 0;
  const StrId periodText = period == 7 ? StrId::STR_PB_DAYS_7 : (period == 30 ? StrId::STR_PB_DAYS_30 : StrId::STR_PB_DAYS_90);
  char heading[96];
  std::snprintf(heading, sizeof heading, "%s  -  %s %u/%d", I18N.get(periodText), tr(STR_PB_CHECKINS),
                static_cast<unsigned>(filled), days);
  renderer.drawText(UI_12_FONT_ID, x, top, heading, true, EpdFontFamily::BOLD);
  int y = top + rowHeight;

  // One row: label, one bar per day (height = value / scale), then the summary text.
  const auto drawRow = [&](const char* label, auto valueAt, double scale, const std::string& summary) {
    const std::string fitted =
        renderer.truncatedText(UI_12_FONT_ID, label, labelWidth - metrics.verticalSpacing, EpdFontFamily::REGULAR);
    renderer.drawText(UI_12_FONT_ID, x, y, fitted.c_str());
    const int base = y + lineHeight;  // bars stand on the text baseline area
    renderer.drawLine(chartX, base, chartX + slot * days - 1, base);
    for (int d = 0; d < days; ++d) {
      const std::optional<double> value = valueAt(static_cast<std::size_t>(d));
      if (!value || scale <= 0) continue;  // no data: empty, never zero
      const int height = std::max(2, static_cast<int>(*value / scale * (lineHeight - 2) + 0.5));
      renderer.fillRect(chartX + d * slot, base - height, barWidth, height);
    }
    renderer.drawText(UI_12_FONT_ID, chartX + slot * days + metrics.verticalSpacing * 2, y, summary.c_str());
    y += rowHeight;
  };

  for (std::size_t g = 0; g < pb::memory::kGaugeCount; ++g) {
    double sum = 0;
    int count = 0;
    for (const auto& day : history.days) {
      if (day.gauges[g]) {
        sum += *day.gauges[g];
        ++count;
      }
    }
    drawRow(
        I18N.get(kGaugeLabels[g]), [&](std::size_t d) { return history.days[d].gauges[g]; },
        static_cast<double>(pb::memory::kGaugeMax), count > 0 ? oneDecimal(sum / count) : std::string("-"));
  }
  {
    double sum = 0;
    int count = 0;
    for (const auto& day : history.days) {
      if (day.readiness) {
        sum += *day.readiness;
        ++count;
      }
    }
    drawRow(
        tr(STR_PB_READINESS),
        [&](std::size_t d) {
          const auto& r = history.days[d].readiness;
          return r ? std::optional<double>(*r) : std::nullopt;
        },
        100.0, count > 0 ? std::to_string(static_cast<int>(sum / count + 0.5)) : std::string("-"));
  }
  y += metrics.verticalSpacing;
  for (std::size_t h = 0; h < history.habits.size(); ++h) {
    const auto& def = history.habits[h];
    int total = 0;
    int peak = 0;
    int activeDays = 0;
    for (const auto& day : history.days) {
      if (day.habits[h]) {
        total += *day.habits[h];
        peak = std::max(peak, *day.habits[h]);
        activeDays += *day.habits[h] > 0 ? 1 : 0;
      }
    }
    std::string summary = def.unit == pb::memory::HabitUnit::YesNo
                              ? std::to_string(activeDays) + " " + tr(STR_PB_DAYS_SHORT)
                              : valueText(total, def.unit);
    drawRow(
        def.label.c_str(),
        [&](std::size_t d) {
          const auto& v = history.days[d].habits[h];
          return v ? std::optional<double>(*v) : std::nullopt;
        },
        static_cast<double>(peak), summary);
  }
}

void PocketCheckInActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  const int middle = (renderer.getScreenHeight() - renderer.getLineHeight(UI_12_FONT_ID)) / 2;
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, tr(STR_PB_HABIT));
  const int top = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing * 3;

  switch (state) {
    case CheckInState::LOADING:
      renderer.drawCenteredText(UI_12_FONT_ID, middle, tr(STR_PB_LOADING));
      break;
    case CheckInState::DASHBOARD:
      renderDashboard(top);
      break;
    case CheckInState::ASKING:
    case CheckInState::SAVED:
      renderCheckIn(top);
      break;
    case CheckInState::ERROR:
      renderer.drawCenteredText(UI_12_FONT_ID, middle, I18N.get(errorText), true, EpdFontFamily::BOLD);
      break;
  }
  if (state != CheckInState::ASKING && state != CheckInState::LOADING && mappedInput.hasTouch()) {
    const int hintY =
        renderer.getScreenHeight() - metrics.buttonHintsHeight - renderer.getLineHeight(UI_12_FONT_ID) * 2;
    const StrId hint = state == CheckInState::DASHBOARD ? StrId::STR_PB_TAP_HABIT_MENU : StrId::STR_PB_TAP_TO_LEAVE;
    renderer.drawCenteredText(UI_12_FONT_ID, hintY, I18N.get(hint), true, EpdFontFamily::BOLD);
  }
  if (popup.processRender(renderer, mappedInput)) {
    return;  // the popup draws its own hints and refreshes the panel
  }
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), state == CheckInState::DASHBOARD ? tr(STR_PB_MENU) : "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
