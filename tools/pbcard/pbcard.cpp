// pbcard: checks a Pocket Brain card folder (a microSD card or a copy of it)
// before it goes into the device. Read-only: it never writes to the folder.
// SPDX-License-Identifier: MIT
//
// Usage: pbcard check <card-folder>
//        pbcard init-help
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

#include "pb/front_matter.hpp"
#include "pb/note_path.hpp"
#include "pb/para.hpp"

namespace fs = std::filesystem;

namespace {

constexpr std::uintmax_t kMaxNoteBytes = 256 * 1024;

std::string_view describe_front_matter(pb::FrontMatterError error) {
  switch (error) {
    case pb::FrontMatterError::None:
      return "ok";
    case pb::FrontMatterError::Unterminated:
      return "front matter is not closed with '---'";
    case pb::FrontMatterError::TooLarge:
      return "front matter is larger than 4 KB";
    case pb::FrontMatterError::TooManyKeys:
      return "front matter has more than 32 keys";
    case pb::FrontMatterError::BadLine:
      return "front matter line is not 'key: value'";
    case pb::FrontMatterError::BadKey:
      return "front matter key has unsupported characters";
    case pb::FrontMatterError::BadList:
      return "front matter list is not closed or too long";
  }
  return "unknown front matter error";
}

bool read_file(const fs::path& path, std::string& out) {
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  if (!in) {
    return false;
  }
  const std::streamoff size = in.tellg();
  if (size < 0 || static_cast<std::uintmax_t>(size) > kMaxNoteBytes) {
    return false;
  }
  out.resize(static_cast<std::size_t>(size));
  in.seekg(0);
  return static_cast<bool>(in.read(out.data(), size));
}

int print_usage() {
  std::puts(
      "pbcard - check a Pocket Brain card folder (read-only)\n"
      "\n"
      "Usage:\n"
      "  pbcard check <card-folder>   report notes the device would refuse\n"
      "  pbcard init-help             show the expected folder layout\n");
  return 2;
}

int init_help() {
  std::puts("A Pocket Brain card has these folders at its root:");
  for (pb::Place place : pb::kAllPlaces) {
    const std::string_view name = pb::folder_name(place);
    std::printf("  %.*s/\n", static_cast<int>(name.size()), name.data());
  }
  std::puts(
      "\nNotes are .md (Markdown, optional front matter) or .json files inside them.\n"
      "Other files and folders (books, system files) are ignored by the note index.");
  return 0;
}

int check_card(const fs::path& root) {
  std::error_code ec;
  if (!fs::is_directory(root, ec)) {
    std::fprintf(stderr, "error: not a folder: %s\n", root.string().c_str());
    return 2;
  }

  int notes = 0;
  int problems = 0;
  for (pb::Place place : pb::kAllPlaces) {
    const fs::path place_dir = root / std::string(pb::folder_name(place));
    if (!fs::is_directory(place_dir, ec)) {
      std::printf("missing  %s/\n", std::string(pb::folder_name(place)).c_str());
      ++problems;
      continue;
    }
    fs::recursive_directory_iterator it(place_dir, fs::directory_options::none, ec);
    for (; !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
      if (!it->is_regular_file(ec)) {
        continue;
      }
      const std::string relative = fs::relative(it->path(), root, ec).generic_string();
      const std::string ext = it->path().extension().string();
      if (ext != ".md" && ext != ".json") {
        continue;  // not a note: ignored by the index
      }
      ++notes;
      const pb::PathCheck path_check = pb::validate_note_path(relative);
      if (!path_check.ok()) {
        std::printf("path     %s: %s\n", relative.c_str(),
                    std::string(pb::describe(path_check.error)).c_str());
        ++problems;
        continue;
      }
      if (it->file_size(ec) > kMaxNoteBytes) {
        std::printf("size     %s: larger than 256 KB\n", relative.c_str());
        ++problems;
        continue;
      }
      if (ext == ".md") {
        std::string text;
        if (!read_file(it->path(), text)) {
          std::printf("read     %s: cannot read file\n", relative.c_str());
          ++problems;
          continue;
        }
        const pb::FrontMatter fm = pb::parse_front_matter(text);
        if (!fm.ok()) {
          std::printf("header   %s: %s\n", relative.c_str(),
                      std::string(describe_front_matter(fm.error)).c_str());
          ++problems;
        }
      }
    }
    if (ec) {
      std::fprintf(stderr, "error: cannot read %s: %s\n", place_dir.string().c_str(),
                   ec.message().c_str());
      return 2;
    }
  }
  std::printf("%d note(s) checked, %d problem(s)\n", notes, problems);
  return problems == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc == 2 && std::string_view(argv[1]) == "init-help") {
    return init_help();
  }
  if (argc == 3 && std::string_view(argv[1]) == "check") {
    return check_card(fs::path(argv[2]));
  }
  return print_usage();
}
