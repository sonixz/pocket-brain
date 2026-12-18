// Host tests of the firmware's own note store, firmware/overlay/src/pocketbrain/HalNoteStore.cpp,
// against a stand-in for the card (test/host/fake_hal) that can cut the power.
// SPDX-License-Identifier: MIT
// (this file; the test program also holds HalNoteStore.cpp, which is GPL-3.0-or-later,
// and is never distributed)
//
// What it shows: the store's own logic. What it cannot show: SdFat and a real card.
#include <ArduinoJson.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "HalNoteStore.h"
#include "HalStorage.h"
#include "pb/mcp/crypto.hpp"
#include "pb/note_path.hpp"
#include "pb/portal/auth.hpp"
#include "pb/portal/note_check.hpp"
#include "pb/portal/service.hpp"

namespace {

namespace fs = std::filesystem;
using pb::memory::NoteInfo;
using pb::memory::StoreStatus;
using pocketbrain::HalNoteRemover;
using pocketbrain::HalNoteReplacer;
using pocketbrain::HalNoteStore;

int g_checks = 0;
int g_failures = 0;

void check(bool condition, const char* expression, const char* file, int line) {
  ++g_checks;
  if (!condition) {
    ++g_failures;
    std::fprintf(stderr, "FAIL %s:%d: %s\n", file, line, expression);
  }
}

#define CHECK(expr) check((expr), #expr, __FILE__, __LINE__)

// A fresh, empty card with the power on.
void new_card(const fs::path& root) {
  fs::remove_all(root);
  fs::create_directories(root);
  fake_hal::card() = fake_hal::Card{root, -1, 0, -1};
}

void put(const std::string& path, const std::string& text) {
  const fs::path full = fake_hal::card().at(path);
  fs::create_directories(full.parent_path());
  std::ofstream(full, std::ios::binary) << text;
}

bool on_card(const std::string& path) { return fs::exists(fake_hal::card().at(path)); }

std::string text_of(const std::string& path) {
  std::ifstream in(fake_hal::card().at(path), std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::vector<std::string> listed(HalNoteStore& store, const std::string& folder, std::size_t depth) {
  std::vector<NoteInfo> notes;
  store.list(folder, depth, 100, notes);
  std::vector<std::string> paths;
  paths.reserve(notes.size());
  for (const NoteInfo& note : notes) {
    paths.push_back(note.path);
  }
  std::sort(paths.begin(), paths.end());
  return paths;
}

bool has(const std::vector<std::string>& paths, const std::string& path) {
  return std::find(paths.begin(), paths.end(), path) != paths.end();
}

// The power comes back and the reader starts again: the server lists the notebook first.
void restart(HalNoteStore& store) {
  fake_hal::card().changes_left = -1;
  std::vector<NoteInfo> notes;
  store.list("Projects", pb::kMaxDepth, 4000, notes);
}

void test_ordinary_use(const fs::path& root) {
  new_card(root);
  HalNoteStore store;
  HalNoteReplacer replacer;
  HalNoteRemover remover;
  std::string out;

  CHECK(store.read("Projects/plan.md", 1000, out) == StoreStatus::NotFound);
  CHECK(store.create("Projects/deep/er/plan.md", "v1\n") == StoreStatus::Ok);  // makes the folders
  CHECK(store.create("Projects/deep/er/plan.md", "other\n") == StoreStatus::Exists);
  CHECK(store.read("Projects/deep/er/plan.md", 1000, out) == StoreStatus::Ok && out == "v1\n");
  CHECK(store.read("Projects/deep/er/plan.md", 2, out) == StoreStatus::TooLarge);
  CHECK(replacer.replace("Projects/deep/er/plan.md", "v2 longer\n") == StoreStatus::Ok);
  CHECK(text_of("Projects/deep/er/plan.md") == "v2 longer\n");
  CHECK(store.create("Projects/empty.md", "") == StoreStatus::Ok);
  CHECK(store.read("Projects/empty.md", 1000, out) == StoreStatus::Ok && out.empty());

  // Nothing temporary is left behind by a write that went well.
  for (const auto& entry : fs::recursive_directory_iterator(root)) {
    const std::string name = entry.path().filename().string();
    CHECK(name.find(".tmp") == std::string::npos && name.find(".part") == std::string::npos);
  }

  // Listing: files of the folder, down to the depth asked, never beyond the count asked.
  const auto all = listed(store, "Projects", pb::kMaxDepth);
  CHECK(all.size() == 2 && has(all, "Projects/deep/er/plan.md") && has(all, "Projects/empty.md"));
  CHECK(listed(store, "Projects", 2).size() == 1);  // the folder itself and one level
  std::vector<NoteInfo> few;
  CHECK(store.list("Projects", pb::kMaxDepth, 1, few) == StoreStatus::Ok && few.size() == 1);
  CHECK(store.list("Nowhere", pb::kMaxDepth, 10, few) == StoreStatus::NotFound);

  // Removing.
  CHECK(remover.remove("Projects/empty.md") == StoreStatus::Ok);
  CHECK(!on_card("Projects/empty.md"));
  CHECK(remover.remove("Projects/empty.md") == StoreStatus::NotFound);
  CHECK(on_card("Projects/deep/er/plan.md"));
}

void test_recovery(const fs::path& root) {
  HalNoteStore store;
  HalNoteReplacer replacer;
  std::string out;

  // A cut left only the temporary copy of a replaced note: listing puts it back.
  new_card(root);
  put("Projects/a.md.tmp", "new text\n");
  put("Projects/other.md", "other\n");
  auto paths = listed(store, "Projects", pb::kMaxDepth);
  CHECK(has(paths, "Projects/a.md") && !has(paths, "Projects/a.md.tmp"));
  CHECK(on_card("Projects/a.md") && !on_card("Projects/a.md.tmp"));
  CHECK(text_of("Projects/a.md") == "new text\n");

  // Reading does it too, for its own path, when nothing was listed first.
  new_card(root);
  put("Projects/a.md.tmp", "new text\n");
  CHECK(store.read("Projects/a.md", 1000, out) == StoreStatus::Ok && out == "new text\n");
  CHECK(on_card("Projects/a.md") && !on_card("Projects/a.md.tmp"));

  // Creating a note of that name must not erase the only copy: the note exists.
  new_card(root);
  put("Projects/a.md.tmp", "new text\n");
  CHECK(store.create("Projects/a.md", "something else\n") == StoreStatus::Exists);
  CHECK(text_of("Projects/a.md") == "new text\n");

  // The Pocket Habit screen's own call still works.
  new_card(root);
  put("Areas/Habits/2026-12/2026-12-18.md.tmp", "day\n");
  replacer.recover("Areas/Habits/2026-12/2026-12-18.md");
  CHECK(text_of("Areas/Habits/2026-12/2026-12-18.md") == "day\n");

  // The note is there and a temporary copy too (the cut came before the old note was
  // removed, so the write was never acknowledged): the note stays, nothing is removed.
  new_card(root);
  put("Projects/a.md", "old text\n");
  put("Projects/a.md.tmp", "half of the new te");
  paths = listed(store, "Projects", pb::kMaxDepth);
  CHECK(has(paths, "Projects/a.md") && text_of("Projects/a.md") == "old text\n");
  CHECK(on_card("Projects/a.md.tmp"));
  CHECK(store.read("Projects/a.md", 1000, out) == StoreStatus::Ok && out == "old text\n");
  // The next replace clears the stale copy and goes through.
  CHECK(replacer.replace("Projects/a.md", "newer\n") == StoreStatus::Ok);
  CHECK(text_of("Projects/a.md") == "newer\n" && !on_card("Projects/a.md.tmp"));

  // A note that was being created is never taken for a note.
  new_card(root);
  put("Projects/b.md.part", "half a no");
  paths = listed(store, "Projects", pb::kMaxDepth);
  CHECK(!has(paths, "Projects/b.md") && !on_card("Projects/b.md"));
  CHECK(store.read("Projects/b.md", 1000, out) == StoreStatus::NotFound);
  CHECK(store.create("Projects/b.md", "whole note\n") == StoreStatus::Ok);
  CHECK(text_of("Projects/b.md") == "whole note\n" && !on_card("Projects/b.md.part"));
}

// The power is cut after 0, 1, 2... changes to the card, at every point of the operation.
// After the restart the note is whole: the old text or the new one, never missing, never half.
void test_power_cut_during_replace(const fs::path& root) {
  const std::string old_text = "the old note, " + std::string(300, 'o') + "\n";
  const std::string new_text = "the new note, " + std::string(500, 'n') + "\n";
  int kept_old = 0;
  int got_new = 0;
  long cut = 0;
  for (;; ++cut) {
    new_card(root);
    put("Projects/plan.md", old_text);
    HalNoteStore store;
    HalNoteReplacer replacer;
    fake_hal::card().changes_left = cut;
    const StoreStatus status = replacer.replace("Projects/plan.md", new_text);
    const bool power_was_cut = fake_hal::card().changes_left == 0;
    restart(store);
    std::string out;
    CHECK(store.read("Projects/plan.md", 4096, out) == StoreStatus::Ok);
    CHECK(out == old_text || out == new_text);
    kept_old += out == old_text ? 1 : 0;
    got_new += out == new_text ? 1 : 0;
    if (status == StoreStatus::Ok) {
      CHECK(out == new_text);  // what was acknowledged is on the card
    }
    if (!power_was_cut) {
      CHECK(status == StoreStatus::Ok);
      break;  // the whole replace fitted before the cut: every cut point was tried
    }
    CHECK(cut < 50);
    if (cut >= 50) {
      break;
    }
  }
  CHECK(cut >= 4);                       // create the copy, write it, remove the old, rename
  CHECK(kept_old >= 2 && got_new >= 2);  // both outcomes were seen
  std::printf(
      "test_hal_note_store: replace cut at %ld points: old note kept %d times, new note %d\n", cut,
      kept_old, got_new);
}

void test_power_cut_during_create_and_remove(const fs::path& root) {
  const std::string text = "a new note, " + std::string(400, 'c') + "\n";
  long cut = 0;
  int absent = 0;
  for (;; ++cut) {
    new_card(root);
    put("Projects/other.md", "other\n");
    HalNoteStore store;
    fake_hal::card().changes_left = cut;
    const StoreStatus status = store.create("Projects/deep/new.md", text);
    const bool power_was_cut = fake_hal::card().changes_left == 0;
    restart(store);
    std::string out;
    const StoreStatus read = store.read("Projects/deep/new.md", 4096, out);
    CHECK(read == StoreStatus::NotFound || (read == StoreStatus::Ok && out == text));
    absent += read == StoreStatus::NotFound ? 1 : 0;
    if (status == StoreStatus::Ok) {
      CHECK(read == StoreStatus::Ok);
    }
    // A half-written note never shows up in the notebook.
    const auto paths = listed(store, "Projects", pb::kMaxDepth);
    CHECK(has(paths, "Projects/deep/new.md") == (read == StoreStatus::Ok));
    CHECK(text_of("Projects/other.md") == "other\n");
    if (!power_was_cut) {
      break;
    }
    CHECK(cut < 50);
    if (cut >= 50) {
      break;
    }
  }
  CHECK(cut >= 3 && absent >= 2);
  std::printf("test_hal_note_store: create cut at %ld points: never a half note\n", cut);

  for (long n = 0; n < 3; ++n) {
    new_card(root);
    put("Projects/gone.md", "to remove\n");
    HalNoteStore store;
    HalNoteRemover remover;
    fake_hal::card().changes_left = n;
    const StoreStatus status = remover.remove("Projects/gone.md");
    restart(store);
    CHECK(on_card("Projects/gone.md") ? text_of("Projects/gone.md") == "to remove\n"
                                      : status == StoreStatus::Ok);
    // The portal tells the owner a note went to the trash only on Ok: it must be gone then.
    CHECK(status != StoreStatus::Ok || !on_card("Projects/gone.md"));
    CHECK(n > 0 || status == StoreStatus::IoError);
  }
}

// A full card: the write is refused, the note that was there is untouched, and nothing
// temporary is left to be taken for a note later.
void test_full_card(const fs::path& root) {
  const std::string old_text = "the old note\n";
  const std::string new_text = "a new text that does not fit, " + std::string(600, 'n') + "\n";
  for (const long room : {0L, 1L, 100L, static_cast<long>(new_text.size()) - 1}) {
    new_card(root);
    put("Projects/plan.md", old_text);
    HalNoteStore store;
    HalNoteReplacer replacer;
    std::string out;

    fake_hal::card().room_left = room;
    CHECK(replacer.replace("Projects/plan.md", new_text) == StoreStatus::IoError);
    CHECK(text_of("Projects/plan.md") == old_text);
    CHECK(!on_card("Projects/plan.md.tmp"));

    fake_hal::card().room_left = room;
    CHECK(store.create("Projects/new.md", new_text) == StoreStatus::IoError);
    CHECK(!on_card("Projects/new.md") && !on_card("Projects/new.md.part"));

    // With room again, both go through.
    fake_hal::card().room_left = -1;
    CHECK(store.read("Projects/plan.md", 4096, out) == StoreStatus::Ok && out == old_text);
    CHECK(listed(store, "Projects", pb::kMaxDepth).size() == 1);
    CHECK(replacer.replace("Projects/plan.md", new_text) == StoreStatus::Ok);
    CHECK(store.create("Projects/new.md", new_text) == StoreStatus::Ok);
    CHECK(text_of("Projects/plan.md") == new_text && text_of("Projects/new.md") == new_text);
  }
}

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

class FixedClock : public pb::mcp::Clock {
 public:
  [[nodiscard]] std::uint64_t now_ms() const override { return 1000; }
};

// The portal's library on the firmware's store, as PocketBrainService wires them: the
// kept versions and the trash land where the history route finds them again, at the
// deepest path a note may have, and temporary files never show in the notebook.
void test_portal_on_the_card(const fs::path& root) {
  new_card(root);
  CountingRandom random;
  FixedClock clock;
  HalNoteStore store;
  HalNoteReplacer replacer;
  HalNoteRemover remover;
  pb::portal::PortalAuth auth(random, clock);
  pb::portal::PortalConfig config;
  config.guard.hosts = {"192.168.1.20:8765"};
  config.firmware = "0.0.0-test";
  pb::portal::PortalService portal(auth, store, replacer, config);
  portal.set_remover(&remover);

  const auto call = [&](const std::string& route, const std::string& body,
                        const std::string& token) {
    pb::mcp::HttpRequest request;
    request.method = "POST";
    request.path = "/portal/api/v1/" + route;
    request.headers.emplace_back("host", "192.168.1.20:8765");
    request.headers.emplace_back("content-type", "application/json");
    if (!token.empty()) {
      request.headers.emplace_back("authorization", "Bearer " + token);
    }
    request.body = body;
    request.client = "192.168.1.50";
    return portal.handle(request);
  };
  const auto json = [](const pb::mcp::HttpResponse& response) {
    JsonDocument doc;
    deserializeJson(doc, response.body);
    return doc;
  };
  const auto write = [&](const std::string& path, const std::string& text, const std::string& base,
                         const std::string& token) {
    JsonDocument body;
    body["path"] = path;
    body["content"] = text;
    if (!base.empty()) {
      body["base_revision"] = base;
    }
    std::string payload;
    serializeJson(body, payload);
    return call("notes/write", payload, token);
  };

  const std::string code = auth.open_login().code;
  const pb::mcp::HttpResponse login =
      call("session/login", R"({"code":")" + code + R"(","transport":"bearer"})", "");
  CHECK(login.status == 200);
  const std::string token = json(login)["token"].as<std::string>();
  CHECK(!token.empty());

  // The deepest path a note may have: six segments.
  const std::string path = "Projects/a/b/c/d/plan.md";
  CHECK(pb::validate_note_path(path).ok());
  const std::string v1 = "# Plan\nfirst\n";
  const std::string v2 = "# Plan\nsecond\n";
  CHECK(write(path, v1, "", token).status == 200);
  CHECK(text_of(path) == v1);
  const std::string r1 = pb::portal::note_revision(v1);
  const std::string r2 = pb::portal::note_revision(v2);
  CHECK(write(path, v2, r1, token).status == 200);
  CHECK(text_of(path) == v2);
  // The replaced version is on the card, whole, under the history folder.
  const std::string kept = ".pocketbrain/history/Projects/a/b/c/d/plan." + r1.substr(0, 12) + ".md";
  CHECK(on_card(kept) && text_of(kept) == v1);

  JsonDocument history = json(call("history/list", R"({"path":")" + path + R"("})", token));
  CHECK(history["versions"].size() == 1);
  const std::string id = history["versions"][0]["id"].as<std::string>();
  JsonDocument version = json(call("history/read", R"({"id":")" + id + R"("})", token));
  CHECK(version["content"].as<std::string>() == v1 && version["intact"] == true);

  // Moving it to the trash: a copy first, then the note leaves the notebook.
  CHECK(call("notes/delete", R"({"path":")" + path + R"(","base_revision":")" + r2 + R"("})", token)
            .status == 200);
  CHECK(!on_card(path));
  CHECK(on_card(".pocketbrain/trash/Projects/a/b/c/d/plan." + r2.substr(0, 12) + ".md"));
  history = json(call("history/list", R"({"path":")" + path + R"("})", token));
  CHECK(history["versions"].size() == 2);

  // What a cut can leave behind is not a note for the portal's list.
  put("Inbox/real.md", "real\n");
  put("Inbox/real.md.tmp", "stale copy");
  put("Inbox/half.md.part", "half");
  const JsonDocument notes = json(call("notes/list", R"({"folder":"Inbox"})", token));
  CHECK(notes["notes"].size() == 1);
  CHECK(notes["notes"][0]["path"].as<std::string>() == "Inbox/real.md");
}

}  // namespace

int main() {
  const fs::path root = fs::temp_directory_path() / "pb-test-hal-note-store";
  test_ordinary_use(root);
  test_recovery(root);
  test_power_cut_during_replace(root);
  test_power_cut_during_create_and_remove(root);
  test_full_card(root);
  test_portal_on_the_card(root);
  fs::remove_all(root);
  std::printf("test_hal_note_store: %d checks, %d failures\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
