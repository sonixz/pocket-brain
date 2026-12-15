// SPDX-License-Identifier: MIT
#include "pb/note_path.hpp"

namespace pb {
namespace {

bool is_forbidden_char(unsigned char c) noexcept {
  if (c < 0x20 || c == 0x7F) {
    return true;
  }
  switch (c) {
    case '<':
    case '>':
    case ':':
    case '"':
    case '|':
    case '?':
    case '*':
      return true;
    default:
      return false;
  }
}

bool ends_with(std::string_view text, std::string_view suffix) noexcept {
  return text.size() >= suffix.size() && text.substr(text.size() - suffix.size()) == suffix;
}

PathError check_segment(std::string_view segment) noexcept {
  if (segment.empty()) {
    return PathError::EmptySegment;
  }
  if (segment == "." || segment == "..") {
    return PathError::DotSegment;
  }
  if (segment.front() == '.') {
    return PathError::HiddenSegment;
  }
  if (segment.size() > kMaxSegmentBytes) {
    return PathError::SegmentTooLong;
  }
  for (char ch : segment) {
    if (is_forbidden_char(static_cast<unsigned char>(ch))) {
      return PathError::ForbiddenChar;
    }
  }
  const char last = segment.back();
  if (last == '.' || last == ' ') {
    return PathError::TrailingDotOrSpace;
  }
  return PathError::None;
}

}  // namespace

PathCheck validate_note_path(std::string_view path) noexcept {
  PathCheck result;
  if (path.empty()) {
    result.error = PathError::Empty;
    return result;
  }
  if (path.size() > kMaxPathBytes) {
    result.error = PathError::TooLong;
    return result;
  }
  if (path.front() == '/') {
    result.error = PathError::Absolute;
    return result;
  }
  if (path.find('\\') != std::string_view::npos) {
    result.error = PathError::Backslash;
    return result;
  }

  std::size_t depth = 0;
  std::size_t start = 0;
  std::string_view first;
  std::string_view last;
  while (start <= path.size()) {
    const std::size_t slash = path.find('/', start);
    const std::size_t end = slash == std::string_view::npos ? path.size() : slash;
    const std::string_view segment = path.substr(start, end - start);
    const PathError segment_error = check_segment(segment);
    if (segment_error != PathError::None) {
      result.error = segment_error;
      return result;
    }
    if (++depth > kMaxDepth) {
      result.error = PathError::TooDeep;
      return result;
    }
    if (depth == 1) {
      first = segment;
    }
    last = segment;
    if (slash == std::string_view::npos) {
      break;
    }
    start = slash + 1;
  }

  const std::optional<Place> place = place_from_folder(first);
  if (!place || depth < 2) {
    result.error = PathError::NotInPlace;
    return result;
  }
  if (!ends_with(last, ".md") && !ends_with(last, ".json")) {
    result.error = PathError::BadExtension;
    return result;
  }
  result.place = place;
  return result;
}

std::string_view describe(PathError error) noexcept {
  switch (error) {
    case PathError::None:
      return "ok";
    case PathError::Empty:
      return "path is empty";
    case PathError::TooLong:
      return "path is too long";
    case PathError::Absolute:
      return "path must be relative to the card root";
    case PathError::Backslash:
      return "path must use '/' as separator";
    case PathError::EmptySegment:
      return "path has an empty segment";
    case PathError::DotSegment:
      return "path must not contain '.' or '..'";
    case PathError::HiddenSegment:
      return "hidden files and folders are not notes";
    case PathError::SegmentTooLong:
      return "a file or folder name is too long";
    case PathError::TooDeep:
      return "path is nested too deeply";
    case PathError::ForbiddenChar:
      return "path contains a character not allowed on the card";
    case PathError::TrailingDotOrSpace:
      return "a name ends with a dot or a space";
    case PathError::NotInPlace:
      return "path must start with Inbox, Projects, Areas, Resources or Archives";
    case PathError::BadExtension:
      return "notes end with .md or .json";
  }
  return "unknown error";
}

}  // namespace pb
