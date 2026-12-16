// Pocket Brain MCP: the first notebook tools.
// SPDX-License-Identifier: MIT
//
//   pb_list_places  (read)   the PARA places of the card
//   pb_capture_note (write)  appends a new Markdown note to Inbox/
// Storage is behind NoteSink so the same tools run on the host (a folder)
// and on the device (the microSD card).
#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include "pb/mcp/server.hpp"

namespace pb::mcp {

inline constexpr std::size_t kMaxCaptureBytes = 8 * 1024;
inline constexpr std::size_t kMaxTitleBytes = 80;

struct CaptureResult {
  bool ok = false;
  std::string path;   // card-relative path of the new note, e.g. "Inbox/capture-....md"
  std::string error;  // when !ok
};

class NoteSink {
 public:
  virtual ~NoteSink() = default;
  // Writes a new note in Inbox. The sink chooses a unique, safe file name and
  // must check it with pb::validate_note_path before writing.
  virtual CaptureResult capture(std::string_view title, std::string_view markdown_body) = 0;
};

void register_notebook_tools(McpServer& server, NoteSink& sink);

// The Markdown written for a capture: front matter (title, source agent) + body.
std::string capture_markdown(std::string_view title, std::string_view body,
                             std::string_view client_name);

}  // namespace pb::mcp
