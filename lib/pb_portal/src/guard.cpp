// SPDX-License-Identifier: MIT
#include "pb/portal/guard.hpp"

#include <algorithm>
#include <cstdint>

#include "pb/mcp/crypto.hpp"

namespace pb::portal {
namespace {

char lower_char(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

bool equal_no_case(std::string_view a, std::string_view b) {
  return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
           return lower_char(x) == lower_char(y);
         });
}

}  // namespace

GuardVerdict check_request_origin(const pb::mcp::HttpRequest& request, const GuardConfig& config) {
  const std::string_view host = request.header("host");
  const bool known_host =
      !host.empty() && std::any_of(config.hosts.begin(), config.hosts.end(),
                                   [&](const std::string& h) { return equal_no_case(h, host); });
  if (!known_host) {
    return GuardVerdict::BadHost;
  }
  const std::string_view origin = request.header("origin");
  if (!origin.empty()) {
    constexpr std::string_view kScheme = "https://";
    if (origin.size() != kScheme.size() + host.size() ||
        !equal_no_case(origin.substr(0, kScheme.size()), kScheme) ||
        !equal_no_case(origin.substr(kScheme.size()), host)) {
      return GuardVerdict::BadOrigin;  // includes "null"
    }
  }
  const std::string_view site = request.header("sec-fetch-site");
  if (!site.empty() && site != "same-origin" && site != "none") {
    return GuardVerdict::CrossSite;
  }
  return GuardVerdict::Ok;
}

std::string_view describe(GuardVerdict verdict) noexcept {
  switch (verdict) {
    case GuardVerdict::Ok:
      return "ok";
    case GuardVerdict::BadHost:
      return "this address is not one of the device's own names";
    case GuardVerdict::BadOrigin:
      return "requests from another origin are refused";
    case GuardVerdict::CrossSite:
      return "requests started by another site are refused";
  }
  return "refused";
}

std::string page_csp(std::string_view script_sha256_b64, std::string_view style_sha256_b64) {
  std::string csp = "default-src 'none'; script-src ";
  csp += script_sha256_b64.empty() ? "'none'" : "'sha256-" + std::string(script_sha256_b64) + "'";
  csp += "; style-src ";
  csp += style_sha256_b64.empty() ? "'none'" : "'sha256-" + std::string(style_sha256_b64) + "'";
  csp +=
      "; img-src data:; connect-src 'self'; base-uri 'none'; form-action 'none'; "
      "frame-ancestors 'none'";
  return csp;
}

std::string csp_hash(std::string_view inline_text) {
  static constexpr std::string_view kAlphabet =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  const auto digest = pb::mcp::Sha256::hash(inline_text);
  std::string out;
  for (std::size_t i = 0; i < digest.size(); i += 3) {
    const std::size_t left = digest.size() - i;
    const std::uint32_t chunk = (static_cast<std::uint32_t>(digest[i]) << 16) |
                                (left > 1 ? static_cast<std::uint32_t>(digest[i + 1]) << 8 : 0U) |
                                (left > 2 ? static_cast<std::uint32_t>(digest[i + 2]) : 0U);
    out.push_back(kAlphabet[(chunk >> 18) & 63U]);
    out.push_back(kAlphabet[(chunk >> 12) & 63U]);
    out.push_back(left > 1 ? kAlphabet[(chunk >> 6) & 63U] : '=');
    out.push_back(left > 2 ? kAlphabet[chunk & 63U] : '=');
  }
  return out;
}

void add_security_headers(pb::mcp::HttpResponse& response, std::string_view csp) {
  response.headers.emplace_back("Cache-Control", "no-store");
  response.headers.emplace_back("X-Content-Type-Options", "nosniff");
  response.headers.emplace_back("Referrer-Policy", "no-referrer");
  response.headers.emplace_back("Content-Security-Policy", std::string(csp));
}

std::string_view cookie_value(std::string_view cookie_header, std::string_view name) {
  std::size_t at = 0;
  while (at < cookie_header.size()) {
    std::size_t end = cookie_header.find(';', at);
    if (end == std::string_view::npos) {
      end = cookie_header.size();
    }
    std::string_view pair = cookie_header.substr(at, end - at);
    while (!pair.empty() && pair.front() == ' ') {
      pair.remove_prefix(1);
    }
    const std::size_t equals = pair.find('=');
    if (equals != std::string_view::npos && pair.substr(0, equals) == name) {
      return pair.substr(equals + 1);
    }
    at = end + 1;
  }
  return {};
}

}  // namespace pb::portal
