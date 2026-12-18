// Pocket Brain portal: the search index follows what the portal writes.
// SPDX-License-Identifier: MIT
//
// The portal writes and removes notes through its own replacer and remover,
// which the memory engine never holds (D-032, D-043). This adapter tells the
// engine afterwards, one note at a time, so that an agent's search sees the
// card as it is without reading every note again. The reader and the simulator
// use the same class.
#pragma once

#include <string_view>

#include "pb/memory/engine.hpp"
#include "pb/portal/service.hpp"

namespace pb::portal {

class EngineIndexer final : public NoteIndexer {
 public:
  explicit EngineIndexer(pb::memory::MemoryEngine& memory) : memory_(memory) {}
  void note_written(std::string_view path, std::string_view text) override {
    memory_.note_written(path, text);
  }
  void note_removed(std::string_view path) override { memory_.note_removed(path); }

 private:
  pb::memory::MemoryEngine& memory_;
};

}  // namespace pb::portal
