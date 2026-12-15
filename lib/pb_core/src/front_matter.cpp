// SPDX-License-Identifier: MIT
#include "pb/front_matter.hpp"

#include <utility>

namespace pb {
namespace {

constexpr std::string_view kWhitespace = " \t\r";

std::string_view trim(std::string_view text) noexcept {
  const std::size_t begin = text.find_first_not_of(kWhitespace);
  if (begin == std::string_view::npos) {
    return {};
  }
  const std::size_t end = text.find_last_not_of(kWhitespace);
  return text.substr(begin, end - begin + 1);
}

std::string_view unquote(std::string_view text) noexcept {
  if (text.size() >= 2) {
    const char first = text.front();
    if ((first == '"' || first == '\'') && text.back() == first) {
      return text.substr(1, text.size() - 2);
    }
  }
  return text;
}

bool is_key_char(char c) noexcept {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
         c == '-';
}

bool is_valid_key(std::string_view key) noexcept {
  if (key.empty() || key.size() > 64) {
    return false;
  }
  for (char c : key) {
    if (!is_key_char(c)) {
      return false;
    }
  }
  return true;
}

// Reads the line starting at `pos`; returns it without the newline and moves
// `pos` past it.
std::string_view next_line(std::string_view text, std::size_t& pos) noexcept {
  const std::size_t newline = text.find('\n', pos);
  const std::size_t end = newline == std::string_view::npos ? text.size() : newline;
  std::string_view line = text.substr(pos, end - pos);
  pos = newline == std::string_view::npos ? text.size() : newline + 1;
  if (!line.empty() && line.back() == '\r') {
    line.remove_suffix(1);
  }
  return line;
}

FrontMatterError parse_list(std::string_view value, FrontMatterField& field) {
  if (value.back() != ']') {
    return FrontMatterError::BadList;
  }
  std::string_view inner = trim(value.substr(1, value.size() - 2));
  field.is_list = true;
  while (!inner.empty()) {
    const std::size_t comma = inner.find(',');
    const std::string_view item = unquote(trim(inner.substr(0, comma)));
    if (!item.empty()) {
      if (field.list.size() >= kMaxListItems) {
        return FrontMatterError::BadList;
      }
      field.list.push_back(item);
    }
    if (comma == std::string_view::npos) {
      break;
    }
    inner = inner.substr(comma + 1);
  }
  return FrontMatterError::None;
}

}  // namespace

const FrontMatterField* FrontMatter::find(std::string_view key) const noexcept {
  for (const FrontMatterField& field : fields) {
    if (field.key == key) {
      return &field;
    }
  }
  return nullptr;
}

FrontMatter parse_front_matter(std::string_view note) {
  FrontMatter result;
  result.body = note;

  std::size_t pos = 0;
  // A UTF-8 byte order mark is tolerated before the opening fence.
  if (note.substr(0, 3) == "\xEF\xBB\xBF") {
    pos = 3;
  }
  if (next_line(note, pos) != "---") {
    return result;  // no front matter: the whole note is body
  }
  result.present = true;
  const std::size_t header_start = pos;

  while (true) {
    if (pos >= note.size()) {
      result.error = FrontMatterError::Unterminated;
      result.fields.clear();
      return result;
    }
    if (pos - header_start > kMaxFrontMatterBytes) {
      result.error = FrontMatterError::TooLarge;
      result.fields.clear();
      return result;
    }
    const std::string_view line = next_line(note, pos);
    if (line == "---" || line == "...") {
      break;
    }
    const std::string_view content = trim(line);
    if (content.empty() || content.front() == '#') {
      continue;
    }
    const std::size_t colon = content.find(':');
    if (colon == std::string_view::npos) {
      result.error = FrontMatterError::BadLine;
      result.fields.clear();
      return result;
    }
    FrontMatterField field;
    field.key = trim(content.substr(0, colon));
    if (!is_valid_key(field.key)) {
      result.error = FrontMatterError::BadKey;
      result.fields.clear();
      return result;
    }
    if (result.fields.size() >= kMaxFrontMatterKeys) {
      result.error = FrontMatterError::TooManyKeys;
      result.fields.clear();
      return result;
    }
    const std::string_view value = trim(content.substr(colon + 1));
    if (!value.empty() && value.front() == '[') {
      const FrontMatterError list_error = parse_list(value, field);
      if (list_error != FrontMatterError::None) {
        result.error = list_error;
        result.fields.clear();
        return result;
      }
    } else {
      field.value = unquote(value);
    }
    result.fields.push_back(std::move(field));
  }

  if (pos - header_start > kMaxFrontMatterBytes) {
    result.error = FrontMatterError::TooLarge;
    result.fields.clear();
    return result;
  }
  result.body = note.substr(pos);
  return result;
}

}  // namespace pb
