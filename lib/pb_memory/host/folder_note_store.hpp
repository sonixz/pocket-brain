// Pocket Brain memory: NoteStore over a host folder (pbsim and tests only).
// SPDX-License-Identifier: MIT
// Not built by PlatformIO (outside src/): the device uses CrossPoint's HalStorage.
#pragma once

#include <filesystem>
#include <utility>

#include "pb/memory/note_store.hpp"

namespace pb::memory {

class FolderNoteStore : public NoteStore, public NoteReplacer {
 public:
  explicit FolderNoteStore(std::filesystem::path root) : root_(std::move(root)) {}

  StoreStatus list(std::string_view folder, std::size_t max_depth, std::size_t max_entries,
                   std::vector<NoteInfo>& out) override;
  StoreStatus read(std::string_view path, std::size_t max_bytes, std::string& out) override;
  StoreStatus create(std::string_view path, std::string_view content) override;
  StoreStatus replace(std::string_view path, std::string_view content) override;

 private:
  std::filesystem::path root_;
};

}  // namespace pb::memory
