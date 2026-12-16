// SPDX-License-Identifier: GPL-3.0-or-later
#include "HalNoteStore.h"

#include <HalStorage.h>

#include "util/TaskWatchdog.h"

namespace pocketbrain {
namespace {

constexpr const char* kModule = "PBNOTE";
constexpr std::size_t kMaxNameBytes = 96;

std::string card_path(std::string_view relative) { return "/" + std::string(relative); }

void walk(HalFile& dir, const std::string& relative, std::size_t depth, std::size_t max_depth,
          std::size_t max_entries, std::vector<pb::memory::NoteInfo>& out) {
  char name[kMaxNameBytes];
  while (out.size() < max_entries) {
    HalFile entry = dir.openNextFile();
    if (!entry) {
      return;
    }
    resetTaskWatchdogIfSubscribed();
    const std::size_t length = entry.getName(name, sizeof name);
    if (length == 0 || length >= sizeof name - 1) {
      continue;  // nameless or too long for a note path segment anyway
    }
    const std::string child = relative + "/" + std::string(name, length);
    if (entry.isDirectory()) {
      if (depth + 1 < max_depth) {
        walk(entry, child, depth + 1, max_depth, max_entries, out);
      }
    } else {
      out.push_back(pb::memory::NoteInfo{child, entry.fileSize64()});
    }
  }
}

}  // namespace

pb::memory::StoreStatus HalNoteStore::list(std::string_view folder, std::size_t max_depth,
                                           std::size_t max_entries, std::vector<pb::memory::NoteInfo>& out) {
  HalFile dir = Storage.open(card_path(folder).c_str());
  if (!dir || !dir.isDirectory()) {
    return pb::memory::StoreStatus::NotFound;
  }
  walk(dir, std::string(folder), 1, max_depth, max_entries, out);
  return pb::memory::StoreStatus::Ok;
}

pb::memory::StoreStatus HalNoteStore::read(std::string_view path, std::size_t max_bytes, std::string& out) {
  resetTaskWatchdogIfSubscribed();
  const std::string full = card_path(path);
  HalFile file;
  if (!Storage.openFileForRead(kModule, full, file) || file.isDirectory()) {
    return pb::memory::StoreStatus::NotFound;
  }
  if (file.fileSize64() > max_bytes) {
    return pb::memory::StoreStatus::TooLarge;
  }
  file.close();
  out.clear();
  if (!Storage.readFileToString(kModule, full, max_bytes, out)) {
    // readFileToString refuses empty files; an empty note is still a note.
    return out.empty() ? pb::memory::StoreStatus::Ok : pb::memory::StoreStatus::IoError;
  }
  return pb::memory::StoreStatus::Ok;
}

pb::memory::StoreStatus HalNoteStore::create(std::string_view path, std::string_view content) {
  const std::string full = card_path(path);
  if (Storage.exists(full.c_str())) {
    return pb::memory::StoreStatus::Exists;
  }
  const std::size_t slash = full.rfind('/');
  if (slash > 0 && !Storage.ensureDirectoryExists(full.substr(0, slash).c_str())) {
    return pb::memory::StoreStatus::IoError;
  }
  // Write to a temporary name, then move into place: a power cut never leaves half a note.
  const std::string tmp = full + ".tmp";
  HalFile file;
  if (!Storage.openFileForWrite(kModule, tmp, file)) {
    return pb::memory::StoreStatus::IoError;
  }
  const std::size_t written = file.write(content.data(), content.size());
  file.close();
  if (written != content.size() || !Storage.rename(tmp.c_str(), full.c_str())) {
    Storage.remove(tmp.c_str());
    return pb::memory::StoreStatus::IoError;
  }
  return pb::memory::StoreStatus::Ok;
}

}  // namespace pocketbrain
