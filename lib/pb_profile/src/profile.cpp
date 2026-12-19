#include "pb/profile/profile.hpp"

#include <ArduinoJson.h>

#include <algorithm>
#include <cctype>
#include <initializer_list>
#include <set>
#include <utility>

#include "pb/mcp/crypto.hpp"

namespace pb::profile {
namespace {

// ---------------------------------------------------------------------------
// A strict reading of the text, before any library builds a tree from it.
// ArduinoJson accepts more than JSON (single quotes, bare keys, text after the
// value) and keeps one of two members that share a key. A profile is known by
// the digest of its bytes, so its bytes must have one meaning: this pass
// accepts RFC 8259 and nothing else, and refuses what a second parser could
// read differently.
class StrictJson {
 public:
  explicit StrictJson(std::string_view text) : text_(text) {}

  // "" when the text is exactly one JSON value; else the reason.
  std::string check() {
    skip_space();
    if (!value(1)) {
      return error_;
    }
    skip_space();
    if (pos_ != text_.size()) {
      return fail("something follows the document");
    }
    return {};
  }

 private:
  std::string fail(const char* reason) {
    if (error_.empty()) {
      error_ = std::string(reason) + " (byte " + std::to_string(pos_) + ")";
    }
    return error_;
  }
  bool no(const char* reason) {
    fail(reason);
    return false;
  }
  [[nodiscard]] bool more() const { return pos_ < text_.size(); }
  [[nodiscard]] unsigned char peek() const { return static_cast<unsigned char>(text_[pos_]); }
  void skip_space() {
    while (more() && (peek() == ' ' || peek() == '\t' || peek() == '\n' || peek() == '\r')) {
      ++pos_;
    }
  }
  bool word(std::string_view expected) {
    if (text_.substr(pos_, expected.size()) != expected) {
      return no("not a JSON value");
    }
    pos_ += expected.size();
    return true;
  }
  bool digits() {
    if (!more() || peek() < '0' || peek() > '9') {
      return no("a number is cut short");
    }
    while (more() && peek() >= '0' && peek() <= '9') {
      ++pos_;
    }
    return true;
  }
  bool number() {
    if (more() && peek() == '-') {
      ++pos_;
    }
    if (more() && peek() == '0') {
      ++pos_;  // no leading zero
    } else if (!digits()) {
      return false;
    }
    if (more() && peek() == '.') {
      ++pos_;
      if (!digits()) {
        return false;
      }
    }
    if (more() && (peek() == 'e' || peek() == 'E')) {
      ++pos_;
      if (more() && (peek() == '+' || peek() == '-')) {
        ++pos_;
      }
      if (!digits()) {
        return false;
      }
    }
    return true;
  }
  // One UTF-8 sequence that starts at pos_ (its first byte is >= 0x80).
  bool utf8() {
    const unsigned char lead = peek();
    std::size_t length = 0;
    std::uint32_t code = 0;
    if (lead >= 0xC2 && lead <= 0xDF) {
      length = 2;
      code = lead & 0x1FU;
    } else if (lead >= 0xE0 && lead <= 0xEF) {
      length = 3;
      code = lead & 0x0FU;
    } else if (lead >= 0xF0 && lead <= 0xF4) {
      length = 4;
      code = lead & 0x07U;
    } else {
      return no("text is not UTF-8");
    }
    if (pos_ + length > text_.size()) {
      return no("text is not UTF-8");
    }
    for (std::size_t i = 1; i < length; ++i) {
      const auto next = static_cast<unsigned char>(text_[pos_ + i]);
      if ((next & 0xC0U) != 0x80U) {
        return no("text is not UTF-8");
      }
      code = (code << 6U) | (next & 0x3FU);
    }
    const bool overlong = (length == 3 && code < 0x800U) || (length == 4 && code < 0x10000U);
    const bool surrogate = code >= 0xD800U && code <= 0xDFFFU;
    if (overlong || surrogate || code > 0x10FFFFU) {
      return no("text is not UTF-8");
    }
    pos_ += length;
    return true;
  }
  // A string; `raw` receives the bytes between the quotes, escapes not decoded.
  bool string(std::string_view& raw, bool& escaped) {
    if (!more() || peek() != '"') {
      return no("a text must start with a double quote");
    }
    ++pos_;
    const std::size_t start = pos_;
    escaped = false;
    while (true) {
      if (!more()) {
        return no("a text is not closed");
      }
      const unsigned char c = peek();
      if (c == '"') {
        raw = text_.substr(start, pos_ - start);
        ++pos_;
        return true;
      }
      if (c < 0x20) {
        return no("a control character inside a text");
      }
      if (c == '\\') {
        escaped = true;
        ++pos_;
        if (!more()) {
          return no("a text is not closed");
        }
        const unsigned char e = peek();
        if (e == 'u') {
          for (std::size_t i = 1; i <= 4; ++i) {
            const bool hex = pos_ + i < text_.size() &&
                             std::isxdigit(static_cast<unsigned char>(text_[pos_ + i])) != 0;
            if (!hex) {
              return no("a \\u escape is cut short");
            }
          }
          pos_ += 5;
        } else if (std::string_view("\"\\/bfnrt").find(static_cast<char>(e)) !=
                   std::string_view::npos) {
          ++pos_;
        } else {
          return no("an escape JSON does not know");
        }
      } else if (c < 0x80) {
        ++pos_;
      } else if (!utf8()) {
        return false;
      }
    }
  }
  bool object(std::size_t depth) {
    ++pos_;  // {
    std::set<std::string_view> keys;
    skip_space();
    if (more() && peek() == '}') {
      ++pos_;
      return true;
    }
    while (true) {
      skip_space();
      std::string_view key;
      bool escaped = false;
      if (!string(key, escaped)) {
        return false;
      }
      if (escaped) {
        return no("a key is written with an escape");
      }
      if (!keys.insert(key).second) {
        return no("a key is given twice in one object");
      }
      skip_space();
      if (!more() || peek() != ':') {
        return no("a key has no value");
      }
      ++pos_;
      skip_space();
      if (!value(depth + 1)) {
        return false;
      }
      skip_space();
      if (more() && peek() == ',') {
        ++pos_;
        continue;
      }
      if (more() && peek() == '}') {
        ++pos_;
        return true;
      }
      return no("an object is not closed");
    }
  }
  bool array(std::size_t depth) {
    ++pos_;  // [
    skip_space();
    if (more() && peek() == ']') {
      ++pos_;
      return true;
    }
    while (true) {
      skip_space();
      if (!value(depth + 1)) {
        return false;
      }
      skip_space();
      if (more() && peek() == ',') {
        ++pos_;
        continue;
      }
      if (more() && peek() == ']') {
        ++pos_;
        return true;
      }
      return no("a list is not closed");
    }
  }
  bool value(std::size_t depth) {
    if (!more()) {
      return no("the document is empty or cut short");
    }
    const unsigned char c = peek();
    if (c == '{' || c == '[') {
      if (depth > kMaxDepth) {
        return no("the document is nested too deep");
      }
      return c == '{' ? object(depth) : array(depth);
    }
    if (c == '"') {
      std::string_view raw;
      bool escaped = false;
      return string(raw, escaped);
    }
    if (c == 't') {
      return word("true");
    }
    if (c == 'f') {
      return word("false");
    }
    if (c == 'n') {
      return word("null");
    }
    if (c == '-' || (c >= '0' && c <= '9')) {
      return number();
    }
    return no("not a JSON value");
  }

  std::string_view text_;
  std::size_t pos_ = 0;
  std::string error_;
};

// ---------------------------------------------------------------------------
// Shape: one field at a time.

// A member that is there, whatever it holds: `null` is a value, not an absence.
bool has(JsonObjectConst object, std::string_view key) {
  return object[key].is<JsonVariantConst>();
}

class Shape {
 public:
  explicit Shape(std::vector<Problem>& problems) : problems_(problems) {}

  void bad(const std::string& where, const std::string& message) {
    problems_.push_back(Problem{"bad_shape", where, message});
  }

  // The object at `where`, with no key outside `known`; nullopt (reported) otherwise.
  std::optional<JsonObjectConst> object(JsonVariantConst value, const std::string& where,
                                        std::initializer_list<std::string_view> known) {
    if (!value.is<JsonObjectConst>()) {
      bad(where, value.isNull() ? "is missing" : "must be an object");
      return std::nullopt;
    }
    const JsonObjectConst found = value.as<JsonObjectConst>();
    for (JsonPairConst member : found) {
      const std::string_view key(member.key().c_str(), member.key().size());
      if (std::find(known.begin(), known.end(), key) == known.end()) {
        bad(join(where, key), "is not a field of this format");
      }
    }
    return found;
  }

  std::optional<int> integer(JsonVariantConst value, const std::string& where, int low, int high) {
    if (!value.is<JsonVariantConst>()) {
      bad(where, "is missing");
      return std::nullopt;
    }
    if (!value.is<int>() || value.is<bool>()) {
      bad(where, "must be a whole number written without a fraction");
      return std::nullopt;
    }
    const int number = value.as<int>();
    if (number < low || number > high) {
      bad(where, "must be " + std::to_string(low) + " to " + std::to_string(high));
      return std::nullopt;
    }
    return number;
  }

  // A text of min..max characters, with no control character.
  std::optional<std::string> text(JsonVariantConst value, const std::string& where,
                                  std::size_t min_chars, std::size_t max_chars) {
    if (!value.is<const char*>()) {
      bad(where, value.is<JsonVariantConst>() ? "must be a text" : "is missing");
      return std::nullopt;
    }
    const JsonString raw = value.as<JsonString>();
    std::string found(raw.c_str(), raw.size());
    std::size_t chars = 0;
    for (const char c : found) {
      const auto byte = static_cast<unsigned char>(c);
      if (byte < 0x20 || byte == 0x7F) {
        bad(where, "must not hold a control character");
        return std::nullopt;
      }
      if ((byte & 0xC0U) != 0x80U) {
        ++chars;
      }
    }
    if (chars < min_chars || chars > max_chars) {
      bad(where, "must be " + std::to_string(min_chars) + " to " + std::to_string(max_chars) +
                     " characters");
      return std::nullopt;
    }
    return found;
  }

  // One of `names`; its index.
  template <std::size_t N>
  std::optional<std::size_t> one_of(JsonVariantConst value, const std::string& where,
                                    const std::array<std::string_view, N>& names) {
    if (value.is<const char*>()) {
      const JsonString raw = value.as<JsonString>();
      const std::string_view found(raw.c_str(), raw.size());
      for (std::size_t i = 0; i < N; ++i) {
        if (names[i] == found) {
          return i;
        }
      }
    }
    std::string list;
    for (const std::string_view name : names) {
      list += (list.empty() ? "" : ", ") + std::string(name);
    }
    bad(where, value.isNull() ? "is missing" : "must be one of: " + list);
    return std::nullopt;
  }

  static std::string join(const std::string& where, std::string_view key) {
    return where.empty() ? std::string(key) : where + "." + std::string(key);
  }
  static std::string at(const std::string& where, std::size_t index) {
    return where + "[" + std::to_string(index) + "]";
  }

 private:
  std::vector<Problem>& problems_;
};

bool id_ok(std::string_view id) {
  if (id.empty() || id.size() > 24 || id[0] < 'a' || id[0] > 'z') {
    return false;
  }
  return std::all_of(id.begin(), id.end(), [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
  });
}

// The shape of a habit key; the reader's own rules (reserved words, gauges) come after.
bool key_shape_ok(std::string_view key) {
  if (key.empty() || key.size() > pb::memory::kMaxHabitKeyBytes || key[0] < 'a' || key[0] > 'z') {
    return false;
  }
  return std::all_of(key.begin(), key.end(), [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
  });
}

inline constexpr std::array<std::string_view, 3> kUnitNames = {"minutes", "count", "yes/no"};
inline constexpr std::array<std::string_view, 2> kKindNames = {"good", "bad"};
inline constexpr std::array<std::string_view, 2> kRoutineNames = {"full", "short"};
inline constexpr std::array<std::string_view, 2> kCountingNames = {"days", "total"};
inline constexpr std::array<std::string_view, 3> kSignalNames = {"checkin", "priority_kept",
                                                                 "sleep_hours"};

Text read_text(Shape& shape, JsonVariantConst value, const std::string& where,
               std::size_t max_chars) {
  Text out;
  if (const auto object = shape.object(value, where, {"en", "fr"})) {
    out.en = shape.text((*object)["en"], Shape::join(where, "en"), 1, max_chars).value_or("");
    out.fr = shape.text((*object)["fr"], Shape::join(where, "fr"), 1, max_chars).value_or("");
  }
  return out;
}

void read_habits(Shape& shape, JsonVariantConst value, Profile& profile) {
  if (!value.is<JsonArrayConst>()) {
    shape.bad("habits", value.isNull() ? "is missing" : "must be a list");
    return;
  }
  const JsonArrayConst list = value.as<JsonArrayConst>();
  if (list.size() < 1 || list.size() > pb::memory::kMaxHabits) {
    shape.bad("habits", "must hold 1 to 12 habits");
    return;
  }
  std::size_t index = 0;
  for (JsonVariantConst item : list) {
    const std::string where = Shape::at("habits", index++);
    const auto object = shape.object(item, where, {"key", "label", "unit", "kind", "step"});
    if (!object) {
      continue;
    }
    pb::memory::HabitDef habit;
    if (const auto key = shape.text((*object)["key"], Shape::join(where, "key"), 1, 24)) {
      if (key_shape_ok(*key)) {
        habit.key = *key;
      } else {
        shape.bad(Shape::join(where, "key"),
                  "must be 1 to 24 of a-z, 0-9 and _, and start with a letter");
      }
    }
    habit.label = shape.text((*object)["label"], Shape::join(where, "label"), 1, 32).value_or("");
    if (const auto unit = shape.one_of((*object)["unit"], Shape::join(where, "unit"), kUnitNames)) {
      habit.unit = static_cast<pb::memory::HabitUnit>(*unit);
    }
    if (const auto kind = shape.one_of((*object)["kind"], Shape::join(where, "kind"), kKindNames)) {
      habit.bad = *kind == 1;
    }
    habit.step = shape.integer((*object)["step"], Shape::join(where, "step"), 0, 120).value_or(0);
    profile.habits.push_back(std::move(habit));
  }
}

void read_weekend(Shape& shape, JsonVariantConst value, Profile& profile) {
  if (!value.is<JsonArrayConst>()) {
    shape.bad("weekend_days", value.isNull() ? "is missing" : "must be a list");
    return;
  }
  std::size_t index = 0;
  for (JsonVariantConst item : value.as<JsonArrayConst>()) {
    const std::string where = Shape::at("weekend_days", index++);
    if (const auto day = shape.one_of(item, where, kDayNames)) {
      if (profile.weekend[*day]) {
        shape.bad(where, "names a day twice");
      }
      profile.weekend[*day] = true;
    }
  }
}

void read_modes(Shape& shape, JsonVariantConst value, Profile& profile) {
  const auto modes = shape.object(value, "modes", {"weekday", "weekend", "camping"});
  if (!modes) {
    return;
  }
  for (std::size_t i = 0; i < kModeCount; ++i) {
    const std::string where = Shape::join("modes", kModeNames[i]);
    const auto mode = shape.object((*modes)[kModeNames[i]], where, {"budget_minutes", "routine"});
    if (!mode) {
      continue;
    }
    profile.modes[i].budget_minutes =
        shape
            .integer((*mode)["budget_minutes"], Shape::join(where, "budget_minutes"), 0,
                     kMaxBudgetMinutes)
            .value_or(0);
    if (const auto routine =
            shape.one_of((*mode)["routine"], Shape::join(where, "routine"), kRoutineNames)) {
      profile.modes[i].routine = static_cast<Routine>(*routine);
    }
  }
}

void read_amounts(Shape& shape, JsonVariantConst value, const std::string& where, int lowest,
                  Target& target) {
  const auto amounts = shape.object(value, where, {"weekday", "weekend", "camping"});
  if (!amounts) {
    return;
  }
  if (amounts->size() == 0) {
    shape.bad(where, "must give an amount for at least one mode");
  }
  for (std::size_t i = 0; i < kModeCount; ++i) {
    if (has(*amounts, kModeNames[i])) {
      target.amounts[i] =
          shape.integer((*amounts)[kModeNames[i]], Shape::join(where, kModeNames[i]), lowest, 1440);
    }
  }
}

// `must` = the field has to be there.
std::optional<int> optional_integer(Shape& shape, JsonObjectConst object, const char* key,
                                    const std::string& where, int low, int high, bool must) {
  if (!has(object, key)) {
    if (must) {
      shape.bad(Shape::join(where, key), "is missing");
    }
    return std::nullopt;
  }
  return shape.integer(object[key], Shape::join(where, key), low, high);
}

void read_targets(Shape& shape, JsonVariantConst value, bool limits, Profile& profile) {
  const std::string name = limits ? "limits" : "goals";
  if (!value.is<JsonArrayConst>()) {
    shape.bad(name, value.isNull() ? "is missing" : "must be a list");
    return;
  }
  std::size_t index = 0;
  for (JsonVariantConst item : value.as<JsonArrayConst>()) {
    const std::string where = Shape::at(name, index++);
    const auto object = limits ? shape.object(item, where, {"habit", "amounts", "days_per_week"})
                               : shape.object(item, where,
                                              {"habit", "signal", "count", "amounts",
                                               "days_per_week", "minutes_each"});
    if (!object) {
      continue;
    }
    Target target;
    target.limit = limits;
    const bool has_habit = has(*object, "habit");
    const bool has_signal = !limits && has(*object, "signal");
    if (has_habit == has_signal) {
      shape.bad(where, limits ? "must name a habit" : "must name a habit or a signal, not both");
    }
    if (has_habit) {
      if (const auto key = shape.text((*object)["habit"], Shape::join(where, "habit"), 1, 24)) {
        if (key_shape_ok(*key)) {
          target.habit = *key;
        } else {
          shape.bad(Shape::join(where, "habit"), "is not a habit key");
        }
      }
    }
    if (has_signal) {
      if (const auto signal =
              shape.one_of((*object)["signal"], Shape::join(where, "signal"), kSignalNames)) {
        target.signal = static_cast<Signal>(*signal + 1);
      }
    }
    if (!limits) {
      if (const auto counting =
              shape.one_of((*object)["count"], Shape::join(where, "count"), kCountingNames)) {
        target.counting = static_cast<Counting>(*counting);
      }
      target.minutes_each =
          optional_integer(shape, *object, "minutes_each", where, 0, kMaxMinutesEach, false);
    }
    read_amounts(shape, (*object)["amounts"], Shape::join(where, "amounts"), limits ? 0 : 1,
                 target);
    target.days_per_week =
        optional_integer(shape, *object, "days_per_week", where, 1, 7, limits).value_or(0);
    (limits ? profile.limits : profile.goals).push_back(std::move(target));
  }
}

void read_consistency(Shape& shape, JsonVariantConst value) {
  const auto object = shape.object(value, "consistency", {"window_days", "weeks"});
  if (!object) {
    return;
  }
  const auto window = shape.integer((*object)["window_days"], "consistency.window_days", 1, 366);
  const auto weeks = shape.integer((*object)["weeks"], "consistency.weeks", 1, 52);
  if (window && *window != kWindowDays) {
    shape.bad("consistency.window_days", "must be 28 in this version");
  }
  if (weeks && *weeks != kWeeks) {
    shape.bad("consistency.weeks", "must be 4 in this version");
  }
}

// ---------------------------------------------------------------------------
// Rules that compare two fields.

std::string target_name(const Target& target) {
  return target.signal != Signal::None ? std::string(signal_name(target.signal)) : target.habit;
}

void check_target(const Profile& profile, const Target& target, const std::string& where,
                  std::vector<Problem>& problems) {
  const auto add = [&](const char* code, const std::string& field, const std::string& message) {
    problems.push_back(Problem{code, field.empty() ? where : where + "." + field, message});
  };
  const pb::memory::HabitDef* habit = nullptr;
  if (target.signal == Signal::None) {
    habit = find_habit(profile, target.habit);
    if (habit == nullptr) {
      add("unknown_habit", "habit", "\"" + target.habit + "\" is not in the list of habits");
      return;
    }
    if (target.limit != habit->bad) {
      add("wrong_kind", "habit",
          target.limit ? "a limit belongs to a habit to watch"
                       : "a goal belongs to a good habit; a habit to watch takes a limit");
      return;
    }
  }
  const bool minutes = habit != nullptr && habit->unit == pb::memory::HabitUnit::Minutes;
  const bool yes_no = habit != nullptr && habit->unit == pb::memory::HabitUnit::YesNo;
  const bool count = habit != nullptr && habit->unit == pb::memory::HabitUnit::Count;
  const bool total = target.counting == Counting::Total;

  if (total && target.days_per_week != 0) {
    add("bad_count", "days_per_week", "a total has no number of days a week");
  } else if (!total && target.days_per_week == 0) {
    add("bad_count", "days_per_week", "counted in days: say on how many days a week");
  }
  if (total && (yes_no || habit == nullptr)) {
    add("bad_count", "count",
        "a yes/no habit and a signal are counted in days, they cannot be totalled");
  }

  for (std::size_t mode = 0; mode < kModeCount; ++mode) {
    if (!target.amounts[mode]) {
      continue;
    }
    const int amount = *target.amounts[mode];
    const std::string field = "amounts." + std::string(kModeNames[mode]);
    if (yes_no && amount != (target.limit ? 0 : 1)) {
      add("bad_amount", field,
          target.limit ? "a yes/no limit is 0" : "a yes/no goal is 1: done or not");
    } else if (count && amount > pb::memory::max_value(pb::memory::HabitUnit::Count)) {
      add("bad_amount", field, "a count is at most 99");
    } else if (target.signal == Signal::SleepHours && (amount < 6 || amount > 9)) {
      add("bad_amount", field, "a sleep goal is 6 to 9 hours, the reader's own scale");
    } else if ((target.signal == Signal::Checkin || target.signal == Signal::PriorityKept) &&
               amount != 1) {
      add("bad_amount", field, "this signal is 1 on a day it happened: the amount is 1");
    }
  }

  if (target.minutes_each && (minutes || target.signal == Signal::SleepHours)) {
    add("bad_minutes_each", "minutes_each",
        minutes ? "a habit in minutes already says how long it takes"
                : "sleep takes no time from the day's budget");
  }
  if (target.days_per_week > ordinary_open_days(profile, target)) {
    add("unreachable_days", "days_per_week",
        "asks for more days a week than a week without camping has open");
  }
}

void check_rules(const Profile& profile, std::vector<Problem>& problems) {
  // The list of habits: the same judge as the reader's own habit settings.
  std::vector<pb::memory::HabitDef> distinct;
  for (std::size_t i = 0; i < profile.habits.size(); ++i) {
    const bool twice = std::any_of(distinct.begin(), distinct.end(), [&](const auto& earlier) {
      return earlier.key == profile.habits[i].key;
    });
    if (twice) {
      problems.push_back(Problem{"duplicate_habit", Shape::at("habits", i) + ".key",
                                 "\"" + profile.habits[i].key + "\" is listed twice"});
    } else {
      distinct.push_back(profile.habits[i]);
    }
  }
  const std::string refused = pb::memory::check_habits(distinct);
  if (!refused.empty()) {
    problems.push_back(Problem{"bad_habit", "habits", refused});
  }

  if (profile.goals.size() + profile.limits.size() > kMaxTargets) {
    problems.push_back(Problem{"too_many_targets", "goals",
                               "a profile holds at most six goals and limits together"});
  }
  std::vector<std::string> seen;
  const auto each = [&](const std::vector<Target>& targets, const char* name) {
    for (std::size_t i = 0; i < targets.size(); ++i) {
      const std::string where = Shape::at(name, i);
      const std::string on = target_name(targets[i]);
      if (std::find(seen.begin(), seen.end(), on) != seen.end()) {
        problems.push_back(
            Problem{"duplicate_target", where, "\"" + on + "\" already has a goal or a limit"});
        continue;
      }
      seen.push_back(on);
      check_target(profile, targets[i], where, problems);
    }
  };
  each(profile.goals, "goals");
  each(profile.limits, "limits");

  // The budget is judged last, on a profile that is otherwise sound.
  if (!problems.empty()) {
    return;
  }
  for (std::size_t mode = 0; mode < kModeCount; ++mode) {
    int planned = 0;
    for (const Target& goal : profile.goals) {
      planned += planned_minutes(profile, goal, static_cast<Mode>(mode));
    }
    if (planned > profile.modes[mode].budget_minutes) {
      problems.push_back(Problem{"over_budget",
                                 "modes." + std::string(kModeNames[mode]) + ".budget_minutes",
                                 "the goals plan " + std::to_string(planned) +
                                     " minutes on such a day and the budget is " +
                                     std::to_string(profile.modes[mode].budget_minutes)});
    }
  }
}

}  // namespace

std::string_view signal_name(Signal signal) noexcept {
  return signal == Signal::None ? std::string_view{}
                                : kSignalNames[static_cast<std::size_t>(signal) - 1];
}

std::optional<Mode> mode_from_name(std::string_view name) noexcept {
  for (std::size_t i = 0; i < kModeCount; ++i) {
    if (kModeNames[i] == name) {
      return static_cast<Mode>(i);
    }
  }
  return std::nullopt;
}

const pb::memory::HabitDef* find_habit(const Profile& profile, std::string_view key) noexcept {
  for (const pb::memory::HabitDef& habit : profile.habits) {
    if (habit.key == key) {
      return &habit;
    }
  }
  return nullptr;
}

int ordinary_open_days(const Profile& profile, const Target& target) noexcept {
  const int weekend =
      static_cast<int>(std::count(profile.weekend.begin(), profile.weekend.end(), true));
  int open = 0;
  if (target.amounts[static_cast<std::size_t>(Mode::Weekday)]) {
    open += 7 - weekend;
  }
  if (target.amounts[static_cast<std::size_t>(Mode::Weekend)]) {
    open += weekend;
  }
  return open == 0 ? 7 : open;
}

int planned_minutes(const Profile& profile, const Target& target, Mode mode) noexcept {
  const std::optional<int>& amount = target.amounts[static_cast<std::size_t>(mode)];
  if (target.limit || !amount) {
    return 0;
  }
  const pb::memory::HabitDef* habit = find_habit(profile, target.habit);
  if (habit != nullptr && habit->unit == pb::memory::HabitUnit::Minutes) {
    return *amount;
  }
  return *amount * target.minutes_each.value_or(0);
}

std::string habit_setup_arguments(const Profile& profile) {
  JsonDocument doc;
  JsonArray list = doc["habits"].to<JsonArray>();
  for (const pb::memory::HabitDef& habit : profile.habits) {
    JsonObject item = list.add<JsonObject>();
    item["key"] = habit.key;
    item["label"] = habit.label;
    item["unit"] = pb::memory::unit_name(habit.unit);
    item["kind"] = habit.bad ? "bad" : "good";
    item["step"] = habit.step;
  }
  std::string text;
  serializeJson(doc, text);
  return text;
}

std::string digest_hex(std::string_view bytes) {
  return pb::mcp::to_hex(pb::mcp::Sha256::hash(bytes));
}

Checked check_profile(std::string_view bytes) {
  Checked out;
  const auto refuse = [&](const char* code, std::string message) {
    out.problems.push_back(Problem{code, "", std::move(message)});
    return out;
  };
  if (bytes.size() > kMaxProfileBytes) {
    return refuse("too_large", "a profile is at most " + std::to_string(kMaxProfileBytes) +
                                   " bytes; this one is " + std::to_string(bytes.size()));
  }
  const std::string strict = StrictJson(bytes).check();
  if (!strict.empty()) {
    return refuse("not_json", strict);
  }
  JsonDocument document;
  const DeserializationError error = deserializeJson(
      document, bytes.data(), bytes.size(), DeserializationOption::NestingLimit(kMaxDepth + 2));
  if (error) {
    return refuse("not_json", error.c_str());
  }
  if (!document.is<JsonObjectConst>()) {
    return refuse("bad_shape", "a profile is one JSON object");
  }
  const JsonVariantConst format = document["format"];
  if (!format.is<const char*>() ||
      format.as<JsonString>() != JsonString(kFormat.data(), kFormat.size())) {
    return refuse("bad_format", "format must be exactly \"" + std::string(kFormat) + "\"");
  }

  Shape shape(out.problems);
  Profile profile;
  const JsonObjectConst root = document.as<JsonObjectConst>();
  (void)shape.object(root, "",
                     {"format", "id", "name", "summary", "habits", "weekend_days", "modes", "goals",
                      "limits", "consistency", "x"});
  if (const auto id = shape.text(root["id"], "id", 1, 24)) {
    if (id_ok(*id)) {
      profile.id = *id;
    } else {
      shape.bad("id", "must be 1 to 24 of a-z, 0-9 and -, and start with a letter");
    }
  }
  profile.name = read_text(shape, root["name"], "name", 32);
  profile.summary = read_text(shape, root["summary"], "summary", 160);
  read_habits(shape, root["habits"], profile);
  read_weekend(shape, root["weekend_days"], profile);
  read_modes(shape, root["modes"], profile);
  read_targets(shape, root["goals"], false, profile);
  read_targets(shape, root["limits"], true, profile);
  read_consistency(shape, root["consistency"]);
  if (has(root, "x") && !root["x"].is<JsonObjectConst>()) {
    shape.bad("x", "must be an object; the reader ignores what it holds");
  }
  if (!out.problems.empty()) {
    return out;  // rules that compare fields need every field
  }

  check_rules(profile, out.problems);
  if (out.problems.empty()) {
    out.profile = std::move(profile);
  }
  return out;
}

}  // namespace pb::profile
