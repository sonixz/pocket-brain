// Pocket Brain portal: the page as the firmware carries it.
// SPDX-License-Identifier: MIT
//
// The reader serves the page from its flash: the gzip bytes of
// lib/pb_portal/web/portal.html and the two hashes its policy names. They are
// written into a source file by tools/pbportal/embed_page.py, which first checks
// that the gzip file unpacks to the page byte for byte. The firmware build and
// the host build both compile that file, so the simulator can serve the very
// bytes the reader will.
#pragma once

#include <cstddef>

#include "pb/portal/service.hpp"

namespace pb::portal {

struct EmbeddedPage {
  const unsigned char* gzip;  // the page, one gzip member
  std::size_t gzip_size;
  std::size_t page_size;    // unpacked
  const char* page_sha256;  // of the unpacked page, lowercase hex
  const char* script_hash;  // SHA-256 of the inline script, as the policy names it
  const char* style_hash;   // the same for the inline style
};

// Defined by the generated source file.
extern const EmbeddedPage kEmbeddedPage;

// The page ready to serve: the gzip bytes (copied) and the policy made from the
// two hashes by page_csp(), the function page_from_html() uses for a text page.
PortalPage page_from_embedded(const EmbeddedPage& embedded);

}  // namespace pb::portal
