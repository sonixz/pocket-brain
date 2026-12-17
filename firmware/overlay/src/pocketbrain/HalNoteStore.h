// Pocket Brain: NoteStore over CrossPoint's HalStorage (the microSD card).
// SPDX-License-Identifier: GPL-3.0-or-later
// Part of the combined firmware (GPLv3); the MIT libraries never include it.
#pragma once

#include <pb/memory/note_store.hpp>

namespace pocketbrain {

// Notes live at the card root in the PARA folders (Inbox, Projects, ...).
// Every path it receives has already passed pb::validate_note_path.
class HalNoteStore final : public pb::memory::NoteStore {
 public:
  pb::memory::StoreStatus list(std::string_view folder, std::size_t max_depth, std::size_t max_entries,
                               std::vector<pb::memory::NoteInfo>& out) override;
  pb::memory::StoreStatus read(std::string_view path, std::size_t max_bytes, std::string& out) override;
  pb::memory::StoreStatus create(std::string_view path, std::string_view content) override;
};

// The one way to rewrite a note: Pocket Habit's own page for the day (D-032). The MCP
// server is never given one, so an agent can still only add notes.
class HalNoteReplacer final : public pb::memory::NoteReplacer {
 public:
  pb::memory::StoreStatus replace(std::string_view path, std::string_view content) override;
  // After a power cut in the middle of replace(): puts the new note in place if only its
  // temporary copy is left.
  void recover(std::string_view path);
};

}  // namespace pocketbrain
