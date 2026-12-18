// Stand-in for CrossPoint's HalStorage (the microSD card), for host tests of the
// firmware's own note store (firmware/overlay/src/pocketbrain/HalNoteStore.cpp).
// SPDX-License-Identifier: MIT
//
// The card is a folder of the computer. The stand-in keeps the rules of the real card
// that matter to the store: nothing is atomic, a rename refuses a name that exists, and
// readFileToString refuses an empty file. It can be full. It can also cut the power: after a set
// number of changes to the card, the next one is done by half (a write) or not at all, and no later
// change happens. The code under test keeps running, as it cannot on a reader, but it can no longer
// touch the card: the folder is left as a cut would leave it.
//
// It is a stand-in, not the card: what SdFat and a real card do is not tested here.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

namespace fake_hal {

struct Card {
  std::filesystem::path root;
  long changes_left = -1;  // -1: no cut planned; 0: the power is off
  long changes_done = 0;
  long room_left = -1;  // bytes of room on the card; -1: plenty

  // True when one more change to the card may happen.
  bool change() {
    if (changes_left == 0) {
      return false;
    }
    if (changes_left > 0) {
      --changes_left;
    }
    ++changes_done;
    return true;
  }
  [[nodiscard]] std::filesystem::path at(const std::string& path) const {
    return root / std::filesystem::path(path).relative_path();
  }
};

inline Card& card() {
  static Card instance;
  return instance;
}

}  // namespace fake_hal

class HalFile {
 public:
  HalFile() = default;

  explicit operator bool() const { return open_; }
  [[nodiscard]] bool isDirectory() const { return open_ && directory_; }

  HalFile openNextFile() {
    HalFile next;
    if (!open_ || !directory_ || index_ >= entries_.size()) {
      return next;
    }
    next.path_ = entries_[index_++];
    next.open_ = true;
    std::error_code error;
    next.directory_ = std::filesystem::is_directory(next.path_, error);
    if (next.directory_) {
      next.read_entries();
    }
    return next;
  }

  std::size_t getName(char* name, std::size_t size) const {
    const std::string leaf = path_.filename().string();
    if (size == 0 || leaf.size() >= size) {
      return 0;
    }
    leaf.copy(name, leaf.size());
    name[leaf.size()] = '\0';
    return leaf.size();
  }

  [[nodiscard]] std::uint64_t fileSize64() const {
    std::error_code error;
    const auto size = std::filesystem::file_size(path_, error);
    return error ? 0 : static_cast<std::uint64_t>(size);
  }

  // A write that the power cut interrupts leaves half of it on the card.
  std::size_t write(const void* data, std::size_t size) {
    if (!open_ || !writing_) {
      return 0;
    }
    const bool whole = fake_hal::card().change();
    if (!whole && cut_seen_) {
      return 0;
    }
    cut_seen_ = !whole;
    std::size_t count = whole ? size : size / 2;
    // A full card takes what fits and says so; nothing else goes wrong.
    long& room = fake_hal::card().room_left;
    if (room >= 0) {
      count = std::min(count, static_cast<std::size_t>(room));
      room -= static_cast<long>(count);
    }
    std::ofstream out(path_, std::ios::binary | std::ios::app);
    out.write(static_cast<const char*>(data), static_cast<std::streamsize>(count));
    return out ? count : 0;
  }

  bool close() {
    open_ = false;
    return true;
  }

 private:
  friend class HalStorage;

  void read_entries() {
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(path_, error)) {
      entries_.push_back(entry.path());
    }
  }

  std::filesystem::path path_;
  std::vector<std::filesystem::path> entries_;
  std::size_t index_ = 0;
  bool open_ = false;
  bool directory_ = false;
  bool writing_ = false;
  bool cut_seen_ = false;
};

class HalStorage {
 public:
  static HalStorage& getInstance() {
    static HalStorage instance;
    return instance;
  }

  bool exists(const char* path) {
    std::error_code error;
    return std::filesystem::exists(fake_hal::card().at(path), error);
  }

  bool remove(const char* path) {
    std::error_code error;
    const auto full = fake_hal::card().at(path);
    if (!std::filesystem::is_regular_file(full, error) || !fake_hal::card().change()) {
      return false;
    }
    return std::filesystem::remove(full, error);
  }

  // As on a FAT card: a rename never replaces a file that is there.
  bool rename(const char* from, const char* to) {
    std::error_code error;
    const auto source = fake_hal::card().at(from);
    const auto target = fake_hal::card().at(to);
    if (!std::filesystem::exists(source, error) || std::filesystem::exists(target, error) ||
        !fake_hal::card().change()) {
      return false;
    }
    std::filesystem::rename(source, target, error);
    return !error;
  }

  bool ensureDirectoryExists(const char* path) {
    std::error_code error;
    const auto full = fake_hal::card().at(path);
    if (std::filesystem::is_directory(full, error)) {
      return true;
    }
    if (!fake_hal::card().change()) {
      return false;
    }
    std::filesystem::create_directories(full, error);
    return !error;
  }

  HalFile open(const char* path) {
    HalFile file;
    std::error_code error;
    file.path_ = fake_hal::card().at(path);
    file.open_ = std::filesystem::exists(file.path_, error);
    file.directory_ = file.open_ && std::filesystem::is_directory(file.path_, error);
    if (file.directory_) {
      file.read_entries();
    }
    return file;
  }

  bool openFileForRead(const char* /*module*/, const std::string& path, HalFile& file) {
    file = open(path.c_str());
    return static_cast<bool>(file);
  }

  // Creating the file is a change to the card of its own: a cut can leave it empty.
  bool openFileForWrite(const char* /*module*/, const std::string& path, HalFile& file) {
    file = HalFile();
    if (!fake_hal::card().change()) {
      return false;
    }
    file.path_ = fake_hal::card().at(path);
    std::ofstream out(file.path_, std::ios::binary | std::ios::trunc);
    file.open_ = static_cast<bool>(out);
    file.writing_ = true;
    return file.open_;
  }

  // Like the real one, it refuses an empty file and leaves `out` empty.
  bool readFileToString(const char* /*module*/, const std::string& path, std::size_t cap,
                        std::string& out) {
    std::ifstream in(fake_hal::card().at(path), std::ios::binary);
    if (!in) {
      return false;
    }
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    if (out.empty() || out.size() > cap) {
      out.clear();
      return false;
    }
    return true;
  }
};

// The firmware's code says Storage.exists(...).
#define Storage HalStorage::getInstance()  // NOLINT(cppcoreguidelines-macro-usage)
