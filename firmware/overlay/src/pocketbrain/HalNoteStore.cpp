// SPDX-License-Identifier: GPL-3.0-or-later
#include "HalNoteStore.h"

#include <HalStorage.h>

#include "util/TaskWatchdog.h"

namespace pocketbrain {
namespace {

constexpr const char* kModule = "PBNOTE";
constexpr std::size_t kMaxNameBytes = 96;
// The temporary name of a note being replaced. Once the old note is removed, this file is
// the whole new note: recovery may put it in place.
constexpr std::string_view kTmpSuffix = ".tmp";
// The temporary name of a note being created. A power cut can leave it half written, and
// no older note exists to tell: recovery must never take it for a note, so it has its own
// suffix (up to RC5 both used ".tmp").
constexpr std::string_view kPartSuffix = ".part";

std::string card_path(std::string_view relative) { return "/" + std::string(relative); }

// After a power cut in the middle of a replace: the new note is put in place if only its
// temporary copy is left. True when it did so.
bool recover_replaced(const std::string& full) {
  const std::string tmp = full + std::string(kTmpSuffix);
  return !Storage.exists(full.c_str()) && Storage.exists(tmp.c_str()) &&
         Storage.rename(tmp.c_str(), full.c_str());
}

// Writes the whole note under a temporary name, then moves it into place: a power cut never
// leaves half a note. With `over`, an older note of that name gives way; the card's file
// system cannot swap the two in one step, so recover_replaced() covers the moment in between.
bool write_whole(const std::string& full, std::string_view content, bool over) {
  resetTaskWatchdogIfSubscribed();
  const std::size_t slash = full.rfind('/');
  if (slash > 0 && !Storage.ensureDirectoryExists(full.substr(0, slash).c_str())) {
    return false;
  }
  const std::string tmp = full + std::string(over ? kTmpSuffix : kPartSuffix);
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
  const std::size_t first = out.size();
  walk(dir, std::string(folder), 1, max_depth, max_entries, out);
  dir.close();  // nothing is renamed while the folder is being read
  // A note a cut left under its temporary name is put back and listed as the note it is.
  for (std::size_t i = first; i < out.size(); ++i) {
    std::string& path = out[i].path;
    if (path.size() > kTmpSuffix.size() &&
        path.compare(path.size() - kTmpSuffix.size(), kTmpSuffix.size(), kTmpSuffix) == 0) {
      const std::string note = path.substr(0, path.size() - kTmpSuffix.size());
      resetTaskWatchdogIfSubscribed();
      if (recover_replaced(card_path(note))) {
        path = note;
      }
    }
  }
  return pb::memory::StoreStatus::Ok;
}

pb::memory::StoreStatus HalNoteStore::read(std::string_view path, std::size_t max_bytes, std::string& out) {
  resetTaskWatchdogIfSubscribed();
  const std::string full = card_path(path);
  HalFile file;
  // Recovery is tried only when the note is not there, so reading a note costs what it did.
  if (!Storage.openFileForRead(kModule, full, file) &&
      (!recover_replaced(full) || !Storage.openFileForRead(kModule, full, file))) {
    return pb::memory::StoreStatus::NotFound;
  }
  if (file.isDirectory()) {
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
  // A note left under its temporary name is a note: creating over it would lose it.
  if (Storage.exists(full.c_str()) || recover_replaced(full)) {
    return pb::memory::StoreStatus::Exists;
  }
  return write_whole(full, content, false) ? pb::memory::StoreStatus::Ok : pb::memory::StoreStatus::IoError;
}

pb::memory::StoreStatus HalNoteReplacer::replace(std::string_view path, std::string_view content) {
  const std::string full = card_path(path);
  return write_whole(full, content, true) ? pb::memory::StoreStatus::Ok : pb::memory::StoreStatus::IoError;
}

void HalNoteReplacer::recover(std::string_view path) { recover_replaced(card_path(path)); }

pb::memory::StoreStatus HalNoteRemover::remove(std::string_view path) {
  resetTaskWatchdogIfSubscribed();
  const std::string full = card_path(path);
  if (!Storage.exists(full.c_str())) {
    return pb::memory::StoreStatus::NotFound;
  }
  return Storage.remove(full.c_str()) ? pb::memory::StoreStatus::Ok : pb::memory::StoreStatus::IoError;
}

}  // namespace pocketbrain
