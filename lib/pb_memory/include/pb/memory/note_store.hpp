// Pocket Brain memory: storage interface for the notebook on the microSD card.
// SPDX-License-Identifier: MIT
//
// Paths are card-relative ("Projects/pocket-brain.md"). Implementations do not
// check paths: MemoryEngine runs pb::validate_note_path on every path before
// it reaches a store, so a store only ever sees paths inside a PARA folder.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace pb::memory {

struct NoteInfo {
  std::string path;
  std::uint64_t size = 0;
};

enum class StoreStatus { Ok, NotFound, Exists, TooLarge, IoError };

class NoteStore {
 public:
  virtual ~NoteStore() = default;
  // Appends every regular file under `folder` (a PARA folder name), recursively,
  // at most `max_depth` levels deep, up to `max_entries` entries in total in `out`.
  virtual StoreStatus list(std::string_view folder, std::size_t max_depth, std::size_t max_entries,
                           std::vector<NoteInfo>& out) = 0;
  // Reads at most `max_bytes`; TooLarge when the file is bigger.
  virtual StoreStatus read(std::string_view path, std::size_t max_bytes, std::string& out) = 0;
  // Creates a new file; Exists when the path is taken. Creates missing folders.
  virtual StoreStatus create(std::string_view path, std::string_view content) = 0;
};

// Writes a note in place of an earlier one (or creates it). Kept apart from
// NoteStore on purpose: the MCP engine holds a NoteStore, so no agent request
// can reach this. Only the device's own screens use it, for the day note.
class NoteReplacer {
 public:
  virtual ~NoteReplacer() = default;
  virtual StoreStatus replace(std::string_view path, std::string_view content) = 0;
};

std::string_view describe(StoreStatus status) noexcept;

}  // namespace pb::memory
