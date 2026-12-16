// Pocket Brain memory: MCP tools over the memory engine.
// SPDX-License-Identifier: MIT
//
//   pb_memory_search (read)  ranked notes with excerpts for a free-text query
//   pb_read_note     (read)  one note's Markdown, by path
//   pb_list_notes    (read)  note paths, optionally in one PARA folder
// pb_list_places and pb_capture_note come from pb_mcp's notebook tools, with
// the engine as their NoteSink so captures are searchable at once.
#pragma once

#include "pb/mcp/server.hpp"
#include "pb/memory/engine.hpp"

namespace pb::memory {

void register_memory_tools(pb::mcp::McpServer& server, MemoryEngine& engine);

}  // namespace pb::memory
