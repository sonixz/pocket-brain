// Pocket Brain portal: the revision of a note, and the check every note passes
// before the portal writes it (an edit in the browser, or a file being imported).
// SPDX-License-Identifier: MIT
//
// The revision of a note is the SHA-256 of its bytes. A browser sends back the
// revision it read; the portal replaces the note only if it is still the same
// one, so two writers never overwrite each other without knowing.
//
// check_note() is strict on purpose: the card is the owner's memory, and what
// lands under Areas/Habits/ is read back by the trends and by agents.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace pb::portal {

// The largest note the portal writes. Larger notes on the card can still be read.
inline constexpr std::size_t kMaxPortalNoteBytes = 64 * 1024;
// Habit notes are small; the history reader skips anything above this (pb_memory).
inline constexpr std::size_t kMaxPortalHabitNoteBytes = 16 * 1024;

// Lowercase hexadecimal SHA-256 of the note's bytes (64 characters).
std::string note_revision(std::string_view content);
bool is_revision(std::string_view text) noexcept;

// Well-formed UTF-8: no overlong form, no surrogate, nothing above U+10FFFF.
bool valid_utf8(std::string_view text) noexcept;

enum class NoteKind { Markdown, Json, HabitCheckIn, HabitDay, HabitLog, HabitConfig };
std::string_view kind_name(NoteKind kind) noexcept;

struct NoteCheck {
  bool ok = false;
  NoteKind kind = NoteKind::Markdown;
  std::string code;    // stable: bad_path, too_large, bad_utf8, control_character,
                       // bad_front_matter, bad_json, bad_habit_path, bad_habit_note
  std::string detail;  // one sentence for the person
  std::vector<std::string> warnings;
};

// Checks a card-relative path and the content meant for it. Never touches the card.
NoteCheck check_note(std::string_view path, std::string_view content);

}  // namespace pb::portal
