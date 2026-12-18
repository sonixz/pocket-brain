// Host unit tests for pb_memory: tokenizer, BM25 index, engine, tools, folder store.
// SPDX-License-Identifier: MIT
#include <ArduinoJson.h>
#include <stdlib.h>
#include <unistd.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "folder_note_store.hpp"
#include "pb/mcp/notebook_tools.hpp"
#include "pb/mcp/server.hpp"
#include "pb/memory/engine.hpp"
#include "pb/memory/habit_tools.hpp"
#include "pb/memory/habits.hpp"
#include "pb/memory/index.hpp"
#include "pb/memory/memory_tools.hpp"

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

using namespace pb::memory;

class CountingRandom : public pb::mcp::RandomSource {
 public:
  void fill(std::uint8_t* out, std::size_t size) override {
    for (std::size_t i = 0; i < size; ++i) {
      out[i] = static_cast<std::uint8_t>(next_++ * 37U + 11U);
    }
  }

 private:
  unsigned next_ = 1;
};

// In-memory store; records every path it is asked about.
class MapStore : public NoteStore, public NoteReplacer {
 public:
  StoreStatus list(std::string_view folder, std::size_t, std::size_t max_entries,
                   std::vector<NoteInfo>& out) override {
    const std::string prefix = std::string(folder) + "/";
    for (const auto& [path, text] : files) {
      if (path.rfind(prefix, 0) == 0 && out.size() < max_entries) {
        out.push_back(NoteInfo{path, text.size()});
      }
    }
    return StoreStatus::Ok;
  }
  StoreStatus read(std::string_view path, std::size_t max_bytes, std::string& out) override {
    seen.emplace_back(path);
    const auto found = files.find(std::string(path));
    if (found == files.end()) {
      return StoreStatus::NotFound;
    }
    if (found->second.size() > max_bytes) {
      return StoreStatus::TooLarge;
    }
    out = found->second;
    return StoreStatus::Ok;
  }
  StoreStatus create(std::string_view path, std::string_view content) override {
    seen.emplace_back(path);
    if (files.count(std::string(path)) != 0) {
      return StoreStatus::Exists;
    }
    files[std::string(path)] = std::string(content);
    return StoreStatus::Ok;
  }
  StoreStatus replace(std::string_view path, std::string_view content) override {
    ++replaced;
    files[std::string(path)] = std::string(content);
    return StoreStatus::Ok;
  }
  int replaced = 0;
  std::map<std::string, std::string> files;
  std::vector<std::string> seen;
};

void test_tokenizer() {
  const auto t = tokenize("The Quick-brown FOX, jumps! a b 42 l'été café");
  const std::vector<std::string> expected = {"quick", "brown", "fox", "jumps", "42", "été", "café"};
  CHECK(t == expected);
  CHECK(tokenize("").empty());
  CHECK(tokenize("le la les de des").empty());    // French stop words
  CHECK(tokenize(std::string(40, 'x')).empty());  // longer than kMaxTokenBytes
}

void test_index() {
  LexicalIndex index;
  CHECK(index.upsert("Projects/a.md", "Pocket Brain firmware", "esp32 mcp",
                     "Notes about the e-ink reader."));
  CHECK(index.upsert("Areas/b.md", "Garden", "", "Tomatoes need water. The firmware word once."));
  CHECK(index.upsert("Resources/c.md", "Recipes", "", "Bread, tomatoes and water."));
  auto hits = index.search("firmware", 10);
  CHECK(hits.size() == 2);
  CHECK(!hits.empty() && index.path_of(hits[0].doc) == "Projects/a.md");  // title weighs more
  hits = index.search("tomatoes water", 10);
  CHECK(hits.size() == 2);
  CHECK(index.search("unknownword", 10).empty());
  CHECK(index.search("", 10).empty());
  CHECK(index.search("firmware", 1).size() == 1);

  // Update replaces the old text; remove drops the note.
  CHECK(index.upsert("Areas/b.md", "Garden", "", "Only roses now."));
  CHECK(index.search("tomatoes", 10).size() == 1);
  CHECK(index.search("roses", 10).size() == 1);
  CHECK(index.remove("Areas/b.md"));
  CHECK(!index.remove("Areas/b.md"));
  CHECK(index.search("roses", 10).empty());
  CHECK(index.stats().notes == 2);

  // Limits.
  LexicalIndex big;
  bool all = true;
  for (std::size_t i = 0; i < kMaxIndexedNotes; ++i) {
    all = all && big.upsert("Inbox/n" + std::to_string(i) + ".md", "", "", "word");
  }
  CHECK(all);
  CHECK(!big.upsert("Inbox/one-more.md", "", "", "word"));
  CHECK(big.stats().truncated);
  CHECK(big.stats().notes == kMaxIndexedNotes);

  // Memory budget: notes of 500 distinct words fill kMaxPostings before the
  // note limit; the index refuses more notes instead of growing.
  LexicalIndex wide;
  std::size_t accepted = 0;
  for (std::size_t n = 0; n < kMaxPostings / 500 + 10; ++n) {
    std::string body;
    for (std::size_t w = 0; w < 500; ++w) {
      body += "w" + std::to_string(w) + " ";
    }
    if (wide.upsert("Inbox/w" + std::to_string(n) + ".md", "", "", body)) {
      ++accepted;
    }
  }
  CHECK(accepted == kMaxPostings / 500);
  CHECK(wide.stats().postings <= kMaxPostings);
  CHECK(wide.stats().truncated);
}

MapStore sample_store() {
  MapStore store;
  store.files["Projects/pocket-brain.md"] =
      "---\ntitle: \"Pocket Brain\"\ntags: [esp32, mcp]\n---\nA notebook on the X4 Pro e-ink "
      "reader "
      "with an MCP server for coding agents.\n";
  store.files["Areas/health.md"] = "# Health\nWalk every day. Drink water.\n";
  store.files["Resources/esp32-notes.md"] = "ESP32-S3 has 8 MB PSRAM on the X4 Pro.\n";
  store.files["Archives/old.json"] = "{}";        // not a .md note
  store.files["Projects/.hidden.md"] = "secret";  // hidden: refused by the path guard
  store.files["Projects/big.md"] = std::string(300 * 1024, 'x');  // over 256 KB
  return store;
}

void test_engine() {
  MapStore store = sample_store();
  CountingRandom random;
  MemoryEngine engine(store, random);
  const RebuildReport report = engine.rebuild();
  CHECK(report.listed == 6);
  CHECK(report.indexed == 3);
  CHECK(report.skipped == 3);
  for (const std::string& path : store.seen) {
    CHECK(path != "Projects/.hidden.md");  // never read
  }

  auto results = engine.search("x4 pro mcp", 5);
  CHECK(results.size() == 2);
  CHECK(!results.empty() && results[0].path == "Projects/pocket-brain.md");
  CHECK(!results.empty() && results[0].title == "Pocket Brain");
  CHECK(!results.empty() && results[0].excerpt.find("X4 Pro") != std::string::npos);
  CHECK(!results.empty() && results[0].excerpt.find('\n') == std::string::npos);
  results = engine.search("water", 5);
  CHECK(results.size() == 1 && results[0].title == "health");  // falls back to the file name

  // Read goes through the path guard first.
  CHECK(engine.read("Areas/health.md").ok);
  CHECK(!engine.read("../etc/passwd").ok);
  CHECK(!engine.read("Projects/.hidden.md").ok);
  CHECK(!engine.read("Projects/missing.md").ok);
  CHECK(!engine.read("Projects/big.md").ok);
  store.seen.clear();
  engine.read("../../x.md");
  CHECK(store.seen.empty());

  // List.
  bool truncated = true;
  auto notes = engine.list("Projects", 100, truncated);
  CHECK(!truncated && notes.size() == 2);  // .hidden.md filtered out
  notes = engine.list("", 2, truncated);
  CHECK(truncated && notes.size() == 2);

  // Capture is searchable at once.
  const pb::mcp::CaptureResult captured = engine.capture(
      "Idea: Solar charger!", pb::mcp::capture_markdown("Idea", "Use a solar panel", "t"));
  CHECK(captured.ok);
  CHECK(captured.path.rfind("Inbox/solar-charger-", 0) == 0 ||
        captured.path.rfind("Inbox/idea-solar-charger-", 0) == 0);
  CHECK(engine.search("solar", 5).size() == 1);
  CHECK(slugify("Meeting notes: Q3!") == "meeting-notes-q3");
  CHECK(slugify("!!!") == "note");
  CHECK(slugify("Décisions de la Loop 002") == "decisions-de-la-loop-002");
  CHECK(slugify("Œuvre à Noël, façade ÆSIR straße") == "oeuvre-a-noel-facade-aesir-strasse");
  CHECK(slugify("日本語 notes") == "notes");
  CHECK(slugify(std::string(30, 'a') + " ééééééééééé").size() == 40);
  CHECK(slugify(std::string(80, 'a')).size() == 40);
}

// What a search answers, as text: the paths in order with their titles.
std::string answers(MemoryEngine& engine, const std::string& query) {
  std::string out;
  for (const SearchResult& result : engine.search(query, 10)) {
    out += result.path + "|" + result.title + ";";
  }
  return out;
}

// The portal writes and removes notes without the engine; the index must then say what
// a full rebuild of the same card would say.
void test_engine_follows_the_card() {
  MapStore store = sample_store();
  CountingRandom random;
  MemoryEngine engine(store, random);
  engine.rebuild();
  const std::vector<std::string> queries = {"x4 pro mcp", "water",  "solar", "pocket",
                                            "zebra",      "quokka", "brain"};
  const auto same_as_a_rebuild = [&] {
    MemoryEngine fresh(store, random);
    fresh.rebuild();
    bool same = engine.stats().notes == fresh.stats().notes;
    for (const std::string& query : queries) {
      same = same && answers(engine, query) == answers(fresh, query);
    }
    return same;
  };
  CHECK(same_as_a_rebuild());

  // A note replaced on the card: its old words are gone, its new ones are found.
  CHECK(engine.search("water", 5).size() == 1);
  store.files["Areas/health.md"] = "---\ntitle: Health\n---\nA zebra a day.\n";
  CHECK(engine.note_written("Areas/health.md", store.files["Areas/health.md"]));
  CHECK(engine.search("water", 5).empty());
  CHECK(answers(engine, "zebra") == "Areas/health.md|Health;");
  CHECK(same_as_a_rebuild());

  // A new note.
  store.files["Resources/animals/quokka.md"] = "# Quokka\nSmiles, they say.\n";
  CHECK(engine.note_written("Resources/animals/quokka.md",
                            store.files["Resources/animals/quokka.md"]));
  CHECK(engine.search("quokka", 5).size() == 1);
  CHECK(same_as_a_rebuild());

  // The same text again changes nothing.
  const std::size_t notes = engine.stats().notes;
  CHECK(engine.note_written("Resources/animals/quokka.md",
                            store.files["Resources/animals/quokka.md"]));
  CHECK(engine.stats().notes == notes);
  CHECK(same_as_a_rebuild());

  // A note removed from the card.
  store.files.erase("Areas/health.md");
  CHECK(engine.note_removed("Areas/health.md"));
  CHECK(!engine.note_removed("Areas/health.md"));
  CHECK(engine.search("zebra", 5).empty());
  CHECK(same_as_a_rebuild());

  // What a rebuild would skip never gets in: a hidden file, a file outside the notebook,
  // a file that is not Markdown, a text over the read limit.
  const std::size_t before = engine.stats().notes;
  CHECK(!engine.note_written("Projects/.secret.md", "quokka quokka"));
  CHECK(!engine.note_written(".pocketbrain/history/Projects/a.md", "quokka quokka"));
  CHECK(!engine.note_written("Projects/picture.png", "quokka quokka"));
  CHECK(!engine.note_written("../outside.md", "quokka quokka"));
  CHECK(engine.stats().notes == before);
  CHECK(engine.search("quokka", 5).size() == 1);
  // A note that grew over the limit leaves the index, as a rebuild would leave it out.
  CHECK(
      !engine.note_written("Resources/animals/quokka.md", std::string(kMaxNoteReadBytes + 1, 'q')));
  CHECK(engine.search("quokka", 5).empty());
  CHECK(engine.stats().notes == before - 1);

  // Neither call reads or writes the card.
  store.seen.clear();
  const int replaced = store.replaced;
  engine.note_written("Inbox/later.md", "later\n");
  engine.note_removed("Inbox/later.md");
  CHECK(store.seen.empty());
  CHECK(store.replaced == replaced);
  CHECK(store.files.count("Inbox/later.md") == 0);
}

JsonDocument call(pb::mcp::McpServer& server, const pb::mcp::Principal& who,
                  const std::string& tool, const std::string& args) {
  const std::string body = R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":")" +
                           tool + R"(","arguments":)" + args + "}}";
  const pb::mcp::RpcResponse r = server.handle(pb::mcp::RpcRequest{body, "", "", "", &who});
  JsonDocument doc;
  deserializeJson(doc, r.body);
  return doc;
}

void test_tools() {
  MapStore store = sample_store();
  CountingRandom random;
  MemoryEngine engine(store, random);
  engine.rebuild();
  pb::mcp::McpServer server{pb::mcp::ServerInfo{}};
  pb::mcp::register_notebook_tools(server, engine);
  register_memory_tools(server, engine);
  const pb::mcp::Principal reader{"tk_R", "reader", pb::mcp::kScopeRead};
  const pb::mcp::Principal writer{
      "tk_W", "writer", static_cast<std::uint8_t>(pb::mcp::kScopeRead | pb::mcp::kScopeWrite)};

  auto found = call(server, reader, "pb_memory_search", R"({"query":"PSRAM"})");
  CHECK(found["result"]["isError"] == false);
  CHECK(found["result"]["structuredContent"]["results"][0]["path"] == "Resources/esp32-notes.md");
  auto none = call(server, reader, "pb_memory_search", R"({"query":"zebra"})");
  CHECK(none["result"]["content"][0]["text"] == "No note matches.");
  CHECK(call(server, reader, "pb_memory_search", R"({})")["result"]["isError"] == true);

  auto note = call(server, reader, "pb_read_note", R"({"path":"Areas/health.md"})");
  CHECK(note["result"]["content"][0]["text"].as<std::string>().find("Walk") != std::string::npos);
  CHECK(call(server, reader, "pb_read_note", R"({"path":"/etc/passwd"})")["result"]["isError"] ==
        true);

  auto listed = call(server, reader, "pb_list_notes", R"({"folder":"Resources"})");
  CHECK(listed["result"]["structuredContent"]["notes"].size() == 1);

  // Write needs the write scope; then search finds the new note.
  auto denied = call(server, reader, "pb_capture_note", R"({"text":"Buy a solar panel"})");
  CHECK(denied["result"]["isError"] == true);
  auto ok =
      call(server, writer, "pb_capture_note", R"({"text":"Buy a solar panel","title":"Solar"})");
  CHECK(ok["result"]["isError"] == false);
  auto again = call(server, reader, "pb_memory_search", R"({"query":"solar"})");
  CHECK(again["result"]["structuredContent"]["results"].size() == 1);
}

void test_folder_store() {
  char tmpl[] = "/tmp/pbmem-XXXXXX";
  const char* dir = mkdtemp(tmpl);
  CHECK(dir != nullptr);
  if (dir == nullptr) {
    return;
  }
  namespace fs = std::filesystem;
  const fs::path root(dir);
  fs::create_directories(root / "Projects" / "sub");
  std::ofstream(root / "Projects" / "a.md") << "alpha note";
  std::ofstream(root / "Projects" / "sub" / "b.md") << "beta note";
  FolderNoteStore store(root);
  std::vector<NoteInfo> notes;
  CHECK(store.list("Projects", 6, 100, notes) == StoreStatus::Ok);
  CHECK(notes.size() == 2);
  CHECK(store.list("Areas", 6, 100, notes) == StoreStatus::NotFound);
  std::string text;
  CHECK(store.read("Projects/a.md", 100, text) == StoreStatus::Ok && text == "alpha note");
  CHECK(store.read("Projects/a.md", 3, text) == StoreStatus::TooLarge);
  CHECK(store.read("Projects/none.md", 100, text) == StoreStatus::NotFound);
  CHECK(store.create("Inbox/new.md", "hello") == StoreStatus::Ok);
  CHECK(store.create("Inbox/new.md", "again") == StoreStatus::Exists);
  CHECK(store.read("Inbox/new.md", 100, text) == StoreStatus::Ok && text == "hello");

  CountingRandom random;
  MemoryEngine engine(store, random);
  CHECK(engine.rebuild().indexed == 3);
  CHECK(engine.search("beta", 5).size() == 1);
  fs::remove_all(root);
}

void test_habits() {
  // Dates and paths.
  CHECK(valid_stamp(LocalStamp{2024, 2, 29, 23, 59}));
  CHECK(!valid_stamp(LocalStamp{2026, 2, 29, 7, 0}));
  CHECK(!valid_stamp(LocalStamp{2026, 4, 31, 7, 0}));
  CHECK(!valid_stamp(LocalStamp{1970, 1, 1, 0, 0}));  // clock never set
  CHECK(!valid_stamp(LocalStamp{2026, 12, 17, 24, 0}));
  CHECK(checkin_path(LocalStamp{2026, 12, 17, 7, 42}) == "Areas/Habits/2026-12/2026-12-17-0742.md");
  CHECK(checkin_path(LocalStamp{2026, 13, 1, 7, 42}).empty());
  CHECK(is_habit_path("Areas/Habits/2026-12/2026-12-17-0742.md"));
  CHECK(!is_habit_path("Areas/health.md"));
  CHECK(!is_habit_path("Areas/Habit"));

  // Readiness: 1 -> 0, 10 -> 100, rounded; at least 3 answers.
  CheckIn c;
  c.when = LocalStamp{2026, 12, 17, 7, 42};
  CHECK(readiness(c).recorded == 0 && !readiness(c).score);
  c.gauges[0] = 10;
  c.gauges[1] = 1;
  CHECK(!readiness(c).score);
  c.gauges[3] = 7;
  CHECK(readiness(c).recorded == 3 && readiness(c).score == 56);  // (9+0+6)/27 = 55.6
  c.gauges = {10, 10, 10, 10, 10};
  CHECK(readiness(c).score == 100);
  c.gauges = {1, 1, 1, 1, 1};
  CHECK(readiness(c).score == 0);

  // Markdown round trip; a skipped gauge is absent, never a number.
  CheckIn morning;
  morning.when = LocalStamp{2026, 12, 17, 7, 5};
  morning.gauges = {7, 6, std::nullopt, 8, 5};
  const std::string md = checkin_markdown(morning);
  CHECK(md.rfind("---\ntitle: Check-in 2026-12-17 07:05\ntype: checkin\n", 0) == 0);
  CHECK(md.find("time: \"07:05\"") != std::string::npos);
  CHECK(md.find("mood:") == std::string::npos);
  CHECK(md.find("- Mood: not recorded") != std::string::npos);
  CHECK(md.find("Readiness: 61/100 (4 of 6 recorded)") != std::string::npos);
  const auto back = parse_checkin(md);
  CHECK(back && back->when.minute == 5 && back->gauges == morning.gauges);
  CHECK(!parse_checkin("# just a note"));
  CHECK(!parse_checkin("---\ntype: checkin\ndate: 2026-02-30\ntime: \"07:00\"\n---\n"));
  const auto odd = parse_checkin(
      "---\ntype: checkin\ndate: 2026-12-17\ntime: \"07:00\"\nenergy: 11\nmood: 0\ncomfort: "
      "x\n---\n");
  CHECK(odd && !odd->gauges[0] && !odd->gauges[2] && !odd->gauges[3]);

  // Saving: same minute gets -2, then -3; invalid clock refused.
  MapStore store;
  auto first = save_checkin(store, morning);
  CHECK(first.ok && first.path == "Areas/Habits/2026-12/2026-12-17-0705.md");
  auto second = save_checkin(store, morning);
  CHECK(second.ok && second.path == "Areas/Habits/2026-12/2026-12-17-0705-2.md");
  CheckIn unset;
  CHECK(!save_checkin(store, unset).ok);
  CheckIn evening = morning;
  evening.when.hour = 21;
  evening.gauges = {4, std::nullopt, 6, std::nullopt, std::nullopt};
  CHECK(save_checkin(store, evening).ok);
  store.files["Areas/health.md"] = "# Health\nWalk every day. Energy matters.";
  store.files["Projects/plan.md"] = "# Plan\nMorning energy routine.";

  // Tools: habit notes need the habits scope.
  CountingRandom random;
  MemoryEngine engine(store, random);
  engine.rebuild();
  pb::mcp::McpServer server{pb::mcp::ServerInfo{}};
  register_memory_tools(server, engine);
  const pb::mcp::Principal reader{"tk_R", "reader", pb::mcp::kScopeRead};
  const pb::mcp::Principal coach{
      "tk_H", "coach", static_cast<std::uint8_t>(pb::mcp::kScopeRead | pb::mcp::kScopeHabits)};
  const pb::mcp::Principal habits_only{"tk_O", "habits", pb::mcp::kScopeHabits};

  auto hidden = call(server, reader, "pb_memory_search", R"({"query":"check-in energy"})");
  bool leaked = false;
  for (JsonVariantConst r : hidden["result"]["structuredContent"]["results"].as<JsonArrayConst>()) {
    leaked = leaked || is_habit_path(r["path"].as<std::string_view>());
  }
  CHECK(!leaked);
  CHECK(hidden["result"]["structuredContent"]["results"].size() == 2);
  auto shown = call(server, coach, "pb_memory_search", R"({"query":"check-in","limit":20})");
  CHECK(shown["result"]["structuredContent"]["results"].size() == 3);
  CHECK(call(server, reader, "pb_read_note",
             R"({"path":"Areas/Habits/2026-12/2026-12-17-0705.md"})")["result"]["isError"] == true);
  CHECK(call(server, coach, "pb_read_note",
             R"({"path":"Areas/Habits/2026-12/2026-12-17-0705.md"})")["result"]["isError"] ==
        false);
  auto areas = call(server, reader, "pb_list_notes", R"({"folder":"Areas"})");
  CHECK(areas["result"]["structuredContent"]["notes"].size() == 1);
  CHECK(call(server, coach, "pb_list_notes",
             R"({"folder":"Areas"})")["result"]["structuredContent"]["notes"]
            .size() == 4);

  CHECK(call(server, reader, "pb_habit_checkins", "{}")["result"]["isError"] == true);
  auto list = call(server, habits_only, "pb_habit_checkins", R"({"limit":2})");
  JsonVariantConst items = list["result"]["structuredContent"]["checkins"];
  CHECK(items.size() == 2);
  CHECK(items[0]["time"] == "21:05" && items[0]["energy"] == 4 && items[0]["recorded"] == 2);
  CHECK(items[0]["readiness"].isNull());
  CHECK(items[1]["date"] == "2026-12-17" && items[1]["readiness"] == 61);
  CHECK(items[1]["mood"].isNull());
  CHECK(list["result"]["structuredContent"]["truncated"] == true);
  CHECK(
      call(server, habits_only, "pb_memory_search", R"({"query":"energy"})")["result"]["isError"] ==
      true);  // habits alone does not open the notebook
}

void test_habit_history() {
  // Calendar arithmetic.
  CHECK(day_number(1970, 1, 1) == 0);
  CHECK(day_number(2026, 3, 1) - day_number(2026, 2, 28) == 1);
  CHECK(day_number(2024, 3, 1) - day_number(2024, 2, 28) == 2);
  const LocalStamp back = stamp_from_day_number(day_number(2026, 12, 31) + 1);
  CHECK(back.year == 2027 && back.month == 1 && back.day == 1);

  // Habit definitions.
  CHECK(valid_habit_key("exercise") && valid_habit_key("cafe_2"));
  CHECK(!valid_habit_key("Exercise") && !valid_habit_key("2x") && !valid_habit_key("mood") &&
        !valid_habit_key("journal") && !valid_habit_key("a-b") && !valid_habit_key(""));
  CHECK(valid_habit_label("Vélo") && !valid_habit_label("a, b") && !valid_habit_label(" x"));
  CHECK(check_habits(default_habits()).empty());
  CHECK(!check_habits({HabitDef{"a", "A", HabitUnit::Count}, HabitDef{"a", "B", HabitUnit::Count}})
             .empty());
  const std::vector<HabitDef> mine = {HabitDef{"velo", "Vélo", HabitUnit::Minutes},
                                      HabitDef{"alcool", "Alcool", HabitUnit::Count},
                                      HabitDef{"etirements", "Étirements", HabitUnit::YesNo}};
  const LocalStamp t0{2026, 12, 15, 8, 0};
  const auto config = parse_habit_config(habit_config_markdown(mine, t0));
  CHECK(config && config->size() == 3 && (*config)[0].label == "Vélo" &&
        (*config)[2].unit == HabitUnit::YesNo);

  // Logs: checked against the habits, journal kept.
  HabitLog log;
  log.when = LocalStamp{2026, 12, 16, 18, 30};
  log.values = {{"velo", 30}, {"alcool", 2}};
  log.journal = "Bonne sortie.\nUn peu fatigué.";
  log.source = "Claude";
  CHECK(check_log(log, mine).empty());
  HabitLog bad = log;
  bad.values = {{"running", 10}};
  CHECK(check_log(bad, mine).find("tracked habits: velo, alcool, etirements") != std::string::npos);
  bad.values = {{"etirements", 2}};
  CHECK(!check_log(bad, mine).empty());
  bad.values.clear();
  bad.journal.clear();
  CHECK(!check_log(bad, mine).empty());
  const std::string md = habit_log_markdown(log, mine);
  CHECK(md.find("- Vélo: 30 min") != std::string::npos);
  const auto parsed = parse_habit_log(md);
  CHECK(parsed && parsed->values.size() == 2 && parsed->journal == log.journal &&
        parsed->source == "Claude");
  CHECK(!parse_habit_log(checkin_markdown(CheckIn{t0, {}})));

  // History: config, two check-ins on the 16th (means), a log, a gap.
  MapStore store;
  auto create = [&store](std::string_view p, std::string_view c) { return store.create(p, c); };
  CHECK(save_habit_config(create, default_habits(), LocalStamp{2026, 12, 1, 8, 0}).ok);
  CHECK(save_habit_config(create, mine, t0).ok);  // newest wins
  CheckIn morning{LocalStamp{2026, 12, 16, 7, 0}, {8, 6, 7, std::nullopt, 5}};
  CheckIn evening{LocalStamp{2026, 12, 16, 21, 0}, {6, std::nullopt, 9, std::nullopt, 5}};
  CHECK(save_checkin(store, morning).ok && save_checkin(store, evening).ok);
  CHECK(
      save_checkin(store, CheckIn{LocalStamp{2026, 12, 10, 7, 0}, {5, 5, 5, 5, 5}}).ok);  // too old
  CHECK(save_habit_log(create, log, mine).ok);
  HabitLog more = log;
  more.when.hour = 20;
  more.values = {{"velo", 15}, {"etirements", 1}};
  more.journal.clear();
  CHECK(save_habit_log(create, more, mine).ok);
  store.files["Areas/Habits/notes.md"] = "# loose note";
  const HabitHistory h = build_history(store, LocalStamp{2026, 12, 17, 9, 0}, 3, true);
  CHECK(h.habits.size() == 3 && h.habits[0].key == "velo");
  CHECK(h.days.size() == 3 && h.days[0].date.day == 15 && h.days[2].date.day == 17);
  const DaySummary& d16 = h.days[1];
  CHECK(d16.checkins == 2 && d16.gauges[0] == 7.0 && d16.gauges[1] == 6.0 && d16.gauges[2] == 8.0);
  CHECK(!d16.gauges[3]);
  CHECK(d16.readiness == 61);  // means 7, 6, 8, 5: (6 + 5 + 7 + 4) / 36 = 0.611
  CHECK(d16.habits[0] == 45 && d16.habits[1] == 2 && d16.habits[2] == 1);
  CHECK(d16.journals.size() == 1 && d16.journals[0].rfind("18:30 Bonne sortie.", 0) == 0);
  CHECK(h.days[0].checkins == 0 && !h.days[0].habits[0] && !h.days[2].readiness);

  // MCP: summary, log and setup.
  CountingRandom random;
  MemoryEngine engine(store, random);
  engine.rebuild();
  pb::mcp::McpServer server{pb::mcp::ServerInfo{}};
  register_habit_tools(server, engine,
                       [] { return std::optional<LocalStamp>(LocalStamp{2026, 12, 17, 9, 0}); });
  const pb::mcp::Principal coach{
      "tk_H", "coach", static_cast<std::uint8_t>(pb::mcp::kScopeRead | pb::mcp::kScopeHabits)};
  const pb::mcp::Principal scribe{
      "tk_S", "Claude",
      static_cast<std::uint8_t>(pb::mcp::kScopeRead | pb::mcp::kScopeWrite |
                                pb::mcp::kScopeHabits)};
  const pb::mcp::Principal writer{
      "tk_W", "writer", static_cast<std::uint8_t>(pb::mcp::kScopeRead | pb::mcp::kScopeWrite)};

  auto sum = call(server, coach, "pb_habit_summary", R"({"days":3})");
  JsonVariantConst sc = sum["result"]["structuredContent"];
  CHECK(sc["from"] == "2026-12-15" && sc["to"] == "2026-12-17");
  CHECK(sc["days"][1]["energy"] == 7.0 && sc["days"][1]["habits"]["velo"] == 45);
  CHECK(sc["totals"]["velo"]["sum"] == 45 && sc["totals"]["velo"]["days"] == 1);
  CHECK(sc["averages"]["mood"] == 8.0 && sc["days_with_checkin"] == 1);
  CHECK(sc["days"][1]["journal"][0].as<std::string>().find("Bonne sortie") != std::string::npos);
  CHECK(call(server, writer, "pb_habit_summary", "{}")["result"]["isError"] == true);
  CHECK(call(server, coach, "pb_habit_summary", R"({"days":91})")["result"]["isError"] == true);

  CHECK(call(server, coach, "pb_habit_log", R"({"values":{"velo":20}})")["result"]["isError"] ==
        true);  // habits without write
  auto logged = call(server, scribe, "pb_habit_log",
                     R"({"values":{"velo":20,"etirements":true},"journal":"Matin calme."})");
  CHECK(logged["result"]["isError"] == false);
  CHECK(logged["result"]["structuredContent"]["path"] ==
        "Areas/Habits/2026-12/2026-12-17-0900-log.md");
  CHECK(call(server, scribe, "pb_habit_log", R"({"values":{"running":5}})")["result"]["isError"] ==
        true);
  auto past = call(server, scribe, "pb_habit_log",
                   R"({"values":{"alcool":1},"date":"2026-12-15","time":"22:10"})");
  CHECK(past["result"]["structuredContent"]["path"] ==
        "Areas/Habits/2026-12/2026-12-15-2210-log.md");
  CHECK(call(server, scribe, "pb_habit_log",
             R"({"values":{"alcool":1},"date":"15/12"})")["result"]["isError"] == true);
  auto after = call(server, coach, "pb_habit_summary", R"({"days":3,"journal":false})");
  JsonVariantConst ac = after["result"]["structuredContent"];
  CHECK(ac["days"][2]["habits"]["velo"] == 20 && ac["days"][0]["habits"]["alcool"] == 1);
  CHECK(ac["days"][2]["journal"].isNull());
  // The new notes are indexed at once, and hidden from a read-only agent.
  register_memory_tools(server, engine);
  const pb::mcp::Principal reader{"tk_R", "reader", pb::mcp::kScopeRead};
  CHECK(call(server, coach, "pb_memory_search",
             R"({"query":"calme"})")["result"]["structuredContent"]["results"]
            .size() == 1);
  CHECK(call(server, reader, "pb_memory_search",
             R"({"query":"calme"})")["result"]["structuredContent"]["results"]
            .size() == 0);

  auto setup = call(server, scribe, "pb_habit_setup",
                    R"({"habits":[{"key":"lecture","label":"Lecture","unit":"minutes"}]})");
  CHECK(setup["result"]["isError"] == false);
  auto now = call(server, coach, "pb_habit_summary", R"({"days":1})");
  CHECK(now["result"]["structuredContent"]["habits"][0]["key"] == "lecture");
  CHECK(
      call(server, scribe, "pb_habit_setup",
           R"({"habits":[{"key":"Bad Key","label":"x","unit":"minutes"}]})")["result"]["isError"] ==
      true);
  CHECK(call(server, scribe, "pb_habit_setup",
             R"({"habits":[{"key":"x","label":"x","unit":"hours"}]})")["result"]["isError"] ==
        true);
}

// Notes exactly as RC4 (0.5.0) wrote them: RC5 must keep reading them.
constexpr const char* kRc4CheckIn =
    "---\ntitle: Check-in 2026-12-14 07:42\ntype: checkin\ndate: 2026-12-14\ntime: \"07:42\"\n"
    "energy: 7\nrecovery: 6\nmood: 8\nmotivation: 5\ntags: [checkin, habits]\n---\n"
    "# Check-in 2026-12-14 07:42\n\n- Energy: 7/10\n- Recovery: 6/10\n- Mood: 8/10\n"
    "- Comfort: not recorded\n- Motivation: 5/10\n\nReadiness: 61/100 (4 of 5 recorded). "
    "Subjective, not a medical measure.\n";
constexpr const char* kRc4Config =
    "---\ntitle: Habits to track\ntype: habit-config\ndate: 2026-12-10\ntime: \"08:00\"\n"
    "habits: [exercise, alcohol, projects]\nlabels: [Exercise, Alcohol, Personal projects]\n"
    "units: [minutes, count, minutes]\ntags: [habits]\n---\n# Habits to track\n";
constexpr const char* kRc4Log =
    "---\ntitle: Habits 2026-12-14 18:30\ntype: habit-log\ndate: 2026-12-14\ntime: \"18:30\"\n"
    "exercise: 30\nalcohol: 1\nsource: device\ntags: [habits]\n---\n# Habits 2026-12-14 18:30\n\n"
    "- Exercise: 30 min\n- Alcohol: 1\n";

void test_day_note() {
  // RC4 notes read as before; the sixth gauge is simply absent.
  const auto old = parse_checkin(kRc4CheckIn);
  CHECK(old && old->gauges[0] == 7 && old->gauges[1] == 6 && old->gauges[2] == 8 &&
        !old->gauges[3] && old->gauges[4] == 5 && !old->gauges[5]);
  CHECK(readiness(*old).score == 61);
  const auto old_config = parse_habit_config(kRc4Config);
  CHECK(old_config && old_config->size() == 3 && (*old_config)[1].key == "alcohol");
  // A configuration without families: the built-in keys keep their usual one.
  CHECK(old_config && !(*old_config)[0].bad && (*old_config)[1].bad && !(*old_config)[2].bad);
  CHECK(old_config && (*old_config)[0].step == 10 && (*old_config)[1].step == 0);
  const auto old_log = parse_habit_log(kRc4Log);
  CHECK(old_log && old_log->values.size() == 2 && old_log->values[0].second == 30);

  // The sixth gauge round-trips, and the keys of RC4 stay where they were.
  CHECK(kGaugeKeys[1] == "recovery" && kGaugeKeys[5] == "calm");
  CheckIn six{LocalStamp{2026, 12, 16, 7, 40}, {7, 5, 8, 7, 6, 8}};
  const auto six_back = parse_checkin(checkin_markdown(six));
  CHECK(six_back && six_back->gauges[5] == 8 && six_back->gauges[4] == 6);
  CHECK(checkin_markdown(six).find("- Sleep quality: 5/10\n- Energy: 7/10") != std::string::npos);

  // The default set: seven good habits, four to watch, one tap adds a step.
  const std::vector<HabitDef> habits = default_habits();
  int bad = 0;
  for (const HabitDef& h : habits) {
    bad += h.bad ? 1 : 0;
  }
  CHECK(habits.size() == 11 && bad == 4 && check_habits(habits).empty());
  CHECK(habits[0].key == "deepwork" && habits[0].step == 30 && habits[1].step == 10);
  CHECK(habit_has_sessions(habits[0]) && habit_rates_sessions(habits[0]));
  CHECK(habit_presets(habits[1])[0] == 10 && habit_presets(habits[0])[0] == 0);
  CHECK(!habit_has_sessions(habits[4]) && !habit_has_sessions(habits[10]));  // reading, scrolling
  const auto round =
      parse_habit_config(habit_config_markdown(habits, LocalStamp{2026, 12, 16, 8, 0}));
  CHECK(round && round->size() == 11 && (*round)[10].bad && (*round)[10].step == 10 &&
        !(*round)[5].bad && (*round)[0].step == 30);
  std::vector<HabitDef> many = habits;
  many.push_back(HabitDef{"extra_a", "A", HabitUnit::Count});
  CHECK(check_habits(many).empty());  // 12 is the limit
  many.push_back(HabitDef{"extra_b", "B", HabitUnit::Count});
  CHECK(check_habits(many) == "give 1 to 12 habits");
  CHECK(!check_habits({HabitDef{"walks", "Walks", HabitUnit::Count, false, 10}}).empty());
  // The fields of the day note cannot be habit keys.
  CHECK(!valid_habit_key("pain") && !valid_habit_key("day") && !valid_habit_key("sessions") &&
        !valid_habit_key("calm") && !valid_habit_key("kept") && valid_habit_key("deepwork"));

  // The day note: everything the device records, and back.
  DayNote note;
  note.when = LocalStamp{2026, 12, 16, 21, 5};
  note.set_value("deepwork", 80);
  note.set_value("alcohol", 0);  // a logged zero
  note.set_value("family", 1);
  note.sessions = {Session{"deepwork", 9 * 60 + 10, 50, 3}, Session{"deepwork", 14 * 60, 30, 0}};
  note.sleep_hours = 7;
  note.pain_place = 2;
  note.pain = 4;
  note.priority = "deepwork";
  note.kept = 2;
  note.day_rating = 8;
  note.evening_done = true;
  note.running = RunningSession{"exercise", LocalStamp{2026, 12, 16, 20, 50}, 0};
  CHECK(check_day_note(note).empty());
  CHECK(day_note_path(note.when) == "Areas/Habits/2026-12/2026-12-16-day.md");
  CHECK(is_habit_path(day_note_path(note.when)));
  const std::string md = day_note_markdown(note, habits);
  CHECK(md.find("alcohol: 0\n") != std::string::npos);
  CHECK(md.find("sessions: [deepwork 0910 50 3, deepwork 1400 30 0]") != std::string::npos);
  CHECK(md.find("running: exercise 2026-12-16 2050 0") != std::string::npos);
  CHECK(md.find("- Pain: back, 4/10") != std::string::npos);
  CHECK(md.find("- Priority of the day: Deep work (kept: yes)") != std::string::npos);
  CHECK(md.find("- 09:10 Deep work, 50 min, moved forward") != std::string::npos);
  const auto back = parse_day_note(md);
  CHECK(back && back->values.size() == 3 && *back->value("deepwork") == 80 &&
        *back->value("alcohol") == 0 && back->value("herb") == nullptr);
  CHECK(back && back->sessions.size() == 2 && back->sessions[0].start == 550 &&
        back->sessions[0].satisfaction == 3 && back->sessions[1].minutes == 30);
  CHECK(back && back->sleep_hours == 7 && back->pain_place == 2 && back->pain == 4 &&
        back->priority == "deepwork" && back->kept == 2 && back->day_rating == 8 &&
        back->evening_done);
  CHECK(back && back->running && back->running->habit == "exercise" &&
        back->running->start.hour == 20 && back->running->start.minute == 50);
  CHECK(back && day_note_markdown(*back, habits) == md);  // stable when rewritten
  CHECK(!parse_day_note(kRc4Log) && !parse_habit_log(md) && !parse_checkin(md));
  DayNote wrong = note;
  wrong.pain = 11;
  CHECK(!check_day_note(wrong).empty());
  wrong = note;
  wrong.sessions[0].minutes = 0;
  CHECK(!check_day_note(wrong).empty());
  // Damaged fields are dropped one by one; the rest of the note is kept.
  const auto damaged = parse_day_note(
      "---\ntitle: Day 2026-12-16\ntype: habit-day\ndate: 2026-12-16\ntime: \"09:00\"\n"
      "sleep_hours: 12\npain_place: elbow\nkept: 7\ndeepwork: 30\nsessions: [deepwork 9999 5 0, "
      "x]\n"
      "running: deepwork yesterday\n---\n");
  CHECK(damaged && !damaged->sleep_hours && !damaged->pain_place && !damaged->kept &&
        damaged->sessions.empty() && !damaged->running && *damaged->value("deepwork") == 30);

  // Saved in place of the earlier note of the day: one file, the latest content.
  MapStore store;
  CHECK(save_day_note(store, note, habits).ok);
  note.set_value("deepwork", 110);
  CHECK(save_day_note(store, note, habits).ok && store.replaced == 2 && store.files.size() == 1);
  const auto loaded = load_day_note(store, LocalStamp{2026, 12, 16, 0, 0});
  CHECK(loaded && *loaded->value("deepwork") == 110);
  CHECK(!load_day_note(store, LocalStamp{2026, 12, 15, 0, 0}));

  // History: the day note, an agent's log and RC4 notes together.
  store.files["Areas/Habits/2026-12/2026-12-14-0742.md"] = kRc4CheckIn;
  store.files["Areas/Habits/2026-12/2026-12-14-1830-log.md"] =
      "---\ntitle: Habits 2026-12-14 18:30\ntype: habit-log\ndate: 2026-12-14\ntime: \"18:30\"\n"
      "exercise: 30\nalcohol: 1\nsource: Claude\ntags: [habits]\n---\n";
  auto create = [&store](std::string_view p, std::string_view c) { return store.create(p, c); };
  HabitLog agent;
  agent.when = LocalStamp{2026, 12, 16, 22, 0};
  agent.values = {{"deepwork", 20}, {"junkfood", 1}};
  agent.source = "Claude";
  CHECK(save_habit_log(create, agent, habits).ok);
  CHECK(save_checkin(store, six).ok);
  const HabitHistory h = build_history(store, LocalStamp{2026, 12, 16, 23, 0}, 3, false);
  CHECK(h.habits.size() == 11 && h.days.size() == 3);
  const auto at = [&h](std::string_view key) {
    for (std::size_t i = 0; i < h.habits.size(); ++i) {
      if (h.habits[i].key == key) {
        return i;
      }
    }
    return std::size_t{0};
  };
  const DaySummary& d14 = h.days[0];
  const DaySummary& d15 = h.days[1];
  const DaySummary& d16 = h.days[2];
  CHECK(d14.checkins == 1 && d14.gauges[1] == 6.0 && !d14.gauges[5] && d14.readiness == 61);
  CHECK(d14.habits[at("exercise")] == 30 && d14.habits[at("alcohol")] == 1);
  CHECK(d15.checkins == 0 && !d15.habits[at("alcohol")] && !d15.sleep_hours &&
        d15.priority.empty());
  CHECK(d16.habits[at("deepwork")] == 130);  // 110 on the device and 20 from the agent
  // A logged zero is a value; a habit nobody logged is not.
  CHECK(d16.habits[at("alcohol")].has_value() && *d16.habits[at("alcohol")] == 0);
  CHECK(!d16.habits[at("herb")].has_value() && d16.habits[at("junkfood")] == 1);
  CHECK(d16.sessions[at("deepwork")] == 2 && d16.satisfying[at("deepwork")] == 1 &&
        d16.sessions[at("exercise")] == 0);
  CHECK(d16.sleep_hours == 7 && d16.pain_place == 2 && d16.pain == 4 &&
        d16.priority == "deepwork" && d16.kept == 2 && d16.day_rating == 8);
  CHECK(d16.gauges[5] == 8.0 && d16.checkins == 1);
  CHECK(load_habits(store).size() == 11);
  store.files["Areas/Habits/config/habits-2026-12-10-0800.md"] = kRc4Config;
  CHECK(load_habits(store).size() == 3);
}

}  // namespace

int main() {
  test_tokenizer();
  test_index();
  test_engine();
  test_engine_follows_the_card();
  test_tools();
  test_habits();
  test_habit_history();
  test_day_note();
  test_folder_store();
  std::printf("%d checks, %d failures\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
