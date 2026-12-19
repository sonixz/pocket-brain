// Host unit tests for pb_profile: the judge of pocket-habit-profile/1 and the engine.
// Usage: test_profile <contracts/pocket-habit-profile/1> <contracts/reader-mcp/1>
// SPDX-License-Identifier: MIT
#include <ArduinoJson.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

#include "folder_note_store.hpp"
#include "memory_note_store.hpp"
#include "pb/mcp/server.hpp"
#include "pb/memory/engine.hpp"
#include "pb/memory/habit_tools.hpp"
#include "pb/memory/habits.hpp"
#include "pb/profile/engine.hpp"
#include "pb/profile/profile.hpp"
#include "pb/profile/store.hpp"

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool condition, const char* expression, const char* file, int line) {
  ++g_checks;
  if (!condition) {
    ++g_failures;
    std::fprintf(stderr, "FAIL %s:%d: %s\n", file, line, expression);
  }
}

#define CHECK(expr) check((expr), #expr, __FILE__, __LINE__)

using namespace pb::profile;
namespace fs = std::filesystem;

std::string read_file(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::string codes_of(const Checked& checked) {
  std::set<std::string> codes;
  for (const Problem& problem : checked.problems) {
    codes.insert(problem.code);
  }
  std::string out;
  for (const std::string& code : codes) {
    out += (out.empty() ? "" : " ") + code;
  }
  return out;
}

Day day(const char* text) {
  const std::optional<Day> parsed = parse_day(text);
  CHECK(parsed.has_value());
  return parsed.value_or(0);
}

// A profile for the engine's tests. Budgets: a weekday plans 20 + 10 + 10 x 1 = 40
// of 60, a weekend day 30 + 20 = 50 of 90, a camping day 30 of 30.
const char* const kProfile = R"({
 "format": "pocket-habit-profile/1", "id": "tests",
 "name": {"en": "Tests", "fr": "Tests"}, "summary": {"en": "For the tests.", "fr": "Pour les tests."},
 "habits": [
  {"key": "reading", "label": "Reading", "unit": "minutes", "kind": "good", "step": 10},
  {"key": "walk", "label": "Walk", "unit": "minutes", "kind": "good", "step": 10},
  {"key": "pushups", "label": "Push-ups", "unit": "count", "kind": "good", "step": 0},
  {"key": "family", "label": "Family", "unit": "yes/no", "kind": "good", "step": 0},
  {"key": "alcohol", "label": "Alcohol", "unit": "count", "kind": "bad", "step": 0}],
 "weekend_days": ["sat", "sun"],
 "modes": {"weekday": {"budget_minutes": 60, "routine": "full"},
           "weekend": {"budget_minutes": 90, "routine": "full"},
           "camping": {"budget_minutes": 30, "routine": "short"}},
 "goals": [
  {"habit": "reading", "count": "days", "amounts": {"weekday": 20, "weekend": 30}, "days_per_week": 5},
  {"habit": "walk", "count": "total", "amounts": {"weekday": 10, "weekend": 20, "camping": 30}},
  {"habit": "pushups", "count": "days", "amounts": {"weekday": 10}, "days_per_week": 3, "minutes_each": 1},
  {"signal": "checkin", "count": "days", "amounts": {"weekday": 1, "weekend": 1, "camping": 1}, "days_per_week": 7},
  {"signal": "priority_kept", "count": "days", "amounts": {"weekday": 1}, "days_per_week": 4}],
 "limits": [{"habit": "alcohol", "amounts": {"weekday": 0, "weekend": 2}, "days_per_week": 5}],
 "consistency": {"window_days": 28, "weeks": 4}
})";
enum : std::size_t { kReading, kWalk, kPushups, kCheckin, kPriority, kAlcohol };

Profile test_profile() {
  const Checked checked = check_profile(kProfile);
  CHECK(checked.ok());
  return checked.profile.value_or(Profile{});
}

DayEntry on(const char* date, std::vector<std::pair<std::string, int>> values, int checkins = 0,
            std::optional<int> kept = std::nullopt) {
  DayEntry entry;
  entry.day = day(date);
  entry.values = std::move(values);
  entry.checkins = checkins;
  entry.kept = kept;
  return entry;
}

// Reading done (30 minutes: enough on a weekday and on a weekend day) on each of
// `count` days from `first`.
void read_on(History& history, const char* first, int count) {
  for (int i = 0; i < count; ++i) {
    DayEntry entry;
    entry.day = day(first) + i;
    entry.values = {{"reading", 30}};
    history.days.push_back(entry);
  }
}

// ---------------------------------------------------------------------------

void test_strict_text() {
  const auto code = [](const std::string& text) { return codes_of(check_profile(text)); };
  CHECK(code("") == "not_json");
  CHECK(code("   ") == "not_json");
  CHECK(code("{") == "not_json");
  CHECK(code("{}") == "bad_format");
  CHECK(code("{} ") == "bad_format");
  CHECK(code("{}x") == "not_json");
  CHECK(code("{}{}") == "not_json");
  CHECK(code("[]") == "bad_shape");
  CHECK(code("\"pocket-habit-profile/1\"") == "bad_shape");
  CHECK(code("null") == "bad_shape");
  CHECK(code("{'format':1}") == "not_json");
  CHECK(code("{format:1}") == "not_json");
  CHECK(code("{\"a\":1,}") == "not_json");
  CHECK(code("{\"a\":01}") == "not_json");
  CHECK(code("{\"a\":+1}") == "not_json");
  CHECK(code("{\"a\":1.}") == "not_json");
  CHECK(code("{\"a\":.5}") == "not_json");
  CHECK(code("{\"a\":1e}") == "not_json");
  CHECK(code("{\"a\":NaN}") == "not_json");
  CHECK(code("{\"a\":tru}") == "not_json");
  CHECK(code("{\"a\":\"\\x\"}") == "not_json");
  CHECK(code("{\"a\":\"\\u12\"}") == "not_json");
  CHECK(code("{\"a\":\"\t\"}") == "not_json");  // a raw tab inside a text
  CHECK(code("{\"a\":1,\"a\":2}") == "not_json");
  CHECK(code("{\"a\":{\"b\":1,\"b\":2}}") == "not_json");
  CHECK(code("{\"\\u0061\":1}") == "not_json");
  CHECK(code(std::string("{\"a\":\"\xC3\"}")) == "not_json");              // cut sequence
  CHECK(code(std::string("{\"a\":\"\xC0\xAF\"}")) == "not_json");          // overlong
  CHECK(code(std::string("{\"a\":\"\xED\xA0\x80\"}")) == "not_json");      // a surrogate
  CHECK(code(std::string("{\"a\":\"\xF4\x90\x80\x80\"}")) == "not_json");  // past U+10FFFF
  CHECK(code(std::string("\xEF\xBB\xBF{}")) == "not_json");
  // What strict JSON does allow gets past the text and is judged as a profile.
  CHECK(code("{\"a\":[1,-2,3.5,1e3,2E-2,true,false,null,\"\\u00e9\\n\",{}]}") == "bad_format");
  CHECK(code(std::string("{\"a\":\"\xC3\xA9\xE2\x82\xAC\xF0\x9F\x99\x82\"}")) == "bad_format");
  CHECK(code(" \t\r\n{\"format\":\"pocket-habit-profile/1\"}\n") == "bad_shape");
  CHECK(code("{\"format\":\"pocket-habit-profile/1 \"}") == "bad_format");
  CHECK(code("{\"format\":null}") == "bad_format");
  // Depth: eight levels pass the text, nine do not.
  const auto nested = [](int levels) {
    std::string text;
    for (int i = 0; i < levels; ++i) {
      text += "{\"n\":";
    }
    text += "1";
    return text + std::string(static_cast<std::size_t>(levels), '}');
  };
  CHECK(code(nested(static_cast<int>(kMaxDepth))) == "bad_format");
  CHECK(code(nested(static_cast<int>(kMaxDepth) + 1)) == "not_json");
  CHECK(code(std::string(kMaxProfileBytes + 1, ' ')) == "too_large");
  CHECK(code(std::string(kMaxProfileBytes, ' ')) == "not_json");
}

void test_examples(const fs::path& contract) {
  JsonDocument expected;
  CHECK(!deserializeJson(expected, read_file(contract / "expected.json")));
  std::size_t valid = 0;
  for (JsonVariantConst name : expected["valid"].as<JsonArrayConst>()) {
    const std::string bytes = read_file(contract / name.as<std::string>());
    const Checked checked = check_profile(bytes);
    CHECK(checked.ok());
    CHECK(!bytes.empty() && checked.profile.has_value());
    if (checked.profile) {
      // The list a profile carries is one today's reader takes as it is.
      CHECK(pb::memory::check_habits(checked.profile->habits).empty());
      CHECK(digest_hex(bytes).size() == 64);
    }
    ++valid;
  }
  // One valid example is written with all four kinds of JSON space. A checkout that
  // rewrote its line ends would quietly stop testing the carriage return.
  CHECK(read_file(contract / "examples/valid/written-otherwise.json").find('\r') !=
        std::string::npos);
  std::set<std::string> codes;
  std::size_t invalid = 0;
  for (JsonPairConst pair : expected["invalid"].as<JsonObjectConst>()) {
    const std::string bytes = read_file(contract / pair.key().c_str());
    const Checked checked = check_profile(bytes);
    const std::string code = pair.value()["code"] | "";
    CHECK(!bytes.empty());
    CHECK(!checked.ok());
    CHECK(!checked.profile.has_value());  // a refused profile gives nothing to use
    CHECK(codes_of(checked) == code);     // its rule, and no other
    if (codes_of(checked) != code) {
      std::fprintf(stderr, "  %s: said %s, judged %s\n", pair.key().c_str(), code.c_str(),
                   codes_of(checked).c_str());
    }
    for (const Problem& problem : checked.problems) {
      CHECK(!problem.message.empty());
    }
    codes.insert(code);
    ++invalid;
  }
  CHECK(valid >= 6);
  CHECK(invalid >= 20);
  CHECK(codes.size() == 15);  // every code the judge can give has an example
}

void test_rules() {
  const Profile profile = test_profile();
  CHECK(profile.habits.size() == 5 && profile.goals.size() == 5 && profile.limits.size() == 1);
  CHECK(profile.weekend[5] && profile.weekend[6] && !profile.weekend[0] && !profile.weekend[4]);
  CHECK(profile.modes[2].budget_minutes == 30 && profile.modes[2].routine == Routine::Short);
  CHECK(profile.goals[kReading].amounts[0] == 20 && profile.goals[kReading].amounts[1] == 30);
  CHECK(!profile.goals[kReading].amounts[2]);  // paused in camping
  CHECK(profile.goals[kCheckin].signal == Signal::Checkin && profile.goals[kCheckin].habit.empty());
  CHECK(profile.limits[0].limit && profile.limits[0].counting == Counting::Days);
  CHECK(find_habit(profile, "walk") != nullptr && find_habit(profile, "run") == nullptr);

  CHECK(ordinary_open_days(profile, profile.goals[kReading]) == 7);
  CHECK(ordinary_open_days(profile, profile.goals[kPushups]) == 5);
  Target camping_only = profile.goals[kWalk];
  camping_only.amounts = {std::nullopt, std::nullopt, 30};
  CHECK(ordinary_open_days(profile, camping_only) == 7);  // "7 when that is 0"
  Target weekend_only = profile.goals[kWalk];
  weekend_only.amounts = {std::nullopt, 20, std::nullopt};
  CHECK(ordinary_open_days(profile, weekend_only) == 2);

  CHECK(planned_minutes(profile, profile.goals[kReading], Mode::Weekday) == 20);
  CHECK(planned_minutes(profile, profile.goals[kReading], Mode::Camping) == 0);
  CHECK(planned_minutes(profile, profile.goals[kPushups], Mode::Weekday) == 10);  // 10 x 1 minute
  CHECK(planned_minutes(profile, profile.goals[kCheckin], Mode::Weekday) == 0);   // no minutes_each
  CHECK(planned_minutes(profile, profile.limits[0], Mode::Weekend) == 0);         // T3

  // The budget: equal passes, one minute over does not, in each mode.
  const std::string text = kProfile;
  const auto with = [&](const std::string& from, const std::string& to) {
    std::string changed = text;
    const std::size_t at = changed.find(from);
    CHECK(at != std::string::npos);
    changed.replace(at, from.size(), to);
    return codes_of(check_profile(changed));
  };
  CHECK(with("\"budget_minutes\": 60", "\"budget_minutes\": 40").empty());
  CHECK(with("\"budget_minutes\": 60", "\"budget_minutes\": 39") == "over_budget");
  CHECK(with("\"budget_minutes\": 90", "\"budget_minutes\": 50").empty());
  CHECK(with("\"budget_minutes\": 90", "\"budget_minutes\": 49") == "over_budget");
  CHECK(with("\"budget_minutes\": 30", "\"budget_minutes\": 29") == "over_budget");
  CHECK(with("\"minutes_each\": 1", "\"minutes_each\": 3").empty());  // 20 + 10 + 30 = 60
  CHECK(with("\"minutes_each\": 1", "\"minutes_each\": 4") == "over_budget");
  // As many days a week as are open pass; one more does not.
  CHECK(with("\"days_per_week\": 3", "\"days_per_week\": 5").empty());
  CHECK(with("\"days_per_week\": 3", "\"days_per_week\": 6") == "unreachable_days");
  // A longer weekend leaves fewer weekdays: the priority's 4 days fit in 4, not in 3.
  CHECK(with("\"sat\", \"sun\"", "\"fri\", \"sat\", \"sun\"").empty());
  CHECK(with("\"sat\", \"sun\"", "\"thu\", \"fri\", \"sat\", \"sun\"") == "unreachable_days");

  // The identity of a profile is the SHA-256 of its bytes, nothing else.
  CHECK(digest_hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  CHECK(digest_hex(text) != digest_hex(text + "\n"));

  // The list for the reader's pb_habit_setup tool.
  JsonDocument arguments;
  CHECK(!deserializeJson(arguments, habit_setup_arguments(profile)));
  CHECK(arguments["habits"].size() == 5);
  CHECK(arguments["habits"][0]["key"] == "reading" && arguments["habits"][0]["step"] == 10);
  CHECK(arguments["habits"][3]["unit"] == "yes/no" && arguments["habits"][3]["kind"] == "good");
  CHECK(arguments["habits"][4]["kind"] == "bad");
}

void test_days() {
  CHECK(day("2000-01-01") == 10957);  // days are counted from 1970-01-01
  CHECK(day("2027-06-14") + 3 == day("2027-06-17"));
  CHECK(day("2028-03-01") - day("2028-02-28") == 2);  // a leap year
  CHECK(day("2027-03-01") - day("2027-02-28") == 1);
  CHECK(day_of_week(day("2027-06-14")) == 0);  // a Monday
  CHECK(day_of_week(day("2027-06-17")) == 3);
  CHECK(day_of_week(day("2027-06-20")) == 6);
  CHECK(day_of_week(day("2026-12-18")) == 4);  // a Friday
  CHECK(day_text(day("2027-12-31") + 1) == "2028-01-01");
  for (const char* bad :
       {"2027-02-29", "2027-13-01", "2027-00-10", "2027-06-31", "2027-6-17", "27-06-17",
        "2027/06/17", "2027-06-17 ", "", "1999-12-31", "2200-01-01", "2027-06-00", "20a7-06-17"}) {
    CHECK(!parse_day(bad).has_value());
  }
}

void test_modes() {
  const Profile profile = test_profile();
  History history;
  history.camping = {Period{day("2027-06-18"), day("2027-06-19")}, Period{day("2027-06-25"), {}}};
  DayEntry lived = on("2027-06-18", {});
  lived.mode = Mode::Weekday;  // noted as a weekday before the period was declared
  history.days.push_back(lived);
  CHECK(mode_of(profile, history, day("2027-06-17")) == Mode::Weekday);  // M4
  CHECK(mode_of(profile, history, day("2027-06-18")) == Mode::Weekday);  // M2 over M3
  CHECK(mode_of(profile, history, day("2027-06-19")) == Mode::Camping);  // M3 over M4, last day
  CHECK(mode_of(profile, history, day("2027-06-20")) == Mode::Weekend);  // the period is over
  CHECK(mode_of(profile, history, day("2027-06-24")) == Mode::Weekday);
  CHECK(mode_of(profile, history, day("2027-06-25")) == Mode::Camping);  // until switched back
  CHECK(mode_of(profile, history, day("2027-09-30")) == Mode::Camping);
  CHECK(mode_of(profile, history, day("2027-06-12")) == Mode::Weekend);  // a Saturday
  CHECK(mode_of(profile, history, day("2027-06-14")) == Mode::Weekday);  // a Monday
}

// One ordinary Thursday, four days into a profile: every kind of target at once.
void test_a_day() {
  const Profile profile = test_profile();
  History history;
  history.in_use_since = day("2027-06-14");  // Monday
  history.days = {
      on("2027-06-14", {{"reading", 20}, {"walk", 0}, {"pushups", 9}, {"alcohol", 0}}, 1, 1),
      on("2027-06-15", {{"reading", 19}, {"alcohol", 1}}, 0, 0),
      on("2027-06-17", {{"reading", 25}, {"walk", 15}, {"pushups", 10}}, 2, 2),
  };
  const Standing s = compute_standing(profile, history, day("2027-06-17"));
  CHECK(s.mode == Mode::Weekday && s.budget_minutes == 60);
  CHECK(s.planned_minutes == 40);  // 20 + 10 + 10 x 1; the signals take no time
  CHECK(s.logged_minutes == 50);   // 25 + 15 + 10 x 1
  CHECK(s.noted_days_7 == 3 && s.noted_days_28 == 3);
  CHECK(s.targets.size() == 6);

  const TargetStanding& reading = s.targets[kReading];
  CHECK(reading.open && reading.amount == 20 && reading.noted && reading.value == 25 &&
        reading.done);
  CHECK(reading.week_open_days == 7 && reading.week_needed_days == 5);
  CHECK(reading.week_done_days == 2 && !reading.week_reached);  // 20 is done, 19 is not
  CHECK(reading.rhythm_open_days == 4 && reading.rhythm_done_days == 2);
  CHECK(reading.weeks_kept == 0 && reading.weeks_of == 0);
  CHECK(reading.state == State::Building && !reading.returned);

  const TargetStanding& walk = s.targets[kWalk];
  CHECK(walk.open && walk.amount == 10 && walk.value == 15 && walk.done);
  CHECK(walk.week_open_days == 7 && walk.week_target == 90 && walk.week_done == 15);
  CHECK(walk.rhythm_open_days == 4 && walk.rhythm_done_days == 1);  // a logged zero is not done
  CHECK(walk.rhythm_done == 15 && walk.rhythm_target == 40);
  CHECK(walk.state == State::Building);

  const TargetStanding& pushups = s.targets[kPushups];
  CHECK(pushups.done && pushups.week_open_days == 5 && pushups.week_needed_days == 3);
  CHECK(pushups.week_done_days == 1);  // 9 of 10 is not done
  CHECK(pushups.rhythm_open_days == 4 && pushups.rhythm_done_days == 1);

  const TargetStanding& checkin = s.targets[kCheckin];
  CHECK(checkin.noted && checkin.value == 1 && checkin.done);           // two check-ins are still 1
  CHECK(checkin.week_needed_days == 7 && checkin.week_done_days == 2);  // Tuesday holds none
  CHECK(checkin.rhythm_open_days == 4 && checkin.rhythm_done_days == 2);

  const TargetStanding& priority = s.targets[kPriority];
  CHECK(priority.done && priority.value == 1);
  CHECK(priority.week_open_days == 5 && priority.week_needed_days == 4);
  CHECK(priority.week_done_days == 2);  // "partly" on Monday counts, "no" on Tuesday does not
  CHECK(priority.rhythm_done_days == 2);

  const TargetStanding& alcohol = s.targets[kAlcohol];
  CHECK(alcohol.open && alcohol.amount == 0 && !alcohol.noted && !alcohol.done);
  CHECK(alcohol.week_open_days == 7 && alcohol.week_needed_days == 5);
  CHECK(alcohol.week_done_days == 1);  // Monday's 0; Wednesday and today are not noted (G8)
  CHECK(alcohol.rhythm_open_days == 3 && alcohol.rhythm_done_days == 1);  // today is left out
  CHECK(alcohol.state == State::Building);

  // The same day as JSON: a target that is not noted shows no value.
  JsonDocument doc;
  CHECK(!deserializeJson(doc, standing_json(s)));
  CHECK(doc["date"] == "2027-06-17" && doc["mode"] == "weekday");
  CHECK(doc["budget"]["logged_minutes"] == 50 && doc["showed_up"]["days_7"] == 3);
  CHECK(doc["targets"][0]["habit"] == "reading" && doc["targets"][0]["count"] == "days");
  CHECK(doc["targets"][0]["week"]["needed_days"] == 5 &&
        doc["targets"][0]["week"]["target"].isNull());
  CHECK(doc["targets"][1]["count"] == "total" && doc["targets"][1]["week"]["target"] == 90);
  CHECK(doc["targets"][1]["rhythm"]["done"] == 15 &&
        doc["targets"][1]["week"]["needed_days"].isNull());
  CHECK(doc["targets"][3]["signal"] == "checkin" && doc["targets"][3]["habit"].isNull());
  CHECK(doc["targets"][5]["kind"] == "limit" && doc["targets"][5]["today"]["value"].isNull());
  CHECK(doc["targets"][5]["today"]["amount"] == 0 && doc["targets"][5]["state"] == "building");
}

// A camping week-end that begins on Friday, in a profile that began on Tuesday.
void test_paused_days_and_first_day() {
  const Profile profile = test_profile();
  History history;
  history.in_use_since = day("2027-06-15");  // Tuesday
  history.camping = {Period{day("2027-06-18"), day("2027-06-20")}};
  history.days = {
      on("2027-06-14", {{"reading", 60}, {"walk", 50}}),  // the day before the profile
      on("2027-06-15", {{"reading", 20}, {"walk", 10}}), on("2027-06-16", {{"walk", 5}}),
      on("2027-06-18", {{"reading", 40}, {"walk", 30}}),  // reading has no camping amount
      on("2027-06-19", {{"reading", 30}, {"walk", 0}}),
  };
  const Standing s = compute_standing(profile, history, day("2027-06-19"));
  CHECK(s.mode == Mode::Camping && s.budget_minutes == 30);
  CHECK(s.planned_minutes == 30);  // the walk; reading and push-ups are paused
  CHECK(s.logged_minutes == 0);    // the 30 minutes read are on a goal that is not open today

  const TargetStanding& walk = s.targets[kWalk];
  CHECK(walk.open && walk.amount == 30 && walk.noted && walk.value == 0 && !walk.done);
  CHECK(walk.week_open_days == 6);  // Monday is before the first day in use
  CHECK(walk.week_target == 120);   // 3 x 10 on weekdays, 3 x 30 in camping
  CHECK(walk.week_done == 45);      // 10 + 5 + 30 + 0; Monday's 50 are not the profile's
  CHECK(walk.rhythm_open_days == 4 && walk.rhythm_done_days == 3);
  CHECK(walk.rhythm_done == 45 && walk.rhythm_target == 60);
  CHECK(walk.state == State::Building && !walk.returned);

  const TargetStanding& reading = s.targets[kReading];
  CHECK(!reading.open && !reading.done);
  CHECK(reading.week_open_days == 3 && reading.week_needed_days == 3);  // ceil(5 x 3 / 7)
  CHECK(reading.week_done_days == 1);  // Friday's 40 minutes open no day (G9)
  CHECK(reading.rhythm_open_days == 3 && reading.rhythm_done_days == 1);
  CHECK(reading.state == State::Building);
  JsonDocument doc;
  CHECK(!deserializeJson(doc, standing_json(s)));
  CHECK(doc["targets"][0]["today"]["open"] == false &&
        doc["targets"][0]["today"]["noted"] == false);
  CHECK(doc["targets"][0]["today"]["value"].isNull() &&
        doc["targets"][0]["today"]["amount"].isNull());

  // Four open days of an ordinary seven: 5 days a week become 3, not 4 and not 2.
  History short_week;
  short_week.in_use_since = day("2027-06-01");
  short_week.camping = {Period{day("2027-06-18"), day("2027-06-20")}};
  const Standing thursday = compute_standing(profile, short_week, day("2027-06-17"));
  CHECK(thursday.targets[kReading].week_open_days == 4);
  CHECK(thursday.targets[kReading].week_needed_days == 3);
  // The week's target of a total counts every open day of the week, the ones to come too.
  CHECK(thursday.targets[kWalk].week_open_days == 7 && thursday.targets[kWalk].week_target == 130);
}

// A week is reached at its number, not one short of it.
void test_week_reached() {
  const Profile profile = test_profile();
  const Day sunday = day("2027-06-20");
  History history;
  history.in_use_since = day("2027-05-03");
  // The walk asks 5 x 10 + 2 x 20 = 90 minutes this week; reading asks 5 done days.
  history.days = {on("2027-06-14", {{"walk", 40}, {"reading", 20}}),
                  on("2027-06-15", {{"walk", 30}, {"reading", 20}}),
                  on("2027-06-16", {{"reading", 20}}), on("2027-06-17", {{"reading", 20}}),
                  on("2027-06-20", {{"walk", 19}, {"reading", 29}})};
  Standing s = compute_standing(profile, history, sunday);
  CHECK(s.targets[kWalk].week_target == 90 && s.targets[kWalk].week_done == 89);
  CHECK(!s.targets[kWalk].week_reached);
  CHECK(s.targets[kReading].week_needed_days == 5 && s.targets[kReading].week_done_days == 4);
  CHECK(!s.targets[kReading].week_reached);  // Sunday asks for 30
  history.days.back().values = {{"walk", 20}, {"reading", 30}};
  s = compute_standing(profile, history, sunday);
  CHECK(s.targets[kWalk].week_done == 90 && s.targets[kWalk].week_reached);
  CHECK(s.targets[kReading].week_done_days == 5 && s.targets[kReading].week_reached);
  // The alcohol limit: 5 days within it are needed; an un-noted day is not one of them.
  history.days = {on("2027-06-14", {{"alcohol", 0}}), on("2027-06-15", {{"alcohol", 0}}),
                  on("2027-06-16", {{"alcohol", 0}}), on("2027-06-17", {{"alcohol", 1}}),
                  on("2027-06-19", {{"alcohol", 2}})};
  s = compute_standing(profile, history, sunday);
  CHECK(s.targets[kAlcohol].week_done_days == 4 && !s.targets[kAlcohol].week_reached);
  history.days.push_back(on("2027-06-20", {{"alcohol", 3}}));
  CHECK(!compute_standing(profile, history, sunday).targets[kAlcohol].week_reached);
  history.days.back().values = {{"alcohol", 2}};
  s = compute_standing(profile, history, sunday);
  CHECK(s.targets[kAlcohol].week_done_days == 5 && s.targets[kAlcohol].week_reached);
}

// The words. Today is Thursday 17 June 2027 unless said; the week began on Monday 14.
void test_states() {
  const Profile profile = test_profile();
  const Day today = day("2027-06-17");

  // Steady by the rate alone, met exactly: 20 done days of 28, 20 x 7 = 5 x 28.
  {
    History history;
    history.in_use_since = day("2027-05-03");
    read_on(history, "2027-05-24", 3);  // a week of 3: not kept
    read_on(history, "2027-05-31", 3);  // again
    read_on(history, "2027-06-07", 7);  // kept
    read_on(history, "2027-06-14", 7);  // this week, through Sunday
    const Standing s = compute_standing(profile, history, day("2027-06-20"));
    const TargetStanding& reading = s.targets[kReading];
    CHECK(reading.rhythm_open_days == 28 && reading.rhythm_done_days == 20);
    CHECK(reading.weeks_of == 4 && reading.weeks_kept == 1);
    CHECK(reading.state == State::Steady && !reading.returned);
    CHECK(reading.week_done_days == 7 && reading.week_reached);
    CHECK(s.noted_days_7 == 7 && s.noted_days_28 == 20);
    // The walk: nothing noted for seven open days and more.
    CHECK(s.targets[kWalk].state == State::Quiet);
  }
  // Steady by the weeks alone: three of the last four were kept, the 28 days are short.
  History weeks;
  weeks.in_use_since = day("2027-05-03");
  read_on(weeks, "2027-05-17", 5);
  read_on(weeks, "2027-05-24", 5);
  read_on(weeks, "2027-05-31", 5);
  weeks.days.push_back(on("2027-06-12", {{"reading", 5}}));  // noted, not done
  {
    const TargetStanding reading = compute_standing(profile, weeks, today).targets[kReading];
    CHECK(reading.rhythm_open_days == 27 &&
          reading.rhythm_done_days == 11);  // a morning: today is left out
    CHECK(reading.weeks_of == 4 && reading.weeks_kept == 3);
    CHECK(reading.state == State::Steady && !reading.returned);
    CHECK(reading.week_done_days == 0 && !reading.week_reached);
  }
  // One kept week fewer: building.
  {
    History history = weeks;
    history.days.erase(history.days.begin());  // 17 May is gone: that week holds 4
    const TargetStanding reading = compute_standing(profile, history, today).targets[kReading];
    CHECK(reading.weeks_kept == 2 && reading.state == State::Building);
  }
  // Quiet comes before steady: the seven days before today hold nothing.
  {
    History history = weeks;
    history.days.pop_back();  // the entry of 12 June
    const TargetStanding reading = compute_standing(profile, history, today).targets[kReading];
    CHECK(reading.weeks_kept == 3 && reading.state == State::Quiet && !reading.returned);
    // An entry seven days ago is inside the seven days; eight days ago is not.
    history.days.push_back(on("2027-06-10", {{"reading", 5}}));
    CHECK(compute_standing(profile, history, today).targets[kReading].state == State::Steady);
    history.days.back().day = day("2027-06-09");
    CHECK(compute_standing(profile, history, today).targets[kReading].state == State::Quiet);
    // Noted today: not quiet any more, and back.
    history.days.push_back(on("2027-06-17", {{"reading", 20}}));
    const TargetStanding back = compute_standing(profile, history, today).targets[kReading];
    CHECK(back.state == State::Steady && back.done && back.returned);
    CHECK(back.rhythm_open_days == 28);  // today is counted once it is done
  }
  // Fewer than three open days before today, none noted: not quiet. Exactly three: quiet.
  {
    History history = weeks;
    history.days.pop_back();
    history.camping = {Period{day("2027-06-10"), day("2027-06-14")}};  // 15 and 16 June are open
    TargetStanding reading = compute_standing(profile, history, today).targets[kReading];
    CHECK(reading.state == State::Steady);
    history.camping = {Period{day("2027-06-10"), day("2027-06-13")}};  // 14, 15 and 16 June
    reading = compute_standing(profile, history, today).targets[kReading];
    CHECK(reading.state == State::Quiet);
  }
  // Starting: fewer than three open days, today counted once it is done.
  {
    History history;
    history.in_use_since = day("2027-06-16");
    history.days = {on("2027-06-17", {{"reading", 20}})};
    TargetStanding reading = compute_standing(profile, history, today).targets[kReading];
    CHECK(reading.state == State::Starting && reading.done && !reading.returned);  // 2 open days
    history.in_use_since = day("2027-06-15");
    reading = compute_standing(profile, history, today).targets[kReading];
    // Three open days: building. Two open days behind are too few to come back from (C8).
    CHECK(reading.state == State::Building && reading.done && !reading.returned);
    history.days.clear();
    reading = compute_standing(profile, history, today).targets[kReading];
    CHECK(reading.state == State::Starting);  // today is not done: 2 open days
  }
  // Paused: no open day this week; a week with no open day is not one of the four.
  {
    History history;
    history.in_use_since = day("2027-05-03");
    history.camping = {Period{day("2027-06-07"), day("2027-06-20")}};
    read_on(history, "2027-05-17", 5);
    read_on(history, "2027-05-24", 5);
    read_on(history, "2027-05-31", 5);
    const Standing s = compute_standing(profile, history, today);
    const TargetStanding& reading = s.targets[kReading];
    CHECK(reading.week_open_days == 0 && !reading.week_reached && reading.state == State::Paused);
    CHECK(reading.weeks_of == 3 && reading.weeks_kept == 3);
    CHECK(!s.targets[kWalk].week_reached && s.targets[kWalk].state != State::Paused);
    CHECK(s.targets[kPushups].week_target == 0 && s.targets[kPushups].state == State::Paused);
  }
  // A week that began before the first day in use is not one of the four.
  {
    History history;
    history.in_use_since = day("2027-05-26");  // a Wednesday
    read_on(history, "2027-05-26", 23);
    const TargetStanding reading = compute_standing(profile, history, today).targets[kReading];
    CHECK(reading.weeks_of == 2 && reading.weeks_kept == 2);
    CHECK(reading.rhythm_open_days == 23 && reading.rhythm_done_days == 23);
  }
}

void test_returned() {
  const Profile profile = test_profile();
  const Day today = day("2027-06-17");
  History history;
  history.in_use_since = day("2027-05-03");
  read_on(history, "2027-05-17", 4);
  read_on(history, "2027-05-24", 5);
  read_on(history, "2027-05-31", 5);
  history.days.push_back(on("2027-06-17", {{"reading", 20}}));
  // Seven open days before today with nothing done, and today done.
  TargetStanding reading = compute_standing(profile, history, today).targets[kReading];
  CHECK(reading.state == State::Building && reading.done && reading.returned);
  // One of the seven was done: no return.
  history.days.push_back(on("2027-06-12", {{"reading", 30}}));  // a Saturday asks for 30
  reading = compute_standing(profile, history, today).targets[kReading];
  CHECK(!reading.returned);
  history.days.back().values = {{"reading", 29}};  // noted, not done: still a return
  CHECK(compute_standing(profile, history, today).targets[kReading].returned);
  history.days.back().values = {{"reading", 30}};
  // The eighth day back does not count.
  history.days.back().day = day("2027-06-09");
  CHECK(compute_standing(profile, history, today).targets[kReading].returned);
  history.days.back().day = day("2027-06-10");
  CHECK(!compute_standing(profile, history, today).targets[kReading].returned);
  // Not done today: nothing to say, whatever the days before.
  history.days.pop_back();
  history.days.pop_back();
  reading = compute_standing(profile, history, today).targets[kReading];
  CHECK(!reading.done && !reading.returned && reading.state == State::Quiet);

  // A goal open two days a week: its seven open days reach back 25 days.
  const Checked weekend = check_profile([] {
    std::string text = kProfile;
    const std::string from =
        "\"amounts\": {\"weekday\": 20, \"weekend\": 30}, \"days_per_week\": 5";
    text.replace(text.find(from), from.size(),
                 "\"amounts\": {\"weekend\": 30}, \"days_per_week\": 2");
    return text;
  }());
  CHECK(weekend.ok());
  History sparse;
  sparse.in_use_since = day("2027-04-05");
  sparse.days = {on("2027-05-23", {{"reading", 30}}), on("2027-06-19", {{"reading", 30}})};
  const Day saturday = day("2027-06-19");
  CHECK(!compute_standing(*weekend.profile, sparse, saturday).targets[kReading].returned);
  sparse.days[0].day = day("2027-05-22");  // the eighth open day back
  CHECK(compute_standing(*weekend.profile, sparse, saturday).targets[kReading].returned);

  // C8 as Loop 028 ruled it: at least seven open days behind. A profile in use for
  // seven days before today, none done, today done: back. For six days: not said.
  History young;
  young.in_use_since = day("2027-06-10");
  young.days = {on("2027-06-17", {{"reading", 20}})};
  reading = compute_standing(profile, young, today).targets[kReading];
  CHECK(reading.done && reading.state == State::Building && reading.returned);
  young.in_use_since = day("2027-06-11");
  reading = compute_standing(profile, young, today).targets[kReading];
  CHECK(reading.done && reading.state == State::Building && !reading.returned);
  young.in_use_since = day("2027-06-16");  // one open day behind
  reading = compute_standing(profile, young, today).targets[kReading];
  CHECK(reading.done && !reading.returned);
  // Seven open days behind, six of them hidden by a camping period: one is left.
  young.in_use_since = day("2027-06-10");
  young.camping = {Period{day("2027-06-10"), day("2027-06-15")}};
  reading = compute_standing(profile, young, today).targets[kReading];
  CHECK(reading.done && !reading.returned);

  // « Never while starting or paused » (C8), whatever the age of the profile and
  // whatever part of it was spent away: checked for every first day and every period.
  for (int age = 0; age <= 30; ++age) {
    for (int away = 0; away <= age; ++away) {
      History any;
      any.in_use_since = today - age;
      if (away > 0) {
        any.camping = {Period{today - away, today - 1}};
      }
      any.days = {on("2027-06-17", {{"reading", 20}})};
      const TargetStanding seen = compute_standing(profile, any, today).targets[kReading];
      CHECK(!seen.returned || (seen.state != State::Starting && seen.state != State::Paused));
      // Seven open days behind, none done, counted in the 28 days before today only.
      CHECK(seen.returned == (std::min(age, 28) - away >= 7));
    }
  }

  // Paused for the 28 days before today: no open day to come back from.
  History away;
  away.in_use_since = day("2027-05-03");
  away.camping = {Period{day("2027-05-20"), day("2027-06-16")}};
  away.days = {on("2027-06-17", {{"reading", 20}})};
  reading = compute_standing(profile, away, today).targets[kReading];
  CHECK(reading.done && reading.state != State::Starting && reading.state != State::Paused);
  CHECK(!reading.returned);
}

// The windows, to the day.
void test_windows() {
  const Profile profile = test_profile();
  const Day today = day("2027-06-17");
  History history;
  history.in_use_since = day("2027-04-05");
  history.days = {
      on("2027-05-20", {{"reading", 20}, {"walk", 7}}),   // 28 days before today
      on("2027-05-21", {{"reading", 20}, {"walk", 11}}),  // 27 days: the first of the 28
      on("2027-06-10", {{"reading", 20}}),                // 7 days before
      on("2027-06-11", {{"reading", 20}}),                // 6 days: the first of the 7
      on("2027-06-17", {{"reading", 20}, {"walk", 13}})};
  const Standing s = compute_standing(profile, history, today);
  CHECK(s.noted_days_7 == 2 && s.noted_days_28 == 4);
  CHECK(s.targets[kReading].rhythm_open_days == 28 && s.targets[kReading].rhythm_done_days == 4);
  CHECK(s.targets[kWalk].rhythm_done == 24 && s.targets[kWalk].rhythm_done_days == 2);
  // Entries from before the profile stay in the notes and add to nothing of the profile's.
  history.in_use_since = day("2027-06-11");
  const Standing later = compute_standing(profile, history, today);
  CHECK(later.noted_days_28 == 4);  // days noted belong to no goal (C6)
  CHECK(later.targets[kReading].rhythm_open_days == 7 &&
        later.targets[kReading].rhythm_done_days == 2);
  CHECK(later.targets[kWalk].rhythm_done == 13 && later.targets[kWalk].week_done == 13);
  // A history far longer than the engine looks at changes nothing and breaks nothing.
  History long_one;
  long_one.in_use_since = day("2025-01-01");
  read_on(long_one, "2025-01-01", 898);  // through today
  const TargetStanding reading = compute_standing(profile, long_one, today).targets[kReading];
  CHECK(reading.rhythm_done_days == 28 && reading.weeks_kept == 4 &&
        reading.state == State::Steady);
  // Entries after today are not today's business.
  long_one.days.push_back(on("2027-06-18", {{"walk", 500}}));
  CHECK(compute_standing(profile, long_one, today).targets[kWalk].week_done == 0);
}

void test_scenarios(const fs::path& contract) {
  std::size_t played = 0;
  std::error_code ignored;
  for (const fs::directory_entry& file : fs::directory_iterator(contract / "scenarios", ignored)) {
    if (file.path().extension() != ".json") {
      continue;
    }
    const std::string json = read_file(file.path());
    History history;
    Day today = 0;
    std::string profile_file;
    CHECK(read_scenario(json, history, today, profile_file).empty());
    const Checked checked = check_profile(read_file(contract / profile_file));
    CHECK(checked.ok());
    if (!checked.ok()) {
      continue;
    }
    JsonDocument whole;
    JsonDocument computed;
    CHECK(!deserializeJson(whole, json));
    CHECK(!deserializeJson(computed,
                           standing_json(compute_standing(*checked.profile, history, today))));
    const bool same = whole["expected"] == computed;
    CHECK(same);
    if (!same) {
      std::fprintf(stderr, "  %s: run `pbprofile scenario` on it for the differences\n",
                   file.path().filename().string().c_str());
    }
    ++played;
  }
  CHECK(played >= 10);

  History history;
  Day today = 0;
  std::string profile_file;
  CHECK(!read_scenario("[]", history, today, profile_file).empty());
  CHECK(!read_scenario(R"({"in_use_since":"2027-06-01"})", history, today, profile_file).empty());
  CHECK(
      !read_scenario(
           R"({"in_use_since":"2027-06-01","today":"2027-06-02","camping":[{"from":"2027-06-05","to":"2027-06-04"}]})",
           history, today, profile_file)
           .empty());
  CHECK(
      !read_scenario(
           R"({"in_use_since":"2027-06-01","today":"2027-06-02","days":[{"date":"2027-06-01","mode":"holiday"}]})",
           history, today, profile_file)
           .empty());
  CHECK(
      !read_scenario(
           R"({"in_use_since":"2027-06-01","today":"2027-06-02","days":[{"date":"2027-06-01","values":{"a":-1}}]})",
           history, today, profile_file)
           .empty());
  CHECK(
      read_scenario(
          R"({"in_use_since":"2027-06-01","today":"2027-06-02","profile":"p.json","camping":[{"from":"2027-06-05"}],"days":[{"date":"2027-06-01","mode":"camping","checkins":2,"kept":1,"sleep_hours":7,"values":{"a":0}}]})",
          history, today, profile_file)
          .empty());
  CHECK(profile_file == "p.json" && history.camping.size() == 1 && !history.camping[0].to);
  CHECK(history.days.size() == 1 && history.days[0].mode == Mode::Camping);
  CHECK(history.days[0].checkins == 2 && history.days[0].kept == 1 &&
        history.days[0].sleep_hours == 7);
  CHECK(history.days[0].values.size() == 1 && history.days[0].values[0].second == 0);
}

class FixedRandom : public pb::mcp::RandomSource {
 public:
  void fill(std::uint8_t* out, std::size_t size) override {
    for (std::size_t i = 0; i < size; ++i) {
      out[i] = static_cast<std::uint8_t>(next_++ * 29U + 7U);
    }
  }

 private:
  unsigned next_ = 1;
};

JsonDocument call(pb::mcp::McpServer& server, const pb::mcp::Principal& who,
                  const std::string& tool, const std::string& args) {
  const std::string body = R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":")" +
                           tool + R"(","arguments":)" + args + "}}";
  const pb::mcp::RpcResponse response = server.handle(pb::mcp::RpcRequest{body, "", "", "", &who});
  JsonDocument doc;
  deserializeJson(doc, response.body);
  return doc;
}

// The reader's own code, in memory: its habit settings tool takes the list of a
// profile, and the engine computes from what its summary tool answers. This is
// what a Hub paired with `habits` can do with RC5 and RC6 as they are.
void test_with_the_readers_tools() {
  using pb::memory::LocalStamp;
  const Profile profile = test_profile();
  pb::memory::MemoryNoteStore store;
  FixedRandom random;
  pb::memory::MemoryEngine engine(store, random);
  engine.rebuild();
  pb::mcp::McpServer server{pb::mcp::ServerInfo{}};
  pb::memory::register_habit_tools(
      server, engine, [] { return std::optional<LocalStamp>(LocalStamp{2027, 6, 17, 21, 0}); });
  const pb::mcp::Principal reader{
      "tk_R", "Pocket Hub", static_cast<std::uint8_t>(pb::mcp::kScopeRead | pb::mcp::kScopeHabits)};
  const pb::mcp::Principal owner_approved{
      "tk_W", "Pocket Hub",
      static_cast<std::uint8_t>(pb::mcp::kScopeRead | pb::mcp::kScopeHabits |
                                pb::mcp::kScopeWrite)};

  // Without `write` the reader refuses the list: read-only is the reader's rule, not the client's.
  const std::string list = habit_setup_arguments(profile);
  CHECK(call(server, reader, "pb_habit_setup", list)["result"]["isError"] == true);
  CHECK(store.files.empty());
  // With it, the list of the profile is taken as it is.
  const JsonDocument set = call(server, owner_approved, "pb_habit_setup", list);
  CHECK(set["result"]["isError"] == false);
  CHECK(store.files.size() == 1);
  const std::vector<pb::memory::HabitDef> in_use = pb::memory::load_habits(store);
  CHECK(in_use.size() == profile.habits.size());
  for (std::size_t i = 0; i < in_use.size() && i < profile.habits.size(); ++i) {
    CHECK(in_use[i].key == profile.habits[i].key && in_use[i].label == profile.habits[i].label);
    CHECK(in_use[i].unit == profile.habits[i].unit && in_use[i].bad == profile.habits[i].bad);
    CHECK(in_use[i].step == profile.habits[i].step);
  }

  // Four days as the reader itself writes them: day notes, a check-in, and a log by an agent.
  const auto day_note = [&](int day_of_month, std::vector<std::pair<std::string, int>> values,
                            std::optional<int> kept) {
    pb::memory::DayNote note;
    note.when = LocalStamp{2027, 6, day_of_month, 20, 30};
    note.values = std::move(values);
    note.kept = kept;
    if (kept) {
      note.priority = "reading";
    }
    CHECK(pb::memory::save_day_note(store, note, in_use).ok);
  };
  const auto checkin = [&](int day_of_month) {
    pb::memory::CheckIn entry;
    entry.when = LocalStamp{2027, 6, day_of_month, 7, 5};
    entry.gauges[0] = 7;
    entry.gauges[1] = 6;
    entry.gauges[2] = 8;
    CHECK(pb::memory::save_checkin(store, entry).ok);
  };
  day_note(14, {{"reading", 20}, {"walk", 0}, {"pushups", 9}, {"alcohol", 0}}, 1);
  checkin(14);
  day_note(15, {{"reading", 19}, {"alcohol", 1}}, 0);
  day_note(17, {{"reading", 25}, {"walk", 15}}, 2);
  checkin(17);
  engine.rebuild();
  CHECK(
      call(
          server, owner_approved, "pb_habit_log",
          R"({"values":{"pushups":10},"date":"2027-06-17","time":"18:00"})")["result"]["isError"] ==
      false);

  const JsonDocument summary =
      call(server, reader, "pb_habit_summary", R"({"days":28,"journal":false})");
  CHECK(summary["result"]["isError"] == false);
  std::string structured;
  serializeJson(summary["result"]["structuredContent"], structured);
  History history;
  history.in_use_since = day("2027-06-14");
  CHECK(read_summary(structured, history).empty());
  CHECK(history.days.size() == 3);  // 28 days asked, three hold something
  const Standing s = compute_standing(profile, history, day("2027-06-17"));
  // The same numbers as test_a_day, this time from the reader's own notes and tools.
  CHECK(s.planned_minutes == 40 && s.logged_minutes == 50);
  CHECK(s.noted_days_7 == 3 && s.noted_days_28 == 3);
  CHECK(s.targets[kReading].week_done_days == 2 && s.targets[kReading].value == 25);
  CHECK(s.targets[kWalk].week_done == 15 && s.targets[kWalk].rhythm_done_days == 1);
  CHECK(s.targets[kPushups].done && s.targets[kPushups].week_done_days == 1);
  CHECK(s.targets[kCheckin].week_done_days == 2 && s.targets[kCheckin].done);
  CHECK(s.targets[kPriority].week_done_days == 2 && s.targets[kPriority].done);
  CHECK(s.targets[kAlcohol].week_done_days == 1 && !s.targets[kAlcohol].noted);
  CHECK(s.targets[kAlcohol].rhythm_open_days == 3);

  // The same again with no tool and no JSON: the reader's own history, as a port to the
  // firmware would take it. Both routes give the same day, word for word.
  History direct;
  direct.in_use_since = history.in_use_since;
  read_history(pb::memory::build_history(store, LocalStamp{2027, 6, 17, 21, 0}, 28, true), direct);
  CHECK(direct.days.size() == 3);
  CHECK(standing_json(compute_standing(profile, direct, day("2027-06-17"))) == standing_json(s));
  // A day that holds nothing but a journal text is an entry (C6) when journals are read.
  CHECK(call(server, owner_approved, "pb_habit_log",
             R"({"journal":"A quiet day.","date":"2027-06-12","time":"20:00"})")["result"]
                                                                                ["isError"] ==
        false);
  read_history(pb::memory::build_history(store, LocalStamp{2027, 6, 17, 21, 0}, 28, true), direct);
  CHECK(direct.days.size() == 4);
  CHECK(compute_standing(profile, direct, day("2027-06-17")).noted_days_7 == 4);
  read_history(pb::memory::build_history(store, LocalStamp{2027, 6, 17, 21, 0}, 28, false), direct);
  CHECK(direct.days.size() == 3);  // without journals that day cannot be seen: a known limit

  CHECK(!read_summary("{}", history).empty());
  CHECK(!read_summary(R"({"days":[{"checkins":1}]})", history).empty());
  CHECK(!read_summary(R"({"days":[{"date":"2027-06-17","habits":{"reading":"long"}}]})", history)
             .empty());
}

// Every valid example of the contract, not one: its habit list goes through the
// reader's real settings tool, which refuses it without `write` and, with it,
// keeps exactly the list the profile carries.
void test_every_valid_list_with_the_readers_tool(const fs::path& contract) {
  using pb::memory::LocalStamp;
  JsonDocument expected;
  CHECK(!deserializeJson(expected, read_file(contract / "expected.json")));
  const pb::mcp::Principal reader{
      "tk_R", "Pocket Hub", static_cast<std::uint8_t>(pb::mcp::kScopeRead | pb::mcp::kScopeHabits)};
  const pb::mcp::Principal owner_approved{
      "tk_W", "Pocket Hub",
      static_cast<std::uint8_t>(pb::mcp::kScopeRead | pb::mcp::kScopeHabits |
                                pb::mcp::kScopeWrite)};
  std::size_t taken = 0;
  for (JsonVariantConst name : expected["valid"].as<JsonArrayConst>()) {
    const Checked checked = check_profile(read_file(contract / name.as<std::string>()));
    CHECK(checked.profile.has_value());
    if (!checked.profile) {
      continue;
    }
    const Profile& profile = *checked.profile;
    pb::memory::MemoryNoteStore store;
    FixedRandom random;
    pb::memory::MemoryEngine engine(store, random);
    engine.rebuild();
    pb::mcp::McpServer server{pb::mcp::ServerInfo{}};
    pb::memory::register_habit_tools(
        server, engine, [] { return std::optional<LocalStamp>(LocalStamp{2027, 6, 17, 21, 0}); });
    const std::string list = habit_setup_arguments(profile);
    CHECK(call(server, reader, "pb_habit_setup", list)["result"]["isError"] == true);
    CHECK(store.files.empty());
    CHECK(call(server, owner_approved, "pb_habit_setup", list)["result"]["isError"] == false);
    const std::vector<pb::memory::HabitDef> in_use = pb::memory::load_habits(store);
    CHECK(in_use.size() == profile.habits.size());
    for (std::size_t i = 0; i < in_use.size() && i < profile.habits.size(); ++i) {
      CHECK(in_use[i].key == profile.habits[i].key && in_use[i].label == profile.habits[i].label);
      CHECK(in_use[i].unit == profile.habits[i].unit && in_use[i].bad == profile.habits[i].bad);
      CHECK(in_use[i].step == profile.habits[i].step);
    }
    ++taken;
  }
  CHECK(taken >= 9);
}

// Which profile is in use: the newest file the judge accepts. A refused file changes
// nothing (criterion B-6), and picking a profile writes nothing (B-8).
void test_selection(const fs::path& contract) {
  // Names.
  const auto stamp = parse_profile_name("profile-2027-06-14-0900.json");
  CHECK(stamp && stamp->day == day("2027-06-14") && stamp->minute_of_day == 540 &&
        stamp->serial == 1);
  const auto second = parse_profile_name("profile-2027-06-14-2359-12.json");
  CHECK(second && second->minute_of_day == 1439 && second->serial == 12);
  CHECK(profile_file_name(*stamp) == "profile-2027-06-14-0900.json");
  CHECK(profile_file_name(*second) == "profile-2027-06-14-2359-12.json");
  CHECK(profile_file_name(ProfileStamp{day("2027-01-02"), 5, 2}) ==
        "profile-2027-01-02-0005-2.json");
  for (const char* bad : {"profile.json",
                          "profile-2027-06-14.json",
                          "profile-2027-06-14-0900.md",
                          "profile-2027-06-14-0900.JSON",
                          "Profile-2027-06-14-0900.json",
                          "profile-2027-06-31-0900.json",
                          "profile-2027-13-01-0900.json",
                          "profile-2027-06-14-2400.json",
                          "profile-2027-06-14-0960.json",
                          "profile-2027-06-14-09a0.json",
                          "profile-2027-06-14-0900-1.json",
                          "profile-2027-06-14-0900-0.json",
                          "profile-2027-06-14-0900-02.json",
                          "profile-2027-06-14-0900-100.json",
                          "profile-2027-06-14-0900-.json",
                          "profile-2027-06-14-0900_2.json",
                          "profile-2027-06-14-0900-2x.json",
                          "profile-2027-6-14-0900.json",
                          "profile-r000001.json",
                          "xprofile-2027-06-14-0900.json",
                          "profile-2027-06-14-0900.json.bak",
                          "a/profile-2027-06-14-0900.json",
                          "profile-2027-06-14-0900/2.json",
                          "profile-2027-06-14/0900.json",
                          ""}) {
    CHECK(!parse_profile_name(bad).has_value());
  }

  const std::string everyday = read_file(contract / "examples" / "valid" / "everyday.json");
  const std::string limits = read_file(contract / "examples" / "valid" / "limits-only.json");
  const std::string folder = std::string(kProfilesFolder) + "/";
  const Day today = day("2027-06-17");
  pb::memory::MemoryNoteStore store;

  // No folder, then a folder with nothing that is a profile: none in use.
  CHECK(!select_profile(store, today).in_use);
  store.files[folder + "notes.md"] = "not a profile\n";
  store.files[folder + "old/profile-2027-06-16-0900.json"] =
      everyday;  // a sub-folder is not looked at
  store.files["Areas/Habits/profile-2027-06-16-0900.json"] = everyday;  // nor the folder above
  Selection picked = select_profile(store, today);
  CHECK(!picked.in_use && picked.passed_over.empty() && picked.other_files == 2);

  // One valid profile: in use, since the day in its name.
  store.files[folder + "profile-2027-06-01-0900.json"] = everyday;
  picked = select_profile(store, today);
  CHECK(picked.in_use && picked.in_use->path == folder + "profile-2027-06-01-0900.json");
  CHECK(picked.in_use && picked.in_use->in_use_since == day("2027-06-01"));
  CHECK(picked.in_use && picked.in_use->sha256 == digest_hex(everyday) &&
        picked.in_use->bytes == everyday.size());
  CHECK(picked.in_use && picked.in_use->profile.id == "everyday" && picked.passed_over.empty());

  // Each refused example, put on the card as the newest file: the profile in use stays
  // in use, and the file is named with the code the contract gives it.
  JsonDocument expected;
  CHECK(!deserializeJson(expected, read_file(contract / "expected.json")));
  std::size_t tried = 0;
  for (JsonPairConst pair : expected["invalid"].as<JsonObjectConst>()) {
    const std::string newest = folder + "profile-2027-06-10-1200.json";
    store.files[newest] = read_file(contract / pair.key().c_str());
    picked = select_profile(store, today);
    CHECK(picked.in_use && picked.in_use->sha256 == digest_hex(everyday));
    CHECK(picked.in_use && picked.in_use->in_use_since == day("2027-06-01"));
    CHECK(picked.passed_over.size() == 1 && picked.passed_over[0].path == newest);
    CHECK(picked.passed_over.size() == 1 &&
          picked.passed_over[0].code == (pair.value()["code"] | ""));
    store.files.erase(newest);
    ++tried;
  }
  CHECK(tried >= 20);
  // With no profile before it, a refused file leaves none in use.
  {
    pb::memory::MemoryNoteStore alone;
    alone.files[folder + "profile-2027-06-10-1200.json"] = "{}";
    picked = select_profile(alone, today);
    CHECK(!picked.in_use && picked.passed_over.size() == 1 &&
          picked.passed_over[0].code == "bad_format");
  }

  // A newer valid profile takes over, and its own date starts the counts again (C9).
  store.files[folder + "profile-2027-06-15-0730.json"] = limits;
  picked = select_profile(store, today);
  CHECK(picked.in_use && picked.in_use->profile.id == "limits-only");
  CHECK(picked.in_use && picked.in_use->in_use_since == day("2027-06-15") &&
        picked.passed_over.empty());
  // The day before it was installed, the earlier one was in use; going back is a new file.
  picked = select_profile(store, day("2027-06-14"));
  CHECK(picked.in_use && picked.in_use->profile.id == "everyday");
  CHECK(picked.passed_over.size() == 1 && picked.passed_over[0].code == "not_yet");
  CHECK(!select_profile(store, day("2027-05-31")).in_use);  // before any profile
  // The same minute: the second file is the newer one; a later minute beats both.
  store.files[folder + "profile-2027-06-15-0730-2.json"] = everyday;
  picked = select_profile(store, today);
  CHECK(picked.in_use && picked.in_use->path == folder + "profile-2027-06-15-0730-2.json");
  store.files[folder + "profile-2027-06-15-0731.json"] = limits;
  picked = select_profile(store, today);
  CHECK(picked.in_use && picked.in_use->path == folder + "profile-2027-06-15-0731.json");
  // Two refused files above a good one: both are named, newest first, and older files are not
  // opened.
  store.files[folder + "profile-2027-06-16-0800.json"] = "{\"format\": \"pocket-habit-profile/2\"}";
  store.files[folder + "profile-2027-06-17-0800.json"] = std::string(kMaxProfileBytes + 1, ' ');
  store.files[folder + "profile-2027-05-01-0800.json"] = "never opened: an older file";
  picked = select_profile(store, today);
  CHECK(picked.in_use && picked.in_use->path == folder + "profile-2027-06-15-0731.json");
  CHECK(picked.passed_over.size() == 2);
  CHECK(picked.passed_over.size() == 2 && picked.passed_over[0].code == "too_large" &&
        picked.passed_over[1].code == "bad_format");
  CHECK(picked.other_files == 2 && !picked.folder_full);

  // Picking a profile changed nothing on the card.
  CHECK(store.replaced == 0);
  CHECK(store.files.count(folder + "profile-2027-06-17-0800.json") == 1);
  CHECK(store.files[folder + "profile-2027-06-01-0900.json"] == everyday);
  // The card is never asked for more than a profile may hold: a larger file is refused
  // by its size, not read into memory first.
  class Measuring : public pb::memory::MemoryNoteStore {
   public:
    pb::memory::StoreStatus read(std::string_view path, std::size_t max_bytes,
                                 std::string& out) override {
      most_asked = std::max(most_asked, max_bytes);
      return MemoryNoteStore::read(path, max_bytes, out);
    }
    std::size_t most_asked = 0;
  } measuring;
  measuring.files = store.files;
  picked = select_profile(measuring, today);
  CHECK(picked.in_use && picked.passed_over.size() == 2 &&
        picked.passed_over[0].code == "too_large");
  CHECK(measuring.most_asked == kMaxProfileBytes);
  // A store that lists more than it was asked for: a file of another folder is not a
  // profile, even under a name that would be one.
  class Sloppy : public pb::memory::MemoryNoteStore {
   public:
    pb::memory::StoreStatus list(std::string_view, std::size_t, std::size_t max_entries,
                                 std::vector<pb::memory::NoteInfo>& out) override {
      for (const auto& [path, text] : files) {
        if (out.size() < max_entries) {
          out.push_back(pb::memory::NoteInfo{path, text.size()});
        }
      }
      return pb::memory::StoreStatus::Ok;
    }
  } sloppy;
  sloppy.files[folder + "profile-2027-06-01-0900.json"] = everyday;
  sloppy.files["Areas/Habits/profilez/profile-2027-06-16-0900.json"] =
      limits;  // same length, newer
  picked = select_profile(sloppy, today);
  CHECK(picked.in_use && picked.in_use->profile.id == "everyday" && picked.other_files == 1);
  // A card that will not give a file: passed over, not a crash.
  class Unreadable : public pb::memory::MemoryNoteStore {
   public:
    pb::memory::StoreStatus read(std::string_view, std::size_t, std::string&) override {
      return pb::memory::StoreStatus::IoError;
    }
  } broken;
  broken.files[folder + "profile-2027-06-01-0900.json"] = everyday;
  picked = select_profile(broken, today);
  CHECK(!picked.in_use && picked.passed_over.size() == 1 &&
        picked.passed_over[0].code == "unreadable");
  // More files than are looked at: said, not hidden.
  pb::memory::MemoryNoteStore crowded;
  for (std::size_t i = 0; i < kMaxProfileFiles; ++i) {
    crowded.files[folder + "note-" + std::to_string(i) + ".md"] = "x";
  }
  CHECK(select_profile(crowded, today).folder_full);
}

// Offline, from a folder: the card of the MCP contract's habits fixture is written to
// a folder as a card would hold it; the profile is read from that folder, the notes by
// the reader's own history code. No server, no tool, no network (criterion B-5).
void test_on_a_folder(const fs::path& reader_mcp) {
  JsonDocument fixture;
  CHECK(!deserializeJson(fixture, read_file(reader_mcp / "fixtures" / "04-habits-read-only.json"),
                         DeserializationOption::NestingLimit(40)));
  const fs::path root =
      fs::temp_directory_path() / ("pb-profile-test-" + std::to_string(::getpid()));
  fs::remove_all(root);
  for (JsonPairConst file : fixture["card"].as<JsonObjectConst>()) {
    const fs::path path = root / file.key().c_str();
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << file.value().as<std::string>();
  }
  pb::memory::FolderNoteStore store{root};
  const std::string name = "Areas/Habits/profiles/profile-2026-12-15-0900.json";
  std::string bytes;
  CHECK(store.read(name, kMaxProfileBytes + 1, bytes) == pb::memory::StoreStatus::Ok);
  const Checked checked = check_profile(bytes);
  CHECK(checked.ok());
  if (checked.ok()) {
    History history;
    history.in_use_since = day("2026-12-15");  // the date in the file's name (a Tuesday)
    const pb::memory::HabitHistory reader =
        pb::memory::build_history(store, pb::memory::LocalStamp{2026, 12, 17, 9, 5}, 90, true);
    read_history(reader, history);
    CHECK(reader.habits.size() == 4 && history.days.size() == 2);
    // The reader would pick that same file, by its name, with the same first day in use.
    const Selection picked = select_profile(store, day("2026-12-17"));
    CHECK(picked.in_use && picked.in_use->path == name &&
          picked.in_use->sha256 == digest_hex(bytes));
    CHECK(picked.in_use && picked.in_use->in_use_since == history.in_use_since);
    const Standing s = compute_standing(*checked.profile, history, day("2026-12-17"));
    // Thursday morning: a check-in today, and yesterday's day note (30 minutes read, no alcohol).
    CHECK(s.mode == Mode::Weekday && s.budget_minutes == 30);
    CHECK(s.planned_minutes == 20 && s.logged_minutes == 0);
    CHECK(s.noted_days_7 == 2 && s.noted_days_28 == 2);
    CHECK(s.targets.size() == 2);
    const TargetStanding& reading = s.targets[0];
    CHECK(reading.open && reading.amount == 20 && !reading.noted && !reading.done);
    CHECK(reading.week_open_days == 6 && reading.week_needed_days == 5);  // Tuesday to Sunday
    CHECK(reading.week_done_days == 1 && !reading.week_reached);
    CHECK(reading.rhythm_open_days == 2 && reading.rhythm_done_days == 1);
    CHECK(reading.weeks_of == 0 && reading.state == State::Starting && !reading.returned);
    const TargetStanding& alcohol = s.targets[1];
    CHECK(alcohol.open && alcohol.amount == 0 && !alcohol.noted && !alcohol.done);
    CHECK(alcohol.week_open_days == 6 && alcohol.week_needed_days == 5 &&
          alcohol.week_done_days == 1);
    CHECK(alcohol.rhythm_open_days == 2 && alcohol.rhythm_done_days == 1);
    CHECK(alcohol.state == State::Starting);
  }
  // Nothing on the card was changed by reading it.
  std::size_t files = 0;
  for (const fs::directory_entry& entry : fs::recursive_directory_iterator(root)) {
    if (entry.is_regular_file()) {
      ++files;
      const std::string relative = fs::relative(entry.path(), root).generic_string();
      CHECK(read_file(entry.path()) == fixture["card"][relative].as<std::string>());
    }
  }
  CHECK(files == fixture["card"].size());
  fs::remove_all(root);
}

// The profile file in the card of the MCP contract's habits fixture is a real one.
void test_fixture_profile(const fs::path& reader_mcp) {
  JsonDocument fixture;
  CHECK(!deserializeJson(fixture, read_file(reader_mcp / "fixtures" / "04-habits-read-only.json"),
                         DeserializationOption::NestingLimit(40)));
  std::size_t found = 0;
  for (JsonPairConst file : fixture["card"].as<JsonObjectConst>()) {
    const std::string path = file.key().c_str();
    if (path.rfind("Areas/Habits/profiles/", 0) == 0) {
      CHECK(check_profile(file.value().as<std::string>()).ok());
      ++found;
    }
  }
  CHECK(found == 1);
}

// Damaged copies of a good profile: never a crash, never half a profile.
void test_damaged_bytes(const fs::path& contract) {
  const std::string good = read_file(contract / "examples" / "valid" / "everyday.json");
  CHECK(check_profile(good).ok());
  std::size_t accepted = 0;
  for (std::size_t length = 0; length < good.size(); ++length) {
    const Checked cut = check_profile(std::string_view(good).substr(0, length));
    CHECK(cut.ok() == cut.profile.has_value());
    accepted += cut.ok() ? 1U : 0U;
  }
  CHECK(accepted == 1);  // only the copy that lost its final line break
  std::uint32_t seed = 20261218U;
  const auto next = [&seed] {
    seed = seed * 1664525U + 1013904223U;
    return seed >> 8U;
  };
  std::size_t still_valid = 0;
  for (int round = 0; round < 4000; ++round) {
    std::string damaged = good;
    const std::size_t changes = 1 + next() % 3;
    for (std::size_t i = 0; i < changes; ++i) {
      const std::size_t at = next() % damaged.size();
      switch (next() % 4) {
        case 0:
          damaged[at] = static_cast<char>(next() % 256);
          break;
        case 1:
          damaged.erase(at, 1 + next() % 4);
          break;
        case 2:
          damaged.insert(at, 1, static_cast<char>(next() % 256));
          break;
        default:
          damaged.insert(at, damaged.substr(next() % damaged.size(), next() % 12));
          break;
      }
    }
    const Checked checked = check_profile(damaged);
    CHECK(checked.ok() == checked.profile.has_value());
    CHECK(checked.ok() == checked.problems.empty());
    if (checked.ok()) {
      ++still_valid;  // a changed label or number can still be a profile
      const Standing s = compute_standing(*checked.profile, History{}, day("2027-06-17"));
      CHECK(s.targets.size() == checked.profile->goals.size() + checked.profile->limits.size());
    }
  }
  CHECK(still_valid < 4000);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(
        stderr,
        "usage: test_profile <contracts/pocket-habit-profile/1> <contracts/reader-mcp/1>\n");
    return 2;
  }
  test_strict_text();
  test_examples(argv[1]);
  test_rules();
  test_days();
  test_modes();
  test_a_day();
  test_paused_days_and_first_day();
  test_week_reached();
  test_states();
  test_returned();
  test_windows();
  test_scenarios(argv[1]);
  test_with_the_readers_tools();
  test_every_valid_list_with_the_readers_tool(argv[1]);
  test_fixture_profile(argv[2]);
  test_on_a_folder(argv[2]);
  test_selection(argv[1]);
  test_damaged_bytes(argv[1]);
  std::printf("test_profile: %d checks, %d failures\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
