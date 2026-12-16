// pbbench: indexes N synthetic notes with the real memory engine and reports
// time and heap. Host numbers (64-bit pointers and strings); the ESP32-S3 is
// 32-bit, so its heap use should be lower. Usage: pbbench [notes] [words-per-note]
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <new>
#include <string>
#include <vector>

#include "pb/mcp/crypto.hpp"
#include "pb/memory/engine.hpp"
#include "pb/memory/note_store.hpp"

namespace {

std::atomic<std::size_t> g_live{0};
std::atomic<std::size_t> g_peak{0};

void note_alloc(std::size_t size) {
  const std::size_t now = g_live.fetch_add(size) + size;
  std::size_t peak = g_peak.load();
  while (now > peak && !g_peak.compare_exchange_weak(peak, now)) {
  }
}

}  // namespace

// Counting allocator: each block carries its size in a 16-byte header. GCC
// cannot see that delete gets back the pointer new handed out, hence the pragmas.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Warray-bounds"
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
void* operator new(std::size_t size) {
  auto* raw = static_cast<unsigned char*>(std::malloc(size + 16));
  if (raw == nullptr) {
    throw std::bad_alloc();
  }
  *reinterpret_cast<std::size_t*>(raw) = size;
  note_alloc(size);
  return raw + 16;
}
void operator delete(void* block) noexcept {
  if (block == nullptr) {
    return;
  }
  auto* raw = static_cast<unsigned char*>(block) - 16;
  g_live.fetch_sub(*reinterpret_cast<std::size_t*>(raw));
  std::free(raw);
}
void operator delete(void* block, std::size_t /*size*/) noexcept { operator delete(block); }
#pragma GCC diagnostic pop

namespace {

// Deterministic generator (xorshift), so every run indexes the same notes.
class Xorshift {
 public:
  explicit Xorshift(std::uint64_t seed) : state_(seed) {}
  std::uint64_t next() {
    state_ ^= state_ << 13U;
    state_ ^= state_ >> 7U;
    state_ ^= state_ << 17U;
    return state_;
  }

 private:
  std::uint64_t state_;
};

class FixedRandom : public pb::mcp::RandomSource {
 public:
  void fill(std::uint8_t* out, std::size_t size) override {
    for (std::size_t i = 0; i < size; ++i) {
      out[i] = static_cast<std::uint8_t>(i);
    }
  }
};

// Notes held in memory, so the measure is the engine, not the disk.
class MemoryStore : public pb::memory::NoteStore {
 public:
  std::map<std::string, std::string> files;
  pb::memory::StoreStatus list(std::string_view folder, std::size_t /*max_depth*/,
                               std::size_t max_entries,
                               std::vector<pb::memory::NoteInfo>& out) override {
    const std::string prefix = std::string(folder) + "/";
    for (const auto& [path, text] : files) {
      if (out.size() >= max_entries) {
        break;
      }
      if (path.compare(0, prefix.size(), prefix) == 0) {
        out.push_back({path, text.size()});
      }
    }
    return pb::memory::StoreStatus::Ok;
  }
  pb::memory::StoreStatus read(std::string_view path, std::size_t max_bytes,
                               std::string& out) override {
    const auto it = files.find(std::string(path));
    if (it == files.end()) {
      return pb::memory::StoreStatus::NotFound;
    }
    if (it->second.size() > max_bytes) {
      return pb::memory::StoreStatus::TooLarge;
    }
    out = it->second;
    return pb::memory::StoreStatus::Ok;
  }
  pb::memory::StoreStatus create(std::string_view path, std::string_view content) override {
    files.emplace(std::string(path), std::string(content));
    return pb::memory::StoreStatus::Ok;
  }
};

// A vocabulary of 5 000 made-up words with a Zipf-like draw, like real prose.
std::vector<std::string> make_vocabulary(Xorshift& rng) {
  static const char* const kSyllables[] = {"ka", "lo", "mi", "ne", "ra", "su", "ti",
                                           "vo", "ze", "pa", "do", "fe", "gu", "hi",
                                           "jo", "be", "ci", "ma", "no", "te"};
  std::vector<std::string> words;
  for (int i = 0; i < 5000; ++i) {
    std::string word;
    const std::uint64_t parts = 2 + rng.next() % 3;
    for (std::uint64_t p = 0; p < parts; ++p) {
      word += kSyllables[rng.next() % 20];
    }
    words.push_back(word);
  }
  return words;
}

const std::string& draw(const std::vector<std::string>& words, Xorshift& rng) {
  // Squaring a uniform draw favours the first words (frequent ones).
  const double u = static_cast<double>(rng.next() % 1000000) / 1000000.0;
  return words[static_cast<std::size_t>(u * u * static_cast<double>(words.size() - 1))];
}

}  // namespace

int main(int argc, char** argv) {
  const std::size_t notes = argc > 1 ? std::strtoul(argv[1], nullptr, 10) : 1000;
  const std::size_t words_per_note = argc > 2 ? std::strtoul(argv[2], nullptr, 10) : 300;
  static const char* const kFolders[] = {"Inbox", "Projects", "Areas", "Resources", "Archives"};

  Xorshift rng(0x9E3779B97F4A7C15ULL);
  const std::vector<std::string> words = make_vocabulary(rng);
  MemoryStore store;
  std::size_t text_bytes = 0;
  for (std::size_t i = 0; i < notes; ++i) {
    std::string text = "---\ntitle: Note " + std::to_string(i) + " " + draw(words, rng) +
                       "\ntags: [" + draw(words, rng) + ", " + draw(words, rng) + "]\n---\n";
    for (std::size_t w = 0; w < words_per_note; ++w) {
      text += draw(words, rng);
      text += (w % 15 == 14) ? ".\n" : " ";
    }
    text_bytes += text.size();
    store.files.emplace(std::string(kFolders[i % 5]) + "/note-" + std::to_string(i) + ".md",
                        std::move(text));
  }

  FixedRandom random;
  const std::size_t before = g_live.load();
  g_peak.store(before);
  pb::memory::MemoryEngine engine(store, random);
  const auto start = std::chrono::steady_clock::now();
  const pb::memory::RebuildReport report = engine.rebuild();
  const auto built = std::chrono::steady_clock::now();
  const std::size_t index_live = g_live.load() - before;
  const std::size_t index_peak = g_peak.load() - before;

  constexpr int kQueries = 200;
  std::size_t hits = 0;
  for (int q = 0; q < kQueries; ++q) {
    const std::string query = draw(words, rng) + " " + draw(words, rng);
    hits += engine.search(query, 10).size();
  }
  const auto searched = std::chrono::steady_clock::now();

  const auto ms = [](auto a, auto b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
  };
  const pb::memory::IndexStats stats = engine.stats();
  std::printf("pbbench: %zu notes, %zu words each, %zu KB of text\n", notes, words_per_note,
              text_bytes / 1024);
  std::printf("indexed %zu, skipped %zu, truncated %s; %zu terms, %zu postings\n", report.indexed,
              report.skipped, stats.truncated ? "yes" : "no", stats.terms, stats.postings);
  std::printf("rebuild: %.1f ms; index heap kept %zu KB, peak during rebuild %zu KB\n",
              ms(start, built), index_live / 1024, index_peak / 1024);
  std::printf("search: %d queries in %.1f ms (%.2f ms each), %zu results\n", kQueries,
              ms(built, searched), ms(built, searched) / kQueries, hits);
  return report.indexed > 0 ? 0 : 1;  // a memory-budget refusal is reported, not a failure
}
