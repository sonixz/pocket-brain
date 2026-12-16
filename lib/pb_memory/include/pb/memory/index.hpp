// Pocket Brain memory: a bounded BM25 lexical index over PARA notes.
// SPDX-License-Identifier: MIT
//
// Runs on the ESP32-S3 with no model: notes are tokenised (ASCII case folding,
// UTF-8 bytes kept, short English and French stop-word list), title and tags
// weigh more than the body, and every structure has a hard limit. Large
// allocations land in PSRAM on the device (CONFIG_SPIRAM_USE_MALLOC).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace pb::memory {

inline constexpr std::size_t kMaxIndexedNotes = 4000;
inline constexpr std::size_t kMaxTerms = 60000;
// Postings are (note, frequency) pairs, 8 bytes each. 250 000 is about 2 MB,
// up to 4 MB while vectors grow: it keeps the index well inside the X4 Pro's
// 8 MB PSRAM next to CrossPoint (Loop 005 pbbench: about 270 postings for a
// 300-word note). Allocation failure would abort the firmware (-fno-exceptions).
inline constexpr std::size_t kMaxPostings = 250000;
inline constexpr std::size_t kMaxIndexedBytesPerNote = 32 * 1024;
inline constexpr std::size_t kMaxTokenBytes = 32;
inline constexpr std::size_t kMaxQueryTerms = 16;
inline constexpr std::uint16_t kTitleWeight = 3;

// Lower-case ASCII, split on ASCII punctuation and spaces, keep UTF-8 bytes,
// drop tokens shorter than 2 bytes, longer than kMaxTokenBytes, or stop words.
std::vector<std::string> tokenize(std::string_view text);

struct SearchHit {
  std::uint32_t doc = 0;
  double score = 0;
};

struct IndexStats {
  std::size_t notes = 0;
  std::size_t terms = 0;
  std::size_t postings = 0;
  bool truncated = false;  // a limit was reached: some notes or terms are not indexed
};

class LexicalIndex {
 public:
  // Adds or replaces a note. Returns false when a limit refuses it.
  bool upsert(std::string_view path, std::string_view title, std::string_view tags,
              std::string_view body);
  bool remove(std::string_view path);
  void clear();

  [[nodiscard]] std::vector<SearchHit> search(std::string_view query, std::size_t limit) const;
  [[nodiscard]] const std::string& path_of(std::uint32_t doc) const { return docs_[doc].path; }
  [[nodiscard]] const std::string& title_of(std::uint32_t doc) const { return docs_[doc].title; }
  [[nodiscard]] IndexStats stats() const;

 private:
  struct Doc {
    std::string path;
    std::string title;
    std::uint32_t length = 0;  // weighted token count
    bool active = false;
  };
  struct Posting {
    std::uint32_t doc;
    std::uint16_t tf;  // weighted term frequency
  };

  std::vector<Doc> docs_;
  std::unordered_map<std::string, std::uint32_t> doc_by_path_;
  std::unordered_map<std::string, std::vector<Posting>> postings_;
  std::size_t active_docs_ = 0;
  std::size_t total_postings_ = 0;  // including those of replaced notes
  std::uint64_t total_length_ = 0;
  bool truncated_ = false;
};

}  // namespace pb::memory
