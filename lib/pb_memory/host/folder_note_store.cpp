// SPDX-License-Identifier: MIT
#include "folder_note_store.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <fstream>

namespace fs = std::filesystem;

namespace pb::memory {

StoreStatus FolderNoteStore::list(std::string_view folder, std::size_t max_depth,
                                  std::size_t max_entries, std::vector<NoteInfo>& out) {
  std::error_code ec;
  const fs::path base = root_ / std::string(folder);
  if (!fs::is_directory(base, ec)) {
    return StoreStatus::NotFound;
  }
  // Symlinks are not followed: a card has none, and following them could leave the root.
  fs::recursive_directory_iterator it(base, fs::directory_options::none, ec);
  for (; !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
    if (out.size() >= max_entries) {
      break;
    }
    if (static_cast<std::size_t>(it.depth()) + 1 >= max_depth) {
      it.disable_recursion_pending();
    }
    if (!it->is_regular_file(ec) || it->is_symlink(ec)) {
      continue;
    }
    const std::string relative = it->path().lexically_relative(root_).generic_string();
    out.push_back(NoteInfo{relative, static_cast<std::uint64_t>(it->file_size(ec))});
  }
  return ec ? StoreStatus::IoError : StoreStatus::Ok;
}

StoreStatus FolderNoteStore::read(std::string_view path, std::size_t max_bytes, std::string& out) {
  std::ifstream in(root_ / std::string(path), std::ios::binary);
  if (!in) {
    return StoreStatus::NotFound;
  }
  out.assign(max_bytes + 1, '\0');
  in.read(out.data(), static_cast<std::streamsize>(out.size()));
  out.resize(static_cast<std::size_t>(in.gcount()));
  if (out.size() > max_bytes) {
    out.clear();
    return StoreStatus::TooLarge;
  }
  return StoreStatus::Ok;
}

StoreStatus FolderNoteStore::create(std::string_view path, std::string_view content) {
  const fs::path target = root_ / std::string(path);
  std::error_code ec;
  fs::create_directories(target.parent_path(), ec);
  const int fd = ::open(target.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
  if (fd < 0) {
    return errno == EEXIST ? StoreStatus::Exists : StoreStatus::IoError;
  }
  const ssize_t written = ::write(fd, content.data(), content.size());
  ::close(fd);
  return written == static_cast<ssize_t>(content.size()) ? StoreStatus::Ok : StoreStatus::IoError;
}

StoreStatus FolderNoteStore::replace(std::string_view path, std::string_view content) {
  const fs::path target = root_ / std::string(path);
  const fs::path tmp = target.string() + ".tmp";
  std::error_code ec;
  fs::create_directories(target.parent_path(), ec);
  const int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (fd < 0) {
    return StoreStatus::IoError;
  }
  const ssize_t written = ::write(fd, content.data(), content.size());
  ::close(fd);
  if (written != static_cast<ssize_t>(content.size())) {
    fs::remove(tmp, ec);
    return StoreStatus::IoError;
  }
  fs::rename(tmp, target, ec);  // replaces the earlier note in one step
  return ec ? StoreStatus::IoError : StoreStatus::Ok;
}

}  // namespace pb::memory
