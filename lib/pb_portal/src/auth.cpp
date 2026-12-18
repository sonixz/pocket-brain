// SPDX-License-Identifier: MIT
#include "pb/portal/auth.hpp"

#include <array>
#include <utility>

namespace pb::portal {

using pb::mcp::base32_encode;
using pb::mcp::base64url_encode;
using pb::mcp::constant_time_equal;
using pb::mcp::Sha256;
using pb::mcp::to_hex;

std::string normalize_login_code(std::string_view typed) {
  std::string out;
  for (char c : typed) {
    if (c == ' ' || c == '-' || c == '\t') {
      continue;
    }
    out.push_back(c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c);
  }
  return out;
}

LoginWindow PortalAuth::open_login() {
  std::array<std::uint8_t, 5> bytes{};
  random_.fill(bytes.data(), bytes.size());
  code_ = base32_encode(bytes.data(), bytes.size());
  code_deadline_ms_ = clock_.now_ms() + kLoginWindowMs;
  attempts_ = 0;
  return LoginWindow{code_, code_deadline_ms_};
}

void PortalAuth::close_login() {
  code_.clear();
  code_deadline_ms_ = 0;
  attempts_ = 0;
}

bool PortalAuth::login_open() const {
  return !code_.empty() && clock_.now_ms() < code_deadline_ms_;
}

void PortalAuth::end_session() {
  session_hash_.clear();
  csrf_.clear();
  session_started_ms_ = 0;
  session_seen_ms_ = 0;
}

LoginResult PortalAuth::login(std::string_view code) {
  LoginResult result;
  if (code_.empty()) {
    result.error = LoginError::Closed;
    return result;
  }
  if (clock_.now_ms() >= code_deadline_ms_) {
    close_login();
    result.error = LoginError::Expired;
    return result;
  }
  if (!constant_time_equal(normalize_login_code(code), code_)) {
    ++attempts_;
    result.error = LoginError::WrongCode;
    result.attempts_left = kMaxLoginAttempts - attempts_;
    if (attempts_ >= kMaxLoginAttempts) {
      close_login();  // the owner opens a new window on the device
    }
    return result;
  }
  close_login();  // a code works once

  std::array<std::uint8_t, 32> secret{};
  random_.fill(secret.data(), secret.size());
  std::array<std::uint8_t, 18> csrf_bytes{};
  random_.fill(csrf_bytes.data(), csrf_bytes.size());

  SessionGrant grant;
  grant.token = std::string(kSessionPrefix) + base64url_encode(secret.data(), secret.size());
  grant.csrf = base64url_encode(csrf_bytes.data(), csrf_bytes.size());
  secret.fill(0);

  // One session at a time: this replaces an earlier one.
  session_hash_ = to_hex(Sha256::hash(grant.token));
  csrf_ = grant.csrf;
  session_started_ms_ = clock_.now_ms();
  session_seen_ms_ = session_started_ms_;
  result.grant = std::move(grant);
  return result;
}

bool PortalAuth::session_live(std::uint64_t now) const {
  return !session_hash_.empty() && now - session_seen_ms_ < kSessionIdleMs &&
         now - session_started_ms_ < kSessionMaxMs;
}

SessionCheck PortalAuth::check(std::string_view token, bool via_cookie, std::string_view csrf,
                               bool touch) {
  if (session_hash_.empty() || token.size() <= kSessionPrefix.size() ||
      token.substr(0, kSessionPrefix.size()) != kSessionPrefix) {
    return SessionCheck::NoSession;
  }
  if (!constant_time_equal(to_hex(Sha256::hash(token)), session_hash_)) {
    return SessionCheck::NoSession;
  }
  const std::uint64_t now = clock_.now_ms();
  if (!session_live(now)) {
    end_session();
    return SessionCheck::Expired;
  }
  if (via_cookie && (csrf.empty() || !constant_time_equal(csrf, csrf_))) {
    return SessionCheck::BadCsrf;
  }
  if (touch) {
    session_seen_ms_ = now;
  }
  return SessionCheck::Ok;
}

bool PortalAuth::logout(std::string_view token) {
  if (session_hash_.empty() || !constant_time_equal(to_hex(Sha256::hash(token)), session_hash_)) {
    return false;
  }
  end_session();
  return true;
}

SessionStatus PortalAuth::status() const {
  SessionStatus status;
  const std::uint64_t now = clock_.now_ms();
  if (!session_live(now)) {
    return status;
  }
  status.active = true;
  status.idle_left_ms = kSessionIdleMs - (now - session_seen_ms_);
  status.max_left_ms = kSessionMaxMs - (now - session_started_ms_);
  return status;
}

std::string_view PortalAuth::csrf() const {
  return session_live(clock_.now_ms()) ? std::string_view(csrf_) : std::string_view();
}

std::uint64_t IdleStop::remaining_ms() const {
  const std::uint64_t elapsed = clock_.now_ms() - last_ms_;
  return elapsed >= timeout_ms_ ? 0 : timeout_ms_ - elapsed;
}

std::uint16_t idle_stop_minutes_or_default(std::uint32_t stored) {
  for (const std::uint16_t choice : kIdleStopChoices) {
    if (stored == choice) {
      return choice;
    }
  }
  return kIdleStopDefaultMinutes;
}

std::string idle_stop_label(std::uint16_t minutes) {
  if (minutes == kIdleStopNever) {
    return {};
  }
  if (minutes % 60 == 0) {
    return std::to_string(minutes / 60) + " h";
  }
  return std::to_string(minutes) + " min";
}

std::string idle_stop_instructions(std::uint16_t minutes) {
  // Either way an agent learns what a silent server means and what to do about it.
  static constexpr const char* kThen =
      " When it no longer answers, ask the owner to open Pocket Brain on the reader again; your"
      " token still works then, unless the owner revoked it.";
  if (minutes == kIdleStopNever) {
    return std::string(
               "This server runs until the owner leaves the Pocket Brain screen on the reader.") +
           kThen;
  }
  return "This server stops by itself after " + std::to_string(minutes) +
         (minutes == 1 ? " minute" : " minutes") +
         " without an authenticated request; the owner sets that time on the reader." + kThen;
}

}  // namespace pb::portal
