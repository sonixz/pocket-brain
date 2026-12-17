// Pocket Brain memory: MCP tools for habits and the journal (Pocket Habit, D-029).
// SPDX-License-Identifier: MIT
#pragma once

#include <functional>
#include <optional>

#include "pb/mcp/server.hpp"
#include "pb/memory/engine.hpp"
#include "pb/memory/habits.hpp"

namespace pb::memory {

// The device's local time, or nullopt when its clock is not set.
using LocalClock = std::function<std::optional<LocalStamp>()>;

// pb_habit_summary (habits), pb_habit_log and pb_habit_setup (habits + write).
void register_habit_tools(pb::mcp::McpServer& server, MemoryEngine& engine,
                          const LocalClock& clock);

}  // namespace pb::memory
