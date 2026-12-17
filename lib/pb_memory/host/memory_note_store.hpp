// Pocket Brain memory: a card held in memory, for the host tests and tools.
// SPDX-License-Identifier: MIT
#pragma once

#include <map>
#include <string>

#include "pb/memory/note_store.hpp"

namespace pb::memory {

class MemoryNoteStore : public NoteStore, public NoteReplacer {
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
    if (fail_writes) {
      return StoreStatus::IoError;
    }
    if (files.count(std::string(path)) != 0) {
      return StoreStatus::Exists;
    }
    files[std::string(path)] = std::string(content);
    return StoreStatus::Ok;
  }
  StoreStatus replace(std::string_view path, std::string_view content) override {
    if (fail_writes) {
      return StoreStatus::IoError;
    }
    ++replaced;
    files[std::string(path)] = std::string(content);
    return StoreStatus::Ok;
  }

  std::map<std::string, std::string> files;
  int replaced = 0;
  bool fail_writes = false;  // a card that refuses every write
};

}  // namespace pb::memory
