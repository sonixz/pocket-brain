// Pocket Brain memory: the day note, what the device itself records for one day (D-032).
// SPDX-License-Identifier: MIT
#include <algorithm>
#include <cstdio>

#include "habit_detail.hpp"
#include "pb/memory/habits.hpp"
#include "pb/note_path.hpp"

namespace pb::memory {
namespace {

using detail::date_text;
using detail::find_habit;
using detail::parse_number;
using detail::time_text;

constexpr std::array<const char*, 6> kPainLabels = {
    "none", "head", "back", "neck, shoulders", "joints", "somewhere else"};
constexpr std::array<const char*, 3> kKeptLabels = {"no", "partly", "yes"};
constexpr std::array<const char*, 4> kSatisfactionLabels = {"", ", not really", ", so-so",
                                                            ", moved forward"};

// 550 -> "0910", or "09:10" with a separator.
std::string hhmm(int minute_of_day, const char* separator = "") {
  char text[32];
  std::snprintf(text, sizeof text, "%02d%s%02d", minute_of_day / 60, separator, minute_of_day % 60);
  return text;
}

// "0910" -> 550, or nullopt.
std::optional<int> parse_hhmm(std::string_view text) {
  if (text.size() != 4) {
    return std::nullopt;
  }
  const std::optional<int> hour = parse_number(text.substr(0, 2), 2);
  const std::optional<int> minute = parse_number(text.substr(2, 2), 2);
  if (!hour || !minute || *hour > 23 || *minute > 59) {
    return std::nullopt;
  }
  return *hour * 60 + *minute;
}

std::vector<std::string_view> words(std::string_view text) {
  std::vector<std::string_view> out;
  std::size_t at = 0;
  while (at < text.size()) {
    while (at < text.size() && text[at] == ' ') {
      ++at;
    }
    std::size_t end = at;
    while (end < text.size() && text[end] != ' ') {
      ++end;
    }
    if (end > at) {
      out.push_back(text.substr(at, end - at));
    }
    at = end;
  }
  return out;
}

std::optional<int> number_field(const pb::FrontMatter& fm, std::string_view key, int low,
                                int high) {
  const pb::FrontMatterField* field = fm.find(key);
  if (field == nullptr || field->is_list) {
    return std::nullopt;
  }
  const std::optional<int> value = parse_number(field->value, 4);
  return value && *value >= low && *value <= high ? value : std::nullopt;
}

std::string sleep_text(int hours) {
  if (hours <= kSleepHoursMin) {
    return "under 6 h";
  }
  return hours >= kSleepHoursMax ? "9 h or more" : std::to_string(hours) + " h";
}

std::string label_of(const std::vector<HabitDef>& habits, const std::string& key) {
  const HabitDef* habit = find_habit(habits, key);
  return habit != nullptr ? habit->label : key;
}

}  // namespace

const int* DayNote::value(std::string_view key) const noexcept {
  for (const auto& [name, amount] : values) {
    if (name == key) {
      return &amount;
    }
  }
  return nullptr;
}

void DayNote::set_value(std::string_view key, int amount) {
  for (auto& [name, current] : values) {
    if (name == key) {
      current = amount;
      return;
    }
  }
  values.emplace_back(std::string(key), amount);
}

void DayNote::erase_value(std::string_view key) {
  values.erase(std::remove_if(values.begin(), values.end(),
                              [key](const auto& pair) { return pair.first == key; }),
               values.end());
}

std::string day_note_path(const LocalStamp& day) {
  if (!valid_stamp(day)) {
    return {};
  }
  char text[40];
  std::snprintf(text, sizeof text, "%04d-%02d/%04d-%02d-%02d", day.year, day.month, day.year,
                day.month, day.day);
  return std::string(kHabitsFolder) + text + std::string(detail::kDayNoteSuffix);
}

std::string check_day_note(const DayNote& note) {
  if (!valid_stamp(note.when)) {
    return "no valid date for the day";
  }
  if (note.values.size() > kMaxDayValues) {
    return "too many habits in one day";
  }
  for (const auto& [key, value] : note.values) {
    if (!valid_habit_key(key) || value < 0 || value > 1440) {
      return "habit \"" + detail::one_line(key, 40) + "\" has no valid value";
    }
  }
  if (note.sessions.size() > kMaxSessionsPerDay) {
    return "too many sessions in one day";
  }
  for (const Session& s : note.sessions) {
    if (!valid_habit_key(s.habit) || s.start < 0 || s.start > 1439 || s.minutes < 1 ||
        s.minutes > 1440 || s.satisfaction < 0 || s.satisfaction > 3) {
      return "a session is not valid";
    }
  }
  const auto in = [](const std::optional<int>& v, int low, int high) {
    return !v || (*v >= low && *v <= high);
  };
  if (!in(note.sleep_hours, kSleepHoursMin, kSleepHoursMax) ||
      !in(note.pain_place, 0, static_cast<int>(kPainPlaces.size()) - 1) || !in(note.pain, 0, 10) ||
      !in(note.kept, 0, 2) || !in(note.day_rating, kGaugeMin, kGaugeMax)) {
    return "an answer is out of range";
  }
  if (!note.priority.empty() && note.priority != "none" && !valid_habit_key(note.priority)) {
    return "the priority is not a habit";
  }
  if (note.running && (!valid_habit_key(note.running->habit) || !valid_stamp(note.running->start) ||
                       note.running->target < 0 || note.running->target > 240)) {
    return "the running session is not valid";
  }
  return {};
}

std::string day_note_markdown(const DayNote& note, const std::vector<HabitDef>& habits) {
  const std::string title = "Day " + date_text(note.when);
  std::string text = detail::header(title, "habit-day", note.when);
  const auto field = [&text](const char* key, const std::optional<int>& value) {
    if (value) {
      text += std::string(key) + ": " + std::to_string(*value) + "\n";
    }
  };
  field("sleep_hours", note.sleep_hours);
  if (note.pain_place) {
    text += "pain_place: " + std::string(kPainPlaces[static_cast<std::size_t>(*note.pain_place)]) +
            "\n";
  }
  field("pain", note.pain);
  if (!note.priority.empty()) {
    text += "priority: " + note.priority + "\n";
  }
  field("kept", note.kept);
  field("day", note.day_rating);
  if (note.evening_done) {
    text += "evening: yes\n";
  }
  for (const auto& [key, value] : note.values) {
    text += key + ": " + std::to_string(value) + "\n";
  }
  if (!note.sessions.empty()) {
    text += "sessions: [";
    for (std::size_t i = 0; i < note.sessions.size(); ++i) {
      const Session& s = note.sessions[i];
      text += (i == 0 ? "" : ", ") + s.habit + " " + hhmm(s.start) + " " +
              std::to_string(s.minutes) + " " + std::to_string(s.satisfaction);
    }
    text += "]\n";
  }
  if (note.running) {
    const RunningSession& r = *note.running;
    text += "running: " + r.habit + " " + date_text(r.start) + " " +
            hhmm(r.start.hour * 60 + r.start.minute) + " " + std::to_string(r.target) + "\n";
  }
  text += "source: device\ntags: [habits, day]\n---\n# " + title + "\n\n";

  // The same content in words, for a reader without the device.
  if (note.sleep_hours) {
    text += "- Sleep: " + sleep_text(*note.sleep_hours) + "\n";
  }
  if (note.pain_place) {
    text += std::string("- Pain: ") + kPainLabels[static_cast<std::size_t>(*note.pain_place)];
    if (*note.pain_place > 0 && note.pain) {
      text += ", " + std::to_string(*note.pain) + "/10";
    }
    text += "\n";
  }
  if (!note.priority.empty()) {
    text += "- Priority of the day: " +
            (note.priority == "none" ? std::string("none") : label_of(habits, note.priority));
    if (note.kept) {
      text += std::string(" (kept: ") + kKeptLabels[static_cast<std::size_t>(*note.kept)] + ")";
    }
    text += "\n";
  }
  if (note.day_rating) {
    text += "- Satisfied with the day: " + std::to_string(*note.day_rating) + "/10\n";
  }
  if (!note.values.empty()) {
    text += "\n## Habits\n\n";
    for (const auto& [key, value] : note.values) {
      const HabitDef* habit = find_habit(habits, key);
      text += "- " + (habit != nullptr ? habit->label : key) + ": " +
              detail::value_text(value, habit != nullptr ? habit->unit : HabitUnit::Count) + "\n";
    }
  }
  if (!note.sessions.empty()) {
    text += "\n## Sessions\n\n";
    for (const Session& s : note.sessions) {
      text += "- " + hhmm(s.start, ":") + " " + label_of(habits, s.habit) + ", " +
              std::to_string(s.minutes) + " min" +
              kSatisfactionLabels[static_cast<std::size_t>(s.satisfaction)] + "\n";
    }
  }
  if (note.running) {
    text += "\nA session is running: " + label_of(habits, note.running->habit) + ", since " +
            time_text(note.running->start) + ".\n";
  }
  return text;
}

std::optional<DayNote> parse_day_note(std::string_view markdown) {
  const pb::FrontMatter fm = pb::parse_front_matter(markdown);
  const std::optional<LocalStamp> when = detail::parse_when(fm, "habit-day");
  if (!when) {
    return std::nullopt;
  }
  DayNote note;
  note.when = *when;
  note.sleep_hours = number_field(fm, "sleep_hours", kSleepHoursMin, kSleepHoursMax);
  note.pain = number_field(fm, "pain", 0, 10);
  note.kept = number_field(fm, "kept", 0, 2);
  note.day_rating = number_field(fm, "day", kGaugeMin, kGaugeMax);
  for (const pb::FrontMatterField& field : fm.fields) {
    if (field.key == "pain_place" && !field.is_list) {
      for (std::size_t i = 0; i < kPainPlaces.size(); ++i) {
        if (field.value == kPainPlaces[i]) {
          note.pain_place = static_cast<int>(i);
        }
      }
    } else if (field.key == "priority" && !field.is_list) {
      if (field.value == "none" || valid_habit_key(field.value)) {
        note.priority = std::string(field.value);
      }
    } else if (field.key == "evening" && !field.is_list) {
      note.evening_done = field.value == "yes";
    } else if (field.key == "sessions" && field.is_list) {
      for (const std::string_view item : field.list) {
        const std::vector<std::string_view> w = words(item);
        if (w.size() != 4 || note.sessions.size() >= kMaxSessionsPerDay) {
          continue;
        }
        const std::optional<int> start = parse_hhmm(w[1]);
        const std::optional<int> minutes = parse_number(w[2], 4);
        const std::optional<int> satisfaction = parse_number(w[3], 1);
        if (valid_habit_key(w[0]) && start && minutes && *minutes >= 1 && *minutes <= 1440 &&
            satisfaction && *satisfaction <= 3) {
          note.sessions.push_back(Session{std::string(w[0]), *start, *minutes, *satisfaction});
        }
      }
    } else if (field.key == "running" && !field.is_list) {
      const std::vector<std::string_view> w = words(field.value);
      if (w.size() == 4) {
        std::optional<LocalStamp> start = parse_day(w[1]);
        const std::optional<int> minute = parse_hhmm(w[2]);
        const std::optional<int> target = parse_number(w[3], 3);
        if (valid_habit_key(w[0]) && start && minute && target && *target <= 240) {
          start->hour = *minute / 60;
          start->minute = *minute % 60;
          note.running = RunningSession{std::string(w[0]), *start, *target};
        }
      }
    } else if (!field.is_list && valid_habit_key(field.key) && note.values.size() < kMaxDayValues) {
      if (const auto value = parse_number(field.value, 4); value && *value <= 1440) {
        note.values.emplace_back(std::string(field.key), *value);
      }
    }
  }
  return note;
}

std::optional<DayNote> load_day_note(NoteStore& store, const LocalStamp& day) {
  const std::string path = day_note_path(day);
  std::string text;
  if (path.empty() || !pb::validate_note_path(path).ok() ||
      store.read(path, detail::kMaxHabitNoteBytes, text) != StoreStatus::Ok) {
    return std::nullopt;
  }
  return parse_day_note(text);
}

pb::mcp::CaptureResult save_day_note(NoteReplacer& writer, const DayNote& note,
                                     const std::vector<HabitDef>& habits) {
  if (std::string problem = check_day_note(note); !problem.empty()) {
    return pb::mcp::CaptureResult{false, {}, problem};
  }
  const std::string path = day_note_path(note.when);
  if (!pb::validate_note_path(path).ok()) {
    return pb::mcp::CaptureResult{false, {}, "generated name is not a valid note path"};
  }
  const StoreStatus status = writer.replace(path, day_note_markdown(note, habits));
  if (status != StoreStatus::Ok) {
    return pb::mcp::CaptureResult{false, {}, std::string(describe(status))};
  }
  return pb::mcp::CaptureResult{true, path, {}};
}

}  // namespace pb::memory
