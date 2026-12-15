// Host unit tests for the Pocket Brain core. No framework: one file, one binary.
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <string>
#include <string_view>

#include "pb/front_matter.hpp"
#include "pb/note_path.hpp"
#include "pb/para.hpp"

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool condition, const char* expression, const char* file, int line) {
  ++g_checks;
  if (!condition) {
    ++g_failures;
    std::fprintf(stderr, "FAIL %s:%d: %s\n", file, line, expression);
  }
}

#define CHECK(expr) check((expr), #expr, __FILE__, __LINE__)

void test_para_round_trip() {
  for (pb::Place place : pb::kAllPlaces) {
    const auto back = pb::place_from_folder(pb::folder_name(place));
    CHECK(back.has_value() && *back == place);
  }
  CHECK(!pb::place_from_folder("projects").has_value());  // case-sensitive
  CHECK(!pb::place_from_folder("").has_value());
  CHECK(!pb::place_from_folder("Books").has_value());
}

void test_valid_paths() {
  const auto check_path = pb::validate_note_path("Projects/pocket-brain/plan.md");
  CHECK(check_path.ok());
  CHECK(check_path.place == pb::Place::Projects);
  CHECK(pb::validate_note_path("Inbox/2026-12-15 idea.md").ok());
  CHECK(pb::validate_note_path("Areas/health/log.json").ok());
  CHECK(pb::validate_note_path("Resources/Café notes/été.md").ok());  // UTF-8 allowed
}

void test_rejected_paths() {
  using pb::PathError;
  CHECK(pb::validate_note_path("").error == PathError::Empty);
  CHECK(pb::validate_note_path("/Projects/a.md").error == PathError::Absolute);
  CHECK(pb::validate_note_path("Projects\\a.md").error == PathError::Backslash);
  CHECK(pb::validate_note_path("Projects//a.md").error == PathError::EmptySegment);
  CHECK(pb::validate_note_path("Projects/").error == PathError::EmptySegment);
  CHECK(pb::validate_note_path("Projects/../secrets.md").error == PathError::DotSegment);
  CHECK(pb::validate_note_path("../Projects/a.md").error == PathError::DotSegment);
  CHECK(pb::validate_note_path("Projects/./a.md").error == PathError::DotSegment);
  CHECK(pb::validate_note_path("Projects/.git/config.md").error == PathError::HiddenSegment);
  CHECK(pb::validate_note_path("Projects/a:b.md").error == PathError::ForbiddenChar);
  CHECK(pb::validate_note_path("Projects/a\nb.md").error == PathError::ForbiddenChar);
  CHECK(pb::validate_note_path("Projects/name./a.md").error == PathError::TrailingDotOrSpace);
  CHECK(pb::validate_note_path("Projects/name /a.md").error == PathError::TrailingDotOrSpace);
  CHECK(pb::validate_note_path("Books/a.md").error == PathError::NotInPlace);
  CHECK(pb::validate_note_path("Projects.md").error == PathError::NotInPlace);
  CHECK(pb::validate_note_path("Projects/a.epub").error == PathError::BadExtension);
  CHECK(pb::validate_note_path("Projects/a/b/c/d/e/f.md").error == PathError::TooDeep);
  CHECK(pb::validate_note_path("Projects/" + std::string(65, 'x') + ".md").error ==
        PathError::SegmentTooLong);
  CHECK(pb::validate_note_path("Projects/" + std::string(250, 'x')).error == PathError::TooLong);
  CHECK(std::string(pb::describe(PathError::DotSegment)).find("..") != std::string::npos);
}

void test_front_matter_absent() {
  const auto fm = pb::parse_front_matter("# Title\nBody");
  CHECK(fm.ok());
  CHECK(!fm.present);
  CHECK(fm.body == "# Title\nBody");
}

void test_front_matter_fields() {
  const std::string note =
      "---\r\n"
      "title: \"Pocket Brain plan\"\r\n"
      "# a comment\r\n"
      "\r\n"
      "tags: [mcp, 'e-ink', , local-first]\r\n"
      "status: draft\r\n"
      "---\r\n"
      "Body line\n";
  const auto fm = pb::parse_front_matter(note);
  CHECK(fm.ok());
  CHECK(fm.present);
  CHECK(fm.fields.size() == 3);
  const auto* title = fm.find("title");
  CHECK(title != nullptr && title->value == "Pocket Brain plan");
  const auto* tags = fm.find("tags");
  CHECK(tags != nullptr && tags->is_list && tags->list.size() == 3);
  CHECK(tags != nullptr && tags->list.size() == 3 && tags->list[1] == "e-ink");
  CHECK(fm.find("missing") == nullptr);
  CHECK(fm.body == "Body line\n");
}

void test_front_matter_bom_and_empty() {
  const auto fm = pb::parse_front_matter("\xEF\xBB\xBF---\n---\n");
  CHECK(fm.ok());
  CHECK(fm.present);
  CHECK(fm.fields.empty());
  CHECK(fm.body.empty());
}

void test_front_matter_errors() {
  using pb::FrontMatterError;
  CHECK(pb::parse_front_matter("---\ntitle: x\n").error == FrontMatterError::Unterminated);
  CHECK(pb::parse_front_matter("---\njust text\n---\n").error == FrontMatterError::BadLine);
  CHECK(pb::parse_front_matter("---\nbad key: x\n---\n").error == FrontMatterError::BadKey);
  CHECK(pb::parse_front_matter("---\ntags: [a, b\n---\n").error == FrontMatterError::BadList);

  std::string many = "---\n";
  for (int i = 0; i < 40; ++i) {
    many += "k" + std::to_string(i) + ": v\n";
  }
  many += "---\n";
  CHECK(pb::parse_front_matter(many).error == FrontMatterError::TooManyKeys);

  std::string large = "---\nk: " + std::string(5000, 'x') + "\n---\n";
  CHECK(pb::parse_front_matter(large).error == FrontMatterError::TooLarge);

  // On error, no partial fields leak to the caller.
  CHECK(pb::parse_front_matter("---\na: 1\nbroken\n---\n").fields.empty());
}

}  // namespace

int main() {
  test_para_round_trip();
  test_valid_paths();
  test_rejected_paths();
  test_front_matter_absent();
  test_front_matter_fields();
  test_front_matter_bom_and_empty();
  test_front_matter_errors();
  std::printf("%d checks, %d failures\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
