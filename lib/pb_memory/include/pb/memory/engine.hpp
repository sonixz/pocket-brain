// Pocket Brain memory: the engine agents talk to through MCP.
// SPDX-License-Identifier: MIT
//
// Wraps a NoteStore and a LexicalIndex. Every path from outside goes through
// pb::validate_note_path. Captures land in Inbox/ and are indexed at once.
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "pb/mcp/crypto.hpp"
#include "pb/mcp/notebook_tools.hpp"
#include "pb/memory/index.hpp"
#include "pb/memory/note_store.hpp"

namespace pb::memory {

inline constexpr std::size_t kMaxNoteReadBytes = 256 * 1024;  // same as pbcard (Loop 001)
inline constexpr std::size_t kMaxListedNotes = 4000;
inline constexpr std::size_t kExcerptBytes = 200;
inline constexpr std::size_t kMaxSearchResults = 20;
inline constexpr std::size_t kMaxCheckinsListed = 200;

struct RebuildReport {
  std::size_t listed = 0;
  std::size_t indexed = 0;
  std::size_t skipped = 0;  // invalid path, unreadable, too large or refused by a limit
  bool truncated = false;
};

struct SearchResult {
  std::string path;
  std::string title;
  double score = 0;
  std::string excerpt;  // around the first matching term, single line
};

struct ReadResult {
  bool ok = false;
  std::string error;
  std::string text;
};

class MemoryEngine : public pb::mcp::NoteSink {
 public:
  MemoryEngine(NoteStore& store, pb::mcp::RandomSource& random) : store_(store), random_(random) {}

  RebuildReport rebuild();
  [[nodiscard]] std::vector<SearchResult> search(std::string_view query, std::size_t limit);
  ReadResult read(std::string_view path);
  // Notes under one PARA folder ("" = all five), sorted by path.
  std::vector<NoteInfo> list(std::string_view folder, std::size_t limit, bool& truncated);
  pb::mcp::CaptureResult capture(std::string_view title, std::string_view markdown) override;
  // Creates a note at a checked path and indexes it (habit notes, D-029).
  StoreStatus create_note(std::string_view path, std::string_view markdown);
  NoteStore& store() noexcept { return store_; }

  // The index follows a note that was written or removed without the engine. The web
  // portal does that: it holds its own replacer and remover, which the engine must
  // never hold (D-032, D-043). Neither call touches the card.
  // note_written() keeps the rules of rebuild(): a path that is not a note of the
  // notebook, or a text over the read limit, leaves the index without that note and
  // returns false. It also returns false when a limit of the index refuses the note;
  // stats().truncated then says so, and the next rebuild() puts it right.
  bool note_written(std::string_view path, std::string_view markdown);
  // True when the note was in the index.
  bool note_removed(std::string_view path);

  [[nodiscard]] IndexStats stats() const { return index_.stats(); }

 private:
  bool index_note(const std::string& path, std::string_view text);

  NoteStore& store_;
  pb::mcp::RandomSource& random_;
  LexicalIndex index_;
};

// "Meeting notes: Q3!" -> "meeting-notes-q3" (ASCII, at most 40 bytes, "note" if empty).
std::string slugify(std::string_view title);

}  // namespace pb::memory
