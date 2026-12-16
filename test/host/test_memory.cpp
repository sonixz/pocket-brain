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
class MapStore : public NoteStore {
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

}  // namespace

int main() {
  test_tokenizer();
  test_index();
  test_engine();
  test_tools();
  test_folder_store();
  std::printf("%d checks, %d failures\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
