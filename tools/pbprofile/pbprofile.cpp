// pbprofile: the Pocket Habit profile judge and engine on a computer.
//
//   pbprofile check FILE...        is each file a valid pocket-habit-profile/1? (exit 1 if not)
//   pbprofile habits FILE          the profile's habit list, as arguments for pb_habit_setup
//   pbprofile standing SCENARIO    what the engine computes for a scenario, as JSON
//   pbprofile scenario SCENARIO... compare with each scenario's `expected` (exit 1 if they differ)
//   pbprofile contract DIR         run a contract folder: its expected.json against the judge
//   pbprofile presets DIR          run a presets folder (Loop 028): valid, invalid, scenarios
//   pbprofile today DIR DAY        the profile in use in a folder laid out as the reader's card
//                                  (the newest valid file of Areas/Habits/profiles/), and what that
//                                  day asks, the notes being read by the reader's own history code
//   pbprofile card DIR FILE DAY [FIRST]  the same day for a candidate profile, not yet on the card
//
// It reads files and prints; it writes nothing and talks to nothing. A prototype
// (Loop 026): the firmware does not contain it.
#include <ArduinoJson.h>

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "folder_note_store.hpp"
#include "pb/profile/engine.hpp"
#include "pb/profile/profile.hpp"
#include "pb/profile/store.hpp"

namespace {

namespace fs = std::filesystem;
using pb::profile::Checked;

std::optional<std::string> read_file(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return std::nullopt;
  }
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::string codes_of(const Checked& checked) {
  std::set<std::string> codes;
  for (const pb::profile::Problem& problem : checked.problems) {
    codes.insert(problem.code);
  }
  std::string out;
  for (const std::string& code : codes) {
    out += (out.empty() ? "" : " ") + code;
  }
  return out;
}

void print_problems(const Checked& checked) {
  for (const pb::profile::Problem& problem : checked.problems) {
    std::printf("  %s%s%s: %s\n", problem.code.c_str(), problem.where.empty() ? "" : " at ",
                problem.where.c_str(), problem.message.c_str());
  }
}

int check(const std::vector<std::string>& files) {
  int refused = 0;
  for (const std::string& file : files) {
    const std::optional<std::string> bytes = read_file(file);
    if (!bytes) {
      std::printf("cannot read %s\n", file.c_str());
      ++refused;
      continue;
    }
    const Checked checked = pb::profile::check_profile(*bytes);
    if (checked.ok()) {
      std::printf("valid    %s  %zu bytes  sha256 %s\n", file.c_str(), bytes->size(),
                  pb::profile::digest_hex(*bytes).c_str());
    } else {
      std::printf("refused  %s\n", file.c_str());
      print_problems(checked);
      ++refused;
    }
  }
  return refused == 0 ? 0 : 1;
}

int habits(const std::string& file) {
  const std::optional<std::string> bytes = read_file(file);
  const Checked checked = pb::profile::check_profile(bytes.value_or(""));
  if (!bytes || !checked.profile) {
    std::printf("refused  %s\n", file.c_str());
    print_problems(checked);
    return 1;
  }
  JsonDocument doc;
  deserializeJson(doc, pb::profile::habit_setup_arguments(*checked.profile));
  std::string text;
  serializeJsonPretty(doc, text);
  std::printf("%s\n", text.c_str());
  return 0;
}

// "path.key" followed by what is said of it.
std::string below(const std::string& path, const std::string& key, std::string_view said) {
  std::string out = path;
  out += '.';
  out += key;
  out += said;
  return out;
}

// Every place where `actual` is not what `expected` says.
void differences(JsonVariantConst expected, JsonVariantConst actual, const std::string& path,
                 std::vector<std::string>& out) {
  if (expected.is<JsonObjectConst>() && actual.is<JsonObjectConst>()) {
    for (JsonPairConst pair : expected.as<JsonObjectConst>()) {
      const std::string key(pair.key().c_str(), pair.key().size());
      if (actual[key].isNull() && !pair.value().isNull()) {
        out.push_back(below(path, key, ": missing"));
      } else {
        differences(pair.value(), actual[key], below(path, key, ""), out);
      }
    }
    for (JsonPairConst pair : actual.as<JsonObjectConst>()) {
      const std::string key(pair.key().c_str(), pair.key().size());
      if (expected[key].isNull()) {
        out.push_back(below(path, key, ": not expected"));
      }
    }
    return;
  }
  if (expected.is<JsonArrayConst>() && actual.is<JsonArrayConst>()) {
    const JsonArrayConst left = expected.as<JsonArrayConst>();
    const JsonArrayConst right = actual.as<JsonArrayConst>();
    if (left.size() != right.size()) {
      out.push_back(path + ": " + std::to_string(left.size()) + " expected, " +
                    std::to_string(right.size()) + " computed");
      return;
    }
    for (std::size_t i = 0; i < left.size(); ++i) {
      std::string name = path + "[" + std::to_string(i) + "]";
      const char* on = left[i]["habit"] | left[i]["signal"] | "";
      if (*on != '\0') {
        name += std::string("(") + on + ")";
      }
      differences(left[i], right[i], name, out);
    }
    return;
  }
  if (expected != actual) {
    std::string want;
    std::string got;
    serializeJson(expected, want);
    serializeJson(actual, got);
    out.push_back(path + ": expected " + want + ", computed " + got);
  }
}

// The standing of one scenario file; "" in `error` when computed.
std::string standing_of(const fs::path& scenario, const fs::path& profile_dir, std::string& error,
                        JsonDocument* expected) {
  const std::optional<std::string> json = read_file(scenario);
  if (!json) {
    error = "cannot read " + scenario.string();
    return {};
  }
  pb::profile::History history;
  pb::profile::Day today = 0;
  std::string profile_file;
  error = pb::profile::read_scenario(*json, history, today, profile_file);
  if (!error.empty()) {
    return {};
  }
  const fs::path base = profile_dir.empty() ? scenario.parent_path().parent_path() : profile_dir;
  const std::optional<std::string> bytes = read_file(base / profile_file);
  const Checked checked = pb::profile::check_profile(bytes.value_or(""));
  if (!bytes || !checked.profile) {
    error = "the scenario's profile " + (base / profile_file).string() +
            " is not valid: " + codes_of(checked);
    return {};
  }
  if (expected != nullptr) {
    JsonDocument whole;
    deserializeJson(whole, *json);
    expected->set(whole["expected"]);
  }
  return pb::profile::standing_json(
      pb::profile::compute_standing(*checked.profile, history, today));
}

// 0 when the engine reaches the scenario's expected object.
int scenario(const fs::path& file, const fs::path& profile_dir) {
  std::string error;
  JsonDocument expected;
  const std::string computed = standing_of(file, profile_dir, error, &expected);
  if (!error.empty()) {
    std::printf("ERROR    %s: %s\n", file.filename().string().c_str(), error.c_str());
    return 1;
  }
  JsonDocument actual;
  deserializeJson(actual, computed);
  std::vector<std::string> found;
  differences(expected.as<JsonVariantConst>(), actual.as<JsonVariantConst>(), "expected", found);
  if (found.empty()) {
    std::printf("reached  %s\n", file.filename().string().c_str());
    return 0;
  }
  std::printf("DIFFERS  %s\n", file.filename().string().c_str());
  for (const std::string& line : found) {
    std::printf("  %s\n", line.c_str());
  }
  return 1;
}

std::vector<fs::path> json_files(const fs::path& folder) {
  std::vector<fs::path> files;
  std::error_code ignored;
  for (const fs::directory_entry& entry : fs::directory_iterator(folder, ignored)) {
    if (entry.path().extension() == ".json") {
      files.push_back(entry.path());
    }
  }
  std::sort(files.begin(), files.end());
  return files;
}

// One file against the verdict a contract gives it. `code` "" means valid.
int verdict(const fs::path& file, const std::string& name, const std::string& code) {
  const std::optional<std::string> bytes = read_file(file);
  if (!bytes) {
    std::printf("MISSING  %s\n", name.c_str());
    return 1;
  }
  const Checked checked = pb::profile::check_profile(*bytes);
  const std::string codes = codes_of(checked);
  if (code.empty() ? checked.ok() : (!checked.ok() && codes == code)) {
    std::printf("as said  %-44s %s\n", name.c_str(), code.empty() ? "valid" : code.c_str());
    return 0;
  }
  std::printf("DIFFERS  %-44s said %s, judged %s\n", name.c_str(),
              code.empty() ? "valid" : code.c_str(), checked.ok() ? "valid" : codes.c_str());
  print_problems(checked);
  return 1;
}

// expected.json of a folder: {"valid": [file...], "invalid": {file: {"code": ...}}}.
int folder(const fs::path& dir, bool with_scenarios) {
  const std::optional<std::string> text = read_file(dir / "expected.json");
  JsonDocument expected;
  if (!text || deserializeJson(expected, *text)) {
    std::printf("cannot read %s\n", (dir / "expected.json").string().c_str());
    return 2;
  }
  int wrong = 0;
  int judged = 0;
  for (JsonVariantConst name : expected["valid"].as<JsonArrayConst>()) {
    const std::string file = name.as<std::string>();
    wrong += verdict(dir / file, file, "");
    ++judged;
  }
  for (JsonPairConst pair : expected["invalid"].as<JsonObjectConst>()) {
    const std::string file(pair.key().c_str(), pair.key().size());
    wrong += verdict(dir / file, file, pair.value()["code"] | "");
    ++judged;
  }
  // A file nobody gave a verdict for would be an example that tests nothing.
  for (const char* sub : {"", "valid", "invalid", "examples/valid", "examples/invalid"}) {
    for (const fs::path& file : json_files(dir / sub)) {
      const std::string name = fs::relative(file, dir).generic_string();
      bool known = !expected["invalid"][name].isNull();
      for (JsonVariantConst item : expected["valid"].as<JsonArrayConst>()) {
        known = known || item == name;
      }
      const bool profile =
          read_file(file).value_or("").find("pocket-habit-profile") != std::string::npos;
      if (!known && profile && name != "expected.json" &&
          name.find("schema") == std::string::npos) {
        std::printf("NO VERDICT  %s\n", name.c_str());
        ++wrong;
      }
    }
  }
  int scenarios = 0;
  if (with_scenarios) {
    for (const fs::path& file : json_files(dir / "scenarios")) {
      wrong += scenario(file, dir);
      ++scenarios;
    }
  }
  std::printf("%s: %d profile(s) judged, %d scenario(s) computed, %d difference(s)\n",
              dir.string().c_str(), judged, scenarios, wrong);
  return wrong == 0 ? 0 : 1;
}

int usage() {
  std::fprintf(stderr,
               "usage: pbprofile check FILE... | habits FILE | standing SCENARIO |\n"
               "       pbprofile scenario SCENARIO... | contract DIR | presets DIR |\n"
               "       pbprofile today CARD_DIR YYYY-MM-DD |\n"
               "       pbprofile card CARD_DIR PROFILE YYYY-MM-DD [FIRST-DAY-IN-USE]\n");
  return 2;
}

// The day computed from a profile and a folder laid out as the reader's card. The
// notes are read by the reader's own history code; nothing else is asked.
int print_day(const std::string& folder, const pb::profile::Profile& profile,
              pb::profile::Day since, pb::profile::Day today) {
  pb::memory::FolderNoteStore store{fs::path(folder)};
  // The reader's history code takes a calendar date: the engine's own text, YYYY-MM-DD.
  const std::string date = pb::profile::day_text(today);
  pb::memory::LocalStamp stamp;
  const char* const first = date.data();
  if (date.size() != 10 || std::from_chars(first, first + 4, stamp.year).ec != std::errc{} ||
      std::from_chars(first + 5, first + 7, stamp.month).ec != std::errc{} ||
      std::from_chars(first + 8, first + 10, stamp.day).ec != std::errc{}) {
    return 2;
  }
  const pb::memory::HabitHistory reader =
      pb::memory::build_history(store, stamp, pb::memory::kMaxHistoryDays, true);
  pb::profile::History history;
  pb::profile::read_history(reader, history);
  history.in_use_since = since;
  for (const pb::memory::HabitDef& habit : profile.habits) {
    const bool tracked =
        std::any_of(reader.habits.begin(), reader.habits.end(),
                    [&](const pb::memory::HabitDef& on_card) { return on_card.key == habit.key; });
    if (!tracked) {
      std::fprintf(stderr, "pbprofile: the card does not track `%s` yet: it will never be noted\n",
                   habit.key.c_str());
    }
  }
  std::fprintf(stderr, "pbprofile: %zu note(s) read, %zu day(s) with an entry, in use since %s\n",
               reader.notes_read, history.days.size(), pb::profile::day_text(since).c_str());
  JsonDocument doc;
  deserializeJson(
      doc, pb::profile::standing_json(pb::profile::compute_standing(profile, history, today)));
  std::string text;
  serializeJsonPretty(doc, text);
  std::printf("%s\n", text.c_str());
  return 0;
}

int bad_card_arguments() {
  std::fprintf(stderr,
               "pbprofile: needs a folder laid out as the reader's card, a day such as 2027-06-17, "
               "and a first\n"
               "day in use that is not after it (given, or read from a file named "
               "profile-YYYY-MM-DD-hhmm.json)\n");
  return 2;
}

// A candidate profile against a card: what that day would ask.
int card(const std::string& folder, const std::string& profile_file, const std::string& today_text,
         const std::string& since_text) {
  const std::optional<std::string> bytes = read_file(profile_file);
  const Checked checked = pb::profile::check_profile(bytes.value_or(""));
  if (!bytes || !checked.profile) {
    std::printf("refused  %s\n", profile_file.c_str());
    print_problems(checked);
    return 1;
  }
  const std::optional<pb::profile::Day> today = pb::profile::parse_day(today_text);
  std::optional<pb::profile::Day> since = pb::profile::parse_day(since_text);
  if (since_text.empty()) {
    if (const auto stamp =
            pb::profile::parse_profile_name(fs::path(profile_file).filename().string())) {
      since = stamp->day;
    }
  }
  if (!today || !since || *since > *today || !fs::is_directory(folder)) {
    return bad_card_arguments();
  }
  return print_day(folder, *checked.profile, *since, *today);
}

// The profile in use on a card that day, as the reader would pick it, and the day.
int today(const std::string& folder, const std::string& today_text) {
  const std::optional<pb::profile::Day> day = pb::profile::parse_day(today_text);
  if (!day || !fs::is_directory(folder)) {
    return bad_card_arguments();
  }
  pb::memory::FolderNoteStore store{fs::path(folder)};
  const pb::profile::Selection selection = pb::profile::select_profile(store, *day);
  for (const pb::profile::PassedOver& file : selection.passed_over) {
    std::fprintf(stderr, "pbprofile: passed over %s (%s)\n", file.path.c_str(), file.code.c_str());
  }
  if (selection.other_files > 0) {
    std::fprintf(stderr, "pbprofile: %zu other file(s) in %s are not named as profiles\n",
                 selection.other_files, std::string(pb::profile::kProfilesFolder).c_str());
  }
  if (!selection.in_use) {
    std::fprintf(stderr,
                 "pbprofile: no profile is in use on this card: Pocket Habit as it is today\n");
    return 1;
  }
  std::fprintf(stderr, "pbprofile: in use %s  %zu bytes  sha256 %s\n",
               selection.in_use->path.c_str(), selection.in_use->bytes,
               selection.in_use->sha256.c_str());
  return print_day(folder, selection.in_use->profile, selection.in_use->in_use_since, *day);
}

}  // namespace

int main(int argc, char** argv) {
  const std::vector<std::string> args(argv + 1, argv + argc);
  if (args.size() < 2) {
    return usage();
  }
  const std::string& command = args[0];
  const std::vector<std::string> rest(args.begin() + 1, args.end());
  if (command == "check") {
    return check(rest);
  }
  if (command == "habits" && rest.size() == 1) {
    return habits(rest[0]);
  }
  if (command == "standing" && rest.size() == 1) {
    std::string error;
    const std::string computed = standing_of(rest[0], {}, error, nullptr);
    if (!error.empty()) {
      std::fprintf(stderr, "pbprofile: %s\n", error.c_str());
      return 1;
    }
    std::printf("%s\n", computed.c_str());
    return 0;
  }
  if (command == "scenario") {
    int wrong = 0;
    for (const std::string& file : rest) {
      wrong += scenario(file, {});
    }
    return wrong == 0 ? 0 : 1;
  }
  if (command == "today" && rest.size() == 2) {
    return today(rest[0], rest[1]);
  }
  if (command == "card" && (rest.size() == 3 || rest.size() == 4)) {
    return card(rest[0], rest[1], rest[2], rest.size() == 4 ? rest[3] : std::string());
  }
  if ((command == "contract" || command == "presets") && rest.size() == 1) {
    return folder(rest[0], true);
  }
  return usage();
}
