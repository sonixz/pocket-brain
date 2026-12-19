#include "pb/profile/engine.hpp"

#include <ArduinoJson.h>

#include <algorithm>
#include <array>
#include <cstdio>

namespace pb::profile {
namespace {

// Days from 1970-01-01 for a proleptic Gregorian date (Howard Hinnant's algorithm).
Day days_from_civil(int year, int month, int day) noexcept {
  year -= month <= 2 ? 1 : 0;
  const int era = (year >= 0 ? year : year - 399) / 400;
  const int year_of_era = year - era * 400;
  const int day_of_year = (153 * (month > 2 ? month - 3 : month + 9) + 2) / 5 + day - 1;
  const int day_of_era = year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;
  return era * 146097 + day_of_era - 719468;
}

void civil_from_days(Day days, int& year, int& month, int& day) noexcept {
  days += 719468;
  const int era = (days >= 0 ? days : days - 146096) / 146097;
  const int day_of_era = days - era * 146097;
  const int year_of_era =
      (day_of_era - day_of_era / 1460 + day_of_era / 36524 - day_of_era / 146096) / 365;
  const int day_of_year = day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
  const int shifted_month = (5 * day_of_year + 2) / 153;
  day = day_of_year - (153 * shifted_month + 2) / 5 + 1;
  month = shifted_month < 10 ? shifted_month + 3 : shifted_month - 9;
  year = year_of_era + era * 400 + (month <= 2 ? 1 : 0);
}

int ceil_div(int numerator, int denominator) noexcept {
  return (numerator + denominator - 1) / denominator;
}

// The counts never look further back than the reader's own history does
// (pb::memory::kMaxHistoryDays): the 28 days, the four weeks before this one
// and the search for a return all fit inside it.
constexpr int kLookBackDays = pb::memory::kMaxHistoryDays;
constexpr std::size_t kMaxScenarioDays = 400;

class Engine {
 public:
  Engine(const Profile& profile, const History& history, Day today)
      : profile_(profile), history_(history), today_(today) {
    for (const DayEntry& entry : history_.days) {
      if (entry.day <= today_ && entry.day > today_ - kLookBackDays) {
        recent_[static_cast<std::size_t>(today_ - entry.day)] = &entry;
      }
    }
  }

  Standing run() const {
    Standing out;
    out.today = today_;
    out.mode = mode_of(profile_, history_, today_);
    out.budget_minutes = profile_.modes[static_cast<std::size_t>(out.mode)].budget_minutes;
    for (Day day = today_ - 27; day <= today_; ++day) {
      if (entry(day) != nullptr) {
        ++out.noted_days_28;
        out.noted_days_7 += day > today_ - 7 ? 1 : 0;
      }
    }
    const auto add = [&](const Target& target) {
      TargetStanding standing = stand(target);
      if (!target.limit && standing.open) {
        out.planned_minutes += planned_minutes(profile_, target, out.mode);
        if (standing.noted) {
          const pb::memory::HabitDef* habit = find_habit(profile_, target.habit);
          const bool minutes = habit != nullptr && habit->unit == pb::memory::HabitUnit::Minutes;
          out.logged_minutes +=
              minutes ? standing.value : standing.value * target.minutes_each.value_or(0);
        }
      }
      out.targets.push_back(standing);
    };
    for (const Target& goal : profile_.goals) {
      add(goal);
    }
    for (const Target& limit : profile_.limits) {
      add(limit);
    }
    return out;
  }

 private:
  struct Week {
    int open_days = 0;
    int needed_days = 0;
    int done_days = 0;
    int target = 0;
    int done = 0;
    bool reached = false;
  };

  [[nodiscard]] const DayEntry* entry(Day day) const {
    if (day > today_ || day <= today_ - kLookBackDays) {
      return nullptr;
    }
    return recent_[static_cast<std::size_t>(today_ - day)];
  }

  // The amount asked on that day; none when the day is not open (G6).
  [[nodiscard]] std::optional<int> amount(const Target& target, Day day) const {
    if (day < history_.in_use_since) {
      return std::nullopt;
    }
    return target.amounts[static_cast<std::size_t>(mode_of(profile_, history_, day))];
  }

  // The value noted that day; none when nothing was noted (G4, G5).
  [[nodiscard]] std::optional<int> value(const Target& target, Day day) const {
    const DayEntry* found = entry(day);
    if (found == nullptr) {
      return std::nullopt;
    }
    switch (target.signal) {
      case Signal::Checkin:
        return found->checkins > 0 ? std::optional<int>(1) : std::nullopt;
      case Signal::PriorityKept:
        return found->kept ? std::optional<int>(*found->kept >= 1 ? 1 : 0) : std::nullopt;
      case Signal::SleepHours:
        return found->sleep_hours;
      case Signal::None:
        break;
    }
    for (const auto& [key, total] : found->values) {
      if (key == target.habit) {
        return total;
      }
    }
    return std::nullopt;
  }

  // G7: open, noted, and within what the target asks.
  [[nodiscard]] bool done(const Target& target, Day day) const {
    const std::optional<int> asked = amount(target, day);
    const std::optional<int> noted = value(target, day);
    if (!asked || !noted) {
      return false;
    }
    if (target.limit) {
      return *noted <= *asked;
    }
    return target.counting == Counting::Total ? *noted > 0 : *noted >= *asked;
  }

  // One week from its Monday; what was done is counted through `until`.
  [[nodiscard]] Week week(const Target& target, Day monday, Day until) const {
    Week out;
    for (Day day = monday; day < monday + 7; ++day) {
      if (const std::optional<int> asked = amount(target, day)) {
        ++out.open_days;
        out.target += *asked;
      }
      if (day > until) {
        continue;
      }
      out.done_days += done(target, day) ? 1 : 0;
      if (day >= history_.in_use_since) {
        out.done += value(target, day).value_or(0);  // G9: an entry counts, open day or not
      }
    }
    if (target.counting == Counting::Total) {
      out.reached = out.open_days > 0 && out.done >= out.target;
    } else {
      out.needed_days = std::min(out.open_days, ceil_div(target.days_per_week * out.open_days,
                                                         ordinary_open_days(profile_, target)));
      out.reached = out.open_days > 0 && out.done_days >= out.needed_days;
    }
    return out;
  }

  [[nodiscard]] TargetStanding stand(const Target& target) const {
    TargetStanding out;
    out.target = &target;
    const std::optional<int> asked = amount(target, today_);
    const std::optional<int> noted = value(target, today_);
    out.open = asked.has_value();
    out.amount = asked.value_or(0);
    out.noted = noted.has_value();
    out.value = noted.value_or(0);
    out.done = done(target, today_);

    const Day monday = today_ - day_of_week(today_);
    const Week now = week(target, monday, today_);
    out.week_open_days = now.open_days;
    out.week_needed_days = now.needed_days;
    out.week_done_days = now.done_days;
    out.week_target = now.target;
    out.week_done = now.done;
    out.week_reached = now.reached;

    // C4: the 28 days ending today; today is left out until it is done.
    const Day last = out.done ? today_ : today_ - 1;
    for (Day day = today_ - (kWindowDays - 1); day <= last; ++day) {
      if (const std::optional<int> open = amount(target, day)) {
        ++out.rhythm_open_days;
        out.rhythm_target += *open;
      }
      out.rhythm_done_days += done(target, day) ? 1 : 0;
      if (day >= history_.in_use_since) {
        out.rhythm_done += value(target, day).value_or(0);
      }
    }

    // C5: the four weeks before this one, each wholly on or after the first day in use.
    for (int back = 1; back <= kWeeks; ++back) {
      const Day earlier = monday - 7 * back;
      if (earlier < history_.in_use_since) {
        continue;
      }
      const Week past = week(target, earlier, earlier + 6);
      if (past.open_days > 0) {
        ++out.weeks_of;
        out.weeks_kept += past.reached ? 1 : 0;
      }
    }

    out.state = state(target, out);
    // C8 ends with « never while starting or paused ». Both hold by themselves: seven
    // open days behind are more than the three of « starting », and a goal that is
    // paused is not open today, so it is not done.
    out.returned = out.done && came_back(target);
    return out;
  }

  // C7: the first line that fits.
  [[nodiscard]] State state(const Target& target, const TargetStanding& standing) const {
    if (standing.week_open_days == 0) {
      return State::Paused;
    }
    int open_since = 0;
    for (Day day = std::max(history_.in_use_since, today_ - kLookBackDays + 1); day <= today_;
         ++day) {
      if (amount(target, day) && (day < today_ || standing.done)) {
        ++open_since;
      }
    }
    if (open_since < 3) {
      return State::Starting;
    }
    int open_before = 0;
    bool noted_before = false;
    for (Day day = today_ - 7; day < today_; ++day) {
      if (amount(target, day)) {
        ++open_before;
        noted_before = noted_before || value(target, day).has_value();
      }
    }
    if (open_before >= 3 && !noted_before && !standing.noted) {
      return State::Quiet;
    }
    const bool rate = target.counting == Counting::Total
                          ? standing.rhythm_done >= standing.rhythm_target
                          : standing.rhythm_done_days * ordinary_open_days(profile_, target) >=
                                target.days_per_week * standing.rhythm_open_days;
    return rate || standing.weeks_kept >= 3 ? State::Steady : State::Building;
  }

  // C8: the 28 days before today hold at least seven open days, and the seven
  // nearest to today hold no done day. With fewer than seven there is nothing
  // to come back from: a profile six days old, the first day after a long trip.
  [[nodiscard]] bool came_back(const Target& target) const {
    int open_days = 0;
    for (Day day = today_ - 1; day >= today_ - kWindowDays && open_days < 7; --day) {
      if (!amount(target, day)) {
        continue;
      }
      ++open_days;
      if (done(target, day)) {
        return false;
      }
    }
    return open_days == 7;
  }

  const Profile& profile_;
  const History& history_;
  Day today_;
  std::array<const DayEntry*, kLookBackDays> recent_{};  // [0] = today
};

std::string_view text_of(JsonVariantConst value) {
  if (!value.is<const char*>()) {
    return {};
  }
  const JsonString found = value.as<JsonString>();
  return {found.c_str(), found.size()};
}

std::optional<int> whole(JsonVariantConst value) {
  if (value.is<int>() && !value.is<bool>()) {
    return value.as<int>();
  }
  return std::nullopt;
}

// The habit totals of one day, from an object {key: number}.
bool read_values(JsonVariantConst object, DayEntry& entry) {
  if (object.isNull()) {
    return true;
  }
  if (!object.is<JsonObjectConst>()) {
    return false;
  }
  for (JsonPairConst pair : object.as<JsonObjectConst>()) {
    const std::optional<int> total = whole(pair.value());
    if (!total || *total < 0) {
      return false;
    }
    entry.values.emplace_back(std::string(pair.key().c_str(), pair.key().size()), *total);
  }
  return true;
}

}  // namespace

std::optional<Day> parse_day(std::string_view text) {
  if (text.size() != 10 || text[4] != '-' || text[7] != '-') {
    return std::nullopt;
  }
  int parts[3] = {0, 0, 0};
  const std::size_t starts[3] = {0, 5, 8};
  const std::size_t lengths[3] = {4, 2, 2};
  for (std::size_t part = 0; part < 3; ++part) {
    for (std::size_t i = 0; i < lengths[part]; ++i) {
      const char c = text[starts[part] + i];
      if (c < '0' || c > '9') {
        return std::nullopt;
      }
      parts[part] = parts[part] * 10 + (c - '0');
    }
  }
  if (parts[0] < 2000 || parts[0] > 2199 || parts[1] < 1 || parts[1] > 12 || parts[2] < 1) {
    return std::nullopt;
  }
  const Day day = days_from_civil(parts[0], parts[1], parts[2]);
  return day_text(day) == text ? std::optional<Day>(day) : std::nullopt;  // no 31 February
}

std::string day_text(Day day) {
  int year = 0;
  int month = 0;
  int day_of_month = 0;
  civil_from_days(day, year, month, day_of_month);
  char text[16];
  std::snprintf(text, sizeof text, "%04d-%02d-%02d", year % 10000, month % 100, day_of_month % 100);
  return text;
}

int day_of_week(Day day) noexcept {
  return ((day % 7) + 7 + 3) % 7;  // 1970-01-01 was a Thursday
}

std::string_view state_name(State state) noexcept {
  switch (state) {
    case State::Paused:
      return "paused";
    case State::Starting:
      return "starting";
    case State::Quiet:
      return "quiet";
    case State::Steady:
      return "steady";
    case State::Building:
      break;
  }
  return "building";
}

Mode mode_of(const Profile& profile, const History& history, Day day) {
  for (const DayEntry& entry : history.days) {
    if (entry.day == day && entry.mode) {
      return *entry.mode;  // M2: a day keeps the mode it was lived in
    }
  }
  for (const Period& period : history.camping) {
    if (day >= period.from && (!period.to || day <= *period.to)) {
      return Mode::Camping;  // M3
    }
  }
  return profile.weekend[static_cast<std::size_t>(day_of_week(day))] ? Mode::Weekend
                                                                     : Mode::Weekday;  // M4
}

Standing compute_standing(const Profile& profile, const History& history, Day today) {
  return Engine(profile, history, today).run();
}

std::string standing_json(const Standing& standing) {
  JsonDocument doc;
  doc["date"] = day_text(standing.today);
  doc["mode"] = kModeNames[static_cast<std::size_t>(standing.mode)];
  JsonObject budget = doc["budget"].to<JsonObject>();
  budget["budget_minutes"] = standing.budget_minutes;
  budget["planned_minutes"] = standing.planned_minutes;
  budget["logged_minutes"] = standing.logged_minutes;
  JsonObject showed = doc["showed_up"].to<JsonObject>();
  showed["days_7"] = standing.noted_days_7;
  showed["days_28"] = standing.noted_days_28;
  JsonArray targets = doc["targets"].to<JsonArray>();
  for (const TargetStanding& item : standing.targets) {
    const Target& target = *item.target;
    const bool total = target.counting == Counting::Total;
    JsonObject out = targets.add<JsonObject>();
    out["kind"] = target.limit ? "limit" : "goal";
    if (target.signal != Signal::None) {
      out["signal"] = signal_name(target.signal);
    } else {
      out["habit"] = target.habit;
    }
    out["count"] = total ? "total" : "days";
    JsonObject today = out["today"].to<JsonObject>();
    today["open"] = item.open;
    if (item.open) {
      today["amount"] = item.amount;
    }
    // A day that is not open shows no entry of its own: the entry still adds
    // to the week (G9) and stays in the notes.
    today["noted"] = item.open && item.noted;
    if (item.open && item.noted) {
      today["value"] = item.value;
    }
    today["done"] = item.done;
    JsonObject week = out["week"].to<JsonObject>();
    week["open_days"] = item.week_open_days;
    if (total) {
      week["target"] = item.week_target;
      week["done"] = item.week_done;
    } else {
      week["needed_days"] = item.week_needed_days;
      week["done_days"] = item.week_done_days;
    }
    week["reached"] = item.week_reached;
    JsonObject rhythm = out["rhythm"].to<JsonObject>();
    rhythm["open_days"] = item.rhythm_open_days;
    rhythm["done_days"] = item.rhythm_done_days;
    if (total) {
      rhythm["done"] = item.rhythm_done;
      rhythm["target"] = item.rhythm_target;
    }
    JsonObject kept = out["weeks_kept"].to<JsonObject>();
    kept["kept"] = item.weeks_kept;
    kept["of"] = item.weeks_of;
    out["state"] = state_name(item.state);
    out["returned"] = item.returned;
  }
  std::string text;
  serializeJsonPretty(doc, text);
  return text;
}

std::string read_scenario(std::string_view json, History& history, Day& today,
                          std::string& profile_file) {
  JsonDocument doc;
  if (deserializeJson(doc, json.data(), json.size()) || !doc.is<JsonObjectConst>()) {
    return "the scenario is not a JSON object";
  }
  const std::optional<Day> since = parse_day(text_of(doc["in_use_since"]));
  const std::optional<Day> now = parse_day(text_of(doc["today"]));
  if (!since || !now) {
    return "in_use_since and today must be dates such as 2027-06-17";
  }
  history = History{};
  history.in_use_since = *since;
  today = *now;
  profile_file = std::string(text_of(doc["profile"]));
  for (JsonVariantConst item : doc["camping"].as<JsonArrayConst>()) {
    const std::optional<Day> from = parse_day(text_of(item["from"]));
    const std::optional<Day> to = parse_day(text_of(item["to"]));
    if (!from || (!item["to"].isNull() && !to) || (to && *to < *from)) {
      return "a camping period needs `from`, and a `to` that is not before it";
    }
    history.camping.push_back(Period{*from, to});
  }
  const JsonArrayConst days = doc["days"].as<JsonArrayConst>();
  if (days.size() > kMaxScenarioDays) {
    return "too many days";
  }
  for (JsonVariantConst item : days) {
    DayEntry entry;
    const std::optional<Day> day = parse_day(text_of(item["date"]));
    if (!day) {
      return "a day needs a `date`";
    }
    entry.day = *day;
    if (!item["mode"].isNull()) {
      entry.mode = mode_from_name(text_of(item["mode"]));
      if (!entry.mode) {
        return "a day's mode must be weekday, weekend or camping";
      }
    }
    entry.checkins = whole(item["checkins"]).value_or(0);
    entry.sleep_hours = whole(item["sleep_hours"]);
    entry.kept = whole(item["kept"]);
    if (entry.checkins < 0 || !read_values(item["values"], entry)) {
      return "a day's values must be whole numbers, 0 or more";
    }
    history.days.push_back(std::move(entry));
  }
  return {};
}

std::string read_summary(std::string_view structured_json, History& history) {
  JsonDocument doc;
  if (deserializeJson(doc, structured_json.data(), structured_json.size()) ||
      !doc["days"].is<JsonArrayConst>()) {
    return "not an answer of pb_habit_summary: no `days`";
  }
  history.days.clear();
  for (JsonVariantConst item : doc["days"].as<JsonArrayConst>()) {
    DayEntry entry;
    const std::optional<Day> day = parse_day(text_of(item["date"]));
    if (!day || !item.is<JsonObjectConst>()) {
      return "a day of the summary has no date";
    }
    entry.day = *day;
    entry.checkins = whole(item["checkins"]).value_or(0);
    entry.sleep_hours = whole(item["sleep_hours"]);
    entry.kept = whole(item["priority_kept"]);
    if (!read_values(item["habits"], entry)) {
      return "a day's habit totals must be whole numbers";
    }
    // The summary lists every day of its range; only a day that holds
    // something is an entry.
    bool holds = entry.checkins > 0 || !entry.values.empty();
    for (JsonPairConst pair : item.as<JsonObjectConst>()) {
      const std::string_view key(pair.key().c_str(), pair.key().size());
      const bool frame = key == "date" || key == "checkins" || key == "habits" || key == "sessions";
      holds = holds || (!frame && !pair.value().isNull());
    }
    holds = holds || item["sessions"].as<JsonObjectConst>().size() > 0;
    if (holds) {
      history.days.push_back(std::move(entry));
    }
  }
  return {};
}

void read_history(const pb::memory::HabitHistory& reader, History& history) {
  history.days.clear();
  for (const pb::memory::DaySummary& summary : reader.days) {
    DayEntry entry;
    entry.day = days_from_civil(summary.date.year, summary.date.month, summary.date.day);
    entry.checkins = static_cast<int>(summary.checkins);
    entry.sleep_hours = summary.sleep_hours;
    entry.kept = summary.kept;
    for (std::size_t i = 0; i < summary.habits.size() && i < reader.habits.size(); ++i) {
      if (summary.habits[i]) {
        entry.values.emplace_back(reader.habits[i].key, *summary.habits[i]);
      }
    }
    bool holds = entry.checkins > 0 || !entry.values.empty() || entry.sleep_hours || entry.kept ||
                 summary.pain_place || summary.pain || summary.day_rating ||
                 !summary.priority.empty() || !summary.journals.empty();
    for (const std::uint8_t sessions : summary.sessions) {
      holds = holds || sessions != 0;
    }
    if (holds) {
      history.days.push_back(std::move(entry));
    }
  }
}

}  // namespace pb::profile
