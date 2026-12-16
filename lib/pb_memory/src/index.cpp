// SPDX-License-Identifier: MIT
#include "pb/memory/index.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace pb::memory {
namespace {

constexpr double kK1 = 1.2;
constexpr double kB = 0.75;

constexpr std::array<std::string_view, 58> kStopWords = {
    "a",    "an",   "and",  "are", "as",   "at",  "be",   "by",   "for",  "from", "has",  "in",
    "is",   "it",   "its",  "of",  "on",   "or",  "that", "the",  "this", "to",   "was",  "were",
    "will", "with", "au",   "aux", "avec", "ce",  "ces",  "dans", "de",   "des",  "du",   "elle",
    "en",   "et",   "il",   "je",  "la",   "le",  "les",  "leur", "mais", "ne",   "nous", "ou",
    "par",  "pas",  "pour", "qu",  "que",  "qui", "sa",   "se",   "son",  "sur"};

bool is_stop_word(std::string_view token) {
  return std::find(kStopWords.begin(), kStopWords.end(), token) != kStopWords.end();
}

bool is_separator(unsigned char c) {
  if (c >= 0x80) {
    return false;  // part of a UTF-8 sequence: keep accented words whole
  }
  return !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'));
}

void count_terms(std::string_view text, std::uint16_t weight,
                 std::unordered_map<std::string, std::uint32_t>& counts, std::uint32_t& length) {
  for (std::string& token : tokenize(text)) {
    counts[std::move(token)] += weight;
    length += weight;
  }
}

}  // namespace

std::vector<std::string> tokenize(std::string_view text) {
  std::vector<std::string> tokens;
  std::string current;
  auto flush = [&]() {
    if (current.size() >= 2 && current.size() <= kMaxTokenBytes && !is_stop_word(current)) {
      tokens.push_back(current);
    }
    current.clear();
  };
  for (const char ch : text) {
    const auto c = static_cast<unsigned char>(ch);
    if (is_separator(c)) {
      flush();
      continue;
    }
    current.push_back(c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : ch);
  }
  flush();
  return tokens;
}

bool LexicalIndex::upsert(std::string_view path, std::string_view title, std::string_view tags,
                          std::string_view body) {
  remove(path);
  // Replaced notes leave a tombstone until the next rebuild; bound those too.
  if (active_docs_ >= kMaxIndexedNotes || docs_.size() >= 2 * kMaxIndexedNotes) {
    truncated_ = true;
    return false;
  }
  std::unordered_map<std::string, std::uint32_t> counts;
  std::uint32_t length = 0;
  count_terms(title, kTitleWeight, counts, length);
  count_terms(tags, kTitleWeight, counts, length);
  count_terms(body.substr(0, kMaxIndexedBytesPerNote), 1, counts, length);
  if (body.size() > kMaxIndexedBytesPerNote) {
    truncated_ = true;
  }
  if (total_postings_ + counts.size() > kMaxPostings) {
    truncated_ = true;  // memory budget reached: the note is not indexed
    return false;
  }

  const auto doc = static_cast<std::uint32_t>(docs_.size());
  docs_.push_back(Doc{std::string(path), std::string(title), length, true});
  doc_by_path_[std::string(path)] = doc;
  ++active_docs_;
  total_length_ += length;
  for (auto& [term, tf] : counts) {
    auto found = postings_.find(term);
    if (found == postings_.end()) {
      if (postings_.size() >= kMaxTerms) {
        truncated_ = true;
        continue;
      }
      found = postings_.emplace(term, std::vector<Posting>{}).first;
    }
    found->second.push_back(
        Posting{doc, static_cast<std::uint16_t>(std::min<std::uint32_t>(tf, 0xFFFF))});
    ++total_postings_;
  }
  return true;
}

bool LexicalIndex::remove(std::string_view path) {
  const auto found = doc_by_path_.find(std::string(path));
  if (found == doc_by_path_.end()) {
    return false;
  }
  Doc& doc = docs_[found->second];
  doc.active = false;  // postings are skipped at query time and dropped by clear()
  total_length_ -= doc.length;
  --active_docs_;
  doc_by_path_.erase(found);
  return true;
}

void LexicalIndex::clear() {
  docs_.clear();
  doc_by_path_.clear();
  postings_.clear();
  active_docs_ = 0;
  total_postings_ = 0;
  total_length_ = 0;
  truncated_ = false;
}

std::vector<SearchHit> LexicalIndex::search(std::string_view query, std::size_t limit) const {
  std::vector<SearchHit> hits;
  if (active_docs_ == 0 || limit == 0) {
    return hits;
  }
  std::vector<std::string> terms = tokenize(query);
  std::sort(terms.begin(), terms.end());
  terms.erase(std::unique(terms.begin(), terms.end()), terms.end());
  if (terms.size() > kMaxQueryTerms) {
    terms.resize(kMaxQueryTerms);
  }
  const double n = static_cast<double>(active_docs_);
  const double average = static_cast<double>(total_length_) / n;
  std::unordered_map<std::uint32_t, double> scores;
  for (const std::string& term : terms) {
    const auto found = postings_.find(term);
    if (found == postings_.end()) {
      continue;
    }
    std::size_t df = 0;
    for (const Posting& p : found->second) {
      df += docs_[p.doc].active ? 1U : 0U;
    }
    if (df == 0) {
      continue;
    }
    const double idf =
        std::log(1.0 + (n - static_cast<double>(df) + 0.5) / (static_cast<double>(df) + 0.5));
    for (const Posting& p : found->second) {
      const Doc& doc = docs_[p.doc];
      if (!doc.active) {
        continue;
      }
      const double tf = p.tf;
      const double norm = kK1 * (1.0 - kB + kB * static_cast<double>(doc.length) / average);
      scores[p.doc] += idf * tf * (kK1 + 1.0) / (tf + norm);
    }
  }
  hits.reserve(scores.size());
  for (const auto& [doc, score] : scores) {
    hits.push_back(SearchHit{doc, score});
  }
  std::sort(hits.begin(), hits.end(), [this](const SearchHit& a, const SearchHit& b) {
    if (a.score != b.score) {
      return a.score > b.score;
    }
    return docs_[a.doc].path < docs_[b.doc].path;  // stable order for equal scores
  });
  if (hits.size() > limit) {
    hits.resize(limit);
  }
  return hits;
}

IndexStats LexicalIndex::stats() const {
  IndexStats s;
  s.notes = active_docs_;
  s.terms = postings_.size();
  for (const auto& [term, list] : postings_) {
    s.postings += list.size();
  }
  s.truncated = truncated_;
  return s;
}

}  // namespace pb::memory
