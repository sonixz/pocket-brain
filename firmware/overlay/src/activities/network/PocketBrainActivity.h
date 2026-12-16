// Pocket Brain screen inside CrossPoint's File Transfer menu.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>

#include "activities/Activity.h"

namespace pb::memory {
class MemoryEngine;
struct RebuildReport;
}  // namespace pb::memory

enum class PocketBrainState { INDEXING, READY };

/**
 * Shows the state of the on-device notebook memory: how many notes the
 * lexical index holds, what was skipped, and memory use. Confirm re-indexes
 * the card; Back returns to the network menu.
 *
 * The agent server (MCP over HTTPS, pairing, tokens) is not compiled in yet:
 * it ships with TLS so that no token ever crosses the network in clear.
 */
class PocketBrainActivity final : public Activity {
 public:
  explicit PocketBrainActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  ~PocketBrainActivity() override;
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void rebuild();

  PocketBrainState state = PocketBrainState::INDEXING;
  std::unique_ptr<pb::memory::MemoryEngine> engine;
  std::size_t indexed = 0;
  std::size_t skipped = 0;
  std::size_t terms = 0;
  bool truncated = false;
  unsigned long indexMs = 0;
};
