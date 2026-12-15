// Pocket Brain core: a bounded parser for the front matter of Markdown notes.
// SPDX-License-Identifier: MIT
//
// Notes may start with a small YAML-like block:
//
//   ---
//   title: Pocket Brain plan
//   tags: [mcp, e-ink]
//   ---
//   Body text...
//
// Only flat `key: value` pairs and inline lists are understood. Limits keep the
// parser predictable on a microcontroller with about 380 KB of RAM.
#pragma once

#include <cstddef>
#include <string_view>
#include <vector>

namespace pb {

inline constexpr std::size_t kMaxFrontMatterBytes = 4096;
inline constexpr std::size_t kMaxFrontMatterKeys = 32;
inline constexpr std::size_t kMaxListItems = 32;

enum class FrontMatterError {
  None,
  Unterminated,  // opening '---' without a closing '---'
  TooLarge,
  TooManyKeys,
  BadLine,  // a line that is not `key: value`, a comment or blank
  BadKey,
  BadList,  // '[' without ']', or too many items
};

struct FrontMatterField {
  std::string_view key;
  std::string_view value;              // scalar value, quotes removed
  std::vector<std::string_view> list;  // items when the value is [a, b]
  bool is_list = false;
};

struct FrontMatter {
  FrontMatterError error = FrontMatterError::None;
  bool present = false;  // the note starts with a front matter block
  std::vector<FrontMatterField> fields;
  std::string_view body;  // the note text after the block (whole note if absent)

  [[nodiscard]] bool ok() const noexcept { return error == FrontMatterError::None; }
  // First field with this key, or nullptr.
  [[nodiscard]] const FrontMatterField* find(std::string_view key) const noexcept;
};

// Views returned in the result point into `note`, which must outlive them.
FrontMatter parse_front_matter(std::string_view note);

}  // namespace pb
