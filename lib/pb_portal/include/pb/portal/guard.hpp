// Pocket Brain portal: which browser requests may reach the portal at all.
// SPDX-License-Identifier: MIT
//
// A browser on the home network also runs pages from the internet. Three checks
// keep such a page away from the portal, before any login or session is looked at:
//   - Host must be one of the device's own names. A name that merely resolves to
//     the device (DNS rebinding) is refused.
//   - Origin, when the browser sends it, must be the device itself.
//   - Sec-Fetch-Site, when the browser sends it, must be same-origin, or none
//     (an address typed, a bookmark, a QR code). PortalService makes one
//     exception: a link on another site may open the page itself.
// A program that is not a browser (curl, the Desktop Hub) sends neither Origin
// nor Sec-Fetch-Site; it still needs the right Host and a session.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "pb/mcp/http.hpp"

namespace pb::portal {

struct GuardConfig {
  // The Host values the device answers to, port included, e.g.
  // "pocketbrain.local:8765" and "192.168.1.20:8765". Compared without case.
  std::vector<std::string> hosts;
};

enum class GuardVerdict { Ok, BadHost, BadOrigin, CrossSite };

GuardVerdict check_request_origin(const pb::mcp::HttpRequest& request, const GuardConfig& config);
std::string_view describe(GuardVerdict verdict) noexcept;

// Policy of every JSON answer: nothing may be loaded or framed.
inline constexpr std::string_view kApiCsp = "default-src 'none'; frame-ancestors 'none'";
// Policy of the page: one inline script and one inline style, each named by the
// SHA-256 of its text (standard base64), and requests to the device only.
std::string page_csp(std::string_view script_sha256_b64, std::string_view style_sha256_b64);
// The SHA-256 of an inline script or style, as a policy names it: standard
// base64 with padding. Give it the exact text between the tags.
std::string csp_hash(std::string_view inline_text);

// Adds the headers every portal answer carries: no caching, no sniffing, no
// referrer, and the given Content-Security-Policy.
void add_security_headers(pb::mcp::HttpResponse& response, std::string_view csp);

// The value of one cookie in a Cookie header ("a=1; b=2"), or "" when absent.
std::string_view cookie_value(std::string_view cookie_header, std::string_view name);

}  // namespace pb::portal
