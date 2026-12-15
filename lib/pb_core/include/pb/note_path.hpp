// Pocket Brain core: validation of note paths received from the UI or from MCP.
// SPDX-License-Identifier: MIT
//
// Every path that reaches the storage layer passes through validate_note_path().
// It is the single guard against path traversal from an MCP client, and it keeps
// names portable on the FAT32/exFAT file systems of microSD cards.
#pragma once

#include <cstddef>
#include <optional>
#include <string_view>

#include "pb/para.hpp"

namespace pb {

inline constexpr std::size_t kMaxPathBytes = 240;
inline constexpr std::size_t kMaxSegmentBytes = 64;
inline constexpr std::size_t kMaxDepth = 6;

enum class PathError {
  None,
  Empty,
  TooLong,
  Absolute,
  Backslash,
  EmptySegment,
  DotSegment,     // "." or ".." anywhere
  HiddenSegment,  // segment starting with '.'
  SegmentTooLong,
  TooDeep,
  ForbiddenChar,  // control characters or FAT-reserved characters
  TrailingDotOrSpace,
  NotInPlace,    // first segment is not a PARA folder
  BadExtension,  // last segment is not *.md or *.json
};

struct PathCheck {
  PathError error = PathError::None;
  std::optional<Place> place;  // set when the path is valid

  [[nodiscard]] bool ok() const noexcept { return error == PathError::None; }
};

// Checks a card-relative note path such as "Projects/pocket-brain/plan.md".
// Paths use '/' only, start with a PARA folder and end with .md or .json.
PathCheck validate_note_path(std::string_view path) noexcept;

// Human-readable reason, stable enough for MCP error messages.
std::string_view describe(PathError error) noexcept;

}  // namespace pb
