// SPDX-License-Identifier: GPL-3.0-or-later
#include "HalNoteStore.h"

#include <HalStorage.h>

#include "util/TaskWatchdog.h"

namespace pocketbrain {
namespace {

constexpr const char* kModule = "PBNOTE";
constexpr std::size_t kMaxNameBytes = 96;
constexpr const char* kTmpSuffix = ".tmp";

std::string card_path(std::string_view relative) { return "/" + std::string(relative); }

// Writes the whole note under a temporary name, then moves it into place: a power cut never
// leaves half a note. With `over`, an older note of that name gives way; the card's file
// system cannot swap the two in one step, so recover() covers the moment in between.
bool write_whole(const std::string& full, std::string_view content, bool over) {
  resetTaskWatchdogIfSubscribed();
  const std::size_t slash = full.rfind('/');
  if (slash > 0 && !Storage.ensureDirectoryExists(full.substr(0, slash).c_str())) {
    return false;
  }
  const std::string tmp = full + kTmpSuffix;
  Storage.remove(tmp.c_str());  // left by an earlier cut
  HalFile file;
  if (!Storage.openFileForWrite(kModule, tmp, file)) {
    return false;
  }
  const std::size_t written = file.write(content.data(), content.size());
  file.close();
  if (written != content.size()) {
    Storage.remove(tmp.c_str());
    return false;
  }
  if (over && Storage.exists(full.c_str()) && !Storage.remove(full.c_str())) {
    Storage.remove(tmp.c_str());
    return false;
  }
  if (!Storage.rename(tmp.c_str(), full.c_str())) {
    // With `over` the old note is gone already: keep the temporary copy for recover().
    if (!over) {
      Storage.remove(tmp.c_str());
    }
    return false;
  }
  return true;
}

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
  return write_whole(full, content, false) ? pb::memory::StoreStatus::Ok : pb::memory::StoreStatus::IoError;
}

pb::memory::StoreStatus HalNoteReplacer::replace(std::string_view path, std::string_view content) {
  const std::string full = card_path(path);
  return write_whole(full, content, true) ? pb::memory::StoreStatus::Ok : pb::memory::StoreStatus::IoError;
}

void HalNoteReplacer::recover(std::string_view path) {
  const std::string full = card_path(path);
  const std::string tmp = full + kTmpSuffix;
  if (!Storage.exists(full.c_str()) && Storage.exists(tmp.c_str())) {
    Storage.rename(tmp.c_str(), full.c_str());
  }
}

}  // namespace pocketbrain
