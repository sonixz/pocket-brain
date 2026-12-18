// SPDX-License-Identifier: MIT
#include "pb/memory/engine.hpp"

#include <algorithm>
#include <array>
#include <utility>

#include "pb/front_matter.hpp"
#include "pb/note_path.hpp"
#include "pb/para.hpp"

namespace pb::memory {
namespace {

bool is_note_file(std::string_view path) {
  return path.size() > 3 && path.substr(path.size() - 3) == ".md";
}

std::string join_list(const pb::FrontMatterField* field) {
  std::string out;
  if (field == nullptr) {
    return out;
  }
  if (!field->is_list) {
    return std::string(field->value);
  }
  for (std::string_view item : field->list) {
    out.append(item).push_back(' ');
  }
  return out;
}

std::string fallback_title(std::string_view path) {
  const std::size_t slash = path.rfind('/');
  std::string_view name = slash == std::string_view::npos ? path : path.substr(slash + 1);
  if (name.size() > 3) {
    name.remove_suffix(3);  // ".md"
  }
  return std::string(name);
}

// One line of text around the first query term found in `body`.
std::string make_excerpt(std::string_view body, const std::vector<std::string>& terms) {
  std::string lower(body.substr(0, kMaxIndexedBytesPerNote));
  std::transform(lower.begin(), lower.end(), lower.begin(), [](char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
  });
  std::size_t at = std::string::npos;
  for (const std::string& term : terms) {
    at = std::min(at, lower.find(term));
  }
  std::size_t start =
      at == std::string::npos || at < kExcerptBytes / 3 ? 0 : at - kExcerptBytes / 3;
  // Do not start inside a UTF-8 sequence.
  while (start > 0 && (static_cast<unsigned char>(body[start]) & 0xC0) == 0x80) {
    --start;
  }
  std::size_t end = std::min(body.size(), start + kExcerptBytes);
  while (end < body.size() && (static_cast<unsigned char>(body[end]) & 0xC0) == 0x80) {
    ++end;
  }
  std::string out;
  for (char c : body.substr(start, end - start)) {
    const bool space = c == '\n' || c == '\r' || c == '\t';
    if (space && !out.empty() && out.back() == ' ') {
      continue;
    }
    out.push_back(space ? ' ' : c);
  }
  if (start > 0) {
    out.insert(0, "…");
  }
  if (end < body.size()) {
    out.append("…");
  }
  return out;
}

}  // namespace

namespace {

// ASCII letters for the Latin-1 letters of UTF-8 sequences 0xC3 0x80..0xBF
// (À to ÿ), so « Décisions » gives "decisions". Empty = not a letter.
constexpr const char* kLatin1Fold[64] = {
    "a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i",  "i",   // C3 80..8F
    "d", "n", "o", "o", "o", "o", "o",  "",  "o", "u", "u", "u", "u", "y", "th", "ss",  // C3 90..9F
    "a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i",  "i",   // C3 A0..AF
    "d", "n", "o", "o", "o", "o", "o",  "",  "o", "u", "u", "u", "u", "y", "th", "y",   // C3 B0..BF
};

// The ASCII spelling of the UTF-8 letter at title[i], and its byte length.
// Returns an empty spelling for anything that is not a letter or a digit.
std::string_view fold_letter(std::string_view title, std::size_t i, std::size_t& length) {
  static constexpr std::string_view kLower = "abcdefghijklmnopqrstuvwxyz0123456789";
  length = 1;
  const auto c = static_cast<unsigned char>(title[i]);
  if (c >= 'a' && c <= 'z') {
    return kLower.substr(static_cast<std::size_t>(c - 'a'), 1);
  }
  if (c >= 'A' && c <= 'Z') {
    return kLower.substr(static_cast<std::size_t>(c - 'A'), 1);
  }
  if (c >= '0' && c <= '9') {
    return kLower.substr(26U + static_cast<std::size_t>(c - '0'), 1);
  }
  if (i + 1 < title.size()) {
    const auto next = static_cast<unsigned char>(title[i + 1]);
    if (c == 0xC3 && next >= 0x80 && next <= 0xBF) {
      length = 2;
      return kLatin1Fold[static_cast<std::size_t>(next - 0x80)];
    }
    if (c == 0xC5 && (next == 0x92 || next == 0x93)) {  // Œ œ
      length = 2;
      return "oe";
    }
  }
  return {};
}

}  // namespace

std::string slugify(std::string_view title) {
  constexpr std::size_t kMaxSlug = 40;
  std::string slug;
  std::size_t i = 0;
  while (i < title.size() && slug.size() < kMaxSlug) {
    std::size_t length = 1;
    const std::string_view letters = fold_letter(title, i, length);
    i += length;
    if (!letters.empty()) {
      slug.append(letters.substr(0, kMaxSlug - slug.size()));
    } else if (!slug.empty() && slug.back() != '-') {
      slug.push_back('-');
    }
  }
  while (!slug.empty() && slug.back() == '-') {
    slug.pop_back();
  }
  return slug.empty() ? std::string("note") : slug;
}

bool MemoryEngine::index_note(const std::string& path, std::string_view text) {
  const pb::FrontMatter fm = pb::parse_front_matter(text);
  std::string title;
  std::string tags;
  std::string_view body = text;
  if (fm.ok() && fm.present) {
    const pb::FrontMatterField* t = fm.find("title");
    title = t != nullptr ? std::string(t->value) : std::string();
    tags = join_list(fm.find("tags"));
    body = fm.body;
  }
  if (title.empty()) {
    title = fallback_title(path);
  }
  return index_.upsert(path, title, tags, body);
}

bool MemoryEngine::note_written(std::string_view path, std::string_view markdown) {
  if (!is_note_file(path) || !pb::validate_note_path(path).ok() ||
      markdown.size() > kMaxNoteReadBytes) {
    index_.remove(path);  // rebuild() would skip it: an older text must not stay searchable
    return false;
  }
  return index_note(std::string(path), markdown);
}

bool MemoryEngine::note_removed(std::string_view path) { return index_.remove(path); }

RebuildReport MemoryEngine::rebuild() {
  RebuildReport report;
  index_.clear();
  std::vector<NoteInfo> notes;
  for (pb::Place place : pb::kAllPlaces) {
    store_.list(pb::folder_name(place), pb::kMaxDepth, kMaxListedNotes, notes);
  }
  report.listed = notes.size();
  report.truncated = notes.size() >= kMaxListedNotes;
  std::string text;
  for (const NoteInfo& note : notes) {
    if (!is_note_file(note.path) || !pb::validate_note_path(note.path).ok() ||
        note.size > kMaxNoteReadBytes ||
        store_.read(note.path, kMaxNoteReadBytes, text) != StoreStatus::Ok) {
      ++report.skipped;
      continue;
    }
    if (index_note(note.path, text)) {
      ++report.indexed;
    } else {
      ++report.skipped;
    }
  }
  report.truncated = report.truncated || index_.stats().truncated;
  return report;
}

std::vector<SearchResult> MemoryEngine::search(std::string_view query, std::size_t limit) {
  std::vector<SearchResult> results;
  const std::vector<std::string> terms = tokenize(query);
  std::string text;
  for (const SearchHit& hit : index_.search(query, std::min(limit, kMaxSearchResults))) {
    SearchResult r;
    r.path = index_.path_of(hit.doc);
    r.title = index_.title_of(hit.doc);
    r.score = hit.score;
    if (store_.read(r.path, kMaxNoteReadBytes, text) == StoreStatus::Ok) {
      const pb::FrontMatter fm = pb::parse_front_matter(text);
      r.excerpt = make_excerpt(fm.ok() ? fm.body : std::string_view(text), terms);
    }
    results.push_back(std::move(r));
  }
  return results;
}

ReadResult MemoryEngine::read(std::string_view path) {
  ReadResult result;
  const pb::PathCheck check = pb::validate_note_path(path);
  if (!check.ok()) {
    result.error = std::string("invalid note path: ") + std::string(pb::describe(check.error));
    return result;
  }
  const StoreStatus status = store_.read(path, kMaxNoteReadBytes, result.text);
  if (status != StoreStatus::Ok) {
    result.text.clear();
    result.error = std::string(describe(status));
    return result;
  }
  result.ok = true;
  return result;
}

std::vector<NoteInfo> MemoryEngine::list(std::string_view folder, std::size_t limit,
                                         bool& truncated) {
  std::vector<NoteInfo> notes;
  truncated = false;
  for (pb::Place place : pb::kAllPlaces) {
    if (!folder.empty() && folder != pb::folder_name(place)) {
      continue;
    }
    store_.list(pb::folder_name(place), pb::kMaxDepth, kMaxListedNotes, notes);
  }
  notes.erase(
      std::remove_if(notes.begin(), notes.end(),
                     [](const NoteInfo& n) { return !pb::validate_note_path(n.path).ok(); }),
      notes.end());
  std::sort(notes.begin(), notes.end(),
            [](const NoteInfo& a, const NoteInfo& b) { return a.path < b.path; });
  if (notes.size() > limit) {
    notes.resize(limit);
    truncated = true;
  }
  return notes;
}

pb::mcp::CaptureResult MemoryEngine::capture(std::string_view title, std::string_view markdown) {
  for (int attempt = 0; attempt < 4; ++attempt) {
    std::array<std::uint8_t, 3> suffix{};
    random_.fill(suffix.data(), suffix.size());
    const std::string path =
        "Inbox/" + slugify(title) + "-" + pb::mcp::to_hex(suffix.data(), suffix.size()) + ".md";
    if (!pb::validate_note_path(path).ok()) {
      return pb::mcp::CaptureResult{false, {}, "generated name is not a valid note path"};
    }
    const StoreStatus status = store_.create(path, markdown);
    if (status == StoreStatus::Exists) {
      continue;
    }
    if (status != StoreStatus::Ok) {
      return pb::mcp::CaptureResult{false, {}, std::string(describe(status))};
    }
    index_note(path, markdown);
    return pb::mcp::CaptureResult{true, path, {}};
  }
  return pb::mcp::CaptureResult{false, {}, "could not find a free note name"};
}

StoreStatus MemoryEngine::create_note(std::string_view path, std::string_view markdown) {
  if (!pb::validate_note_path(path).ok()) {
    return StoreStatus::IoError;
  }
  const StoreStatus status = store_.create(path, markdown);
  if (status == StoreStatus::Ok) {
    index_note(std::string(path), markdown);
  }
  return status;
}

std::string_view describe(StoreStatus status) noexcept {
  switch (status) {
    case StoreStatus::Ok:
      return "ok";
    case StoreStatus::NotFound:
      return "note not found";
    case StoreStatus::Exists:
      return "note already exists";
    case StoreStatus::TooLarge:
      return "note is larger than 256 KB";
    case StoreStatus::IoError:
      return "storage error";
  }
  return "storage error";
}

}  // namespace pb::memory
