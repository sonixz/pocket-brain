// Pocket Brain portal: the login code shown on the device, and the one session it opens.
// SPDX-License-Identifier: MIT
//
// The web portal is the owner's own door, not an agent's (D-040 to D-042).
// Flow:
//   1. The owner starts the portal on the device: open_login() makes a one-time
//      code, valid for kLoginWindowMs, that the screen shows.
//   2. The browser (or the Desktop Hub) sends the code: login() answers with a
//      session token and a CSRF token, once.
//   3. Every later request carries the session token: check() says whether it
//      still holds, and moves the idle deadline.
// One session at a time: a new login replaces the earlier one. Nothing here is
// stored on flash: the session lives in RAM and ends with the server.
// Only the SHA-256 of the session token is kept, as for agent tokens.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "pb/mcp/crypto.hpp"

namespace pb::portal {

inline constexpr std::uint64_t kLoginWindowMs = 120'000;
inline constexpr int kMaxLoginAttempts = 5;
// Without a request for this long the session ends. The owner asked for an
// automatic stop after about 15 minutes; the value waits for his decision.
inline constexpr std::uint64_t kSessionIdleMs = 15ULL * 60 * 1000;
// Whatever the activity, a session ends after this long.
inline constexpr std::uint64_t kSessionMaxMs = 8ULL * 60 * 60 * 1000;
inline constexpr std::string_view kSessionPrefix = "pbs_";
inline constexpr std::size_t kLoginCodeChars = 8;  // base32, 40 bits, as the pairing code

struct LoginWindow {
  std::string code;  // 8 base32 characters, shown on the device
  std::uint64_t expires_at_ms = 0;
};

enum class LoginError {
  None,
  Closed,     // the portal login was not opened on the device, or it closed
  Expired,    // the code is older than kLoginWindowMs
  WrongCode,  // counts as a try; the window closes after kMaxLoginAttempts
};

// What a client gets once, at login.
struct SessionGrant {
  std::string token;  // "pbs_..." plaintext: give it to the client and forget it
  std::string csrf;   // a cookie session must send it back in X-PB-CSRF
};

struct LoginResult {
  LoginError error = LoginError::None;
  std::optional<SessionGrant> grant;  // set when error is None
  int attempts_left = 0;              // after a wrong code
};

enum class SessionCheck {
  Ok,
  NoSession,  // no token given, unknown token, or the session ended
  Expired,    // idle for too long, or older than kSessionMaxMs
  BadCsrf,    // cookie session without the right X-PB-CSRF value
};

struct SessionStatus {
  bool active = false;
  std::uint64_t idle_left_ms = 0;
  std::uint64_t max_left_ms = 0;
};

class PortalAuth {
 public:
  PortalAuth(pb::mcp::RandomSource& random, const pb::mcp::Clock& clock)
      : random_(random), clock_(clock) {}

  // Device side.
  // Opens a login window with a fresh code. An open session is left alone: it
  // ends only when a login succeeds, on logout, on expiry or with end_session().
  LoginWindow open_login();
  void close_login();
  [[nodiscard]] bool login_open() const;
  // "Disconnect" on the device, and the server stopping.
  void end_session();

  // Client side.
  // Spaces and hyphens are ignored and letters are folded to upper case, so
  // "k7qf-2mxa" is the code "K7QF2MXA".
  LoginResult login(std::string_view code);
  // `via_cookie`: the token came in the Cookie header, so `csrf` must match.
  // `touch`: a real request; false for a status peek, which must not keep the
  // session alive on its own.
  SessionCheck check(std::string_view token, bool via_cookie, std::string_view csrf,
                     bool touch = true);
  // Ends the session when `token` is its token.
  bool logout(std::string_view token);

  [[nodiscard]] SessionStatus status() const;
  // The CSRF token of the open session, for a page that was reloaded ("" if none).
  [[nodiscard]] std::string_view csrf() const;

 private:
  [[nodiscard]] bool session_live(std::uint64_t now) const;

  pb::mcp::RandomSource& random_;
  const pb::mcp::Clock& clock_;

  std::string code_;  // "" = no window
  std::uint64_t code_deadline_ms_ = 0;
  int attempts_ = 0;

  std::string session_hash_;  // SHA-256 hex of the token, "" = no session
  std::string csrf_;
  std::uint64_t session_started_ms_ = 0;
  std::uint64_t session_seen_ms_ = 0;
};

// "k7qf-2mxa " -> "K7QF2MXA". Characters outside base32 are kept, so they fail the comparison.
std::string normalize_login_code(std::string_view typed);

// Stops the server after a quiet time, to save the battery. The firmware calls
// activity() for each authenticated request, portal or MCP, and for a key press
// on the portal screen; it stops Wi-Fi and the server when due() is true.
class IdleStop {
 public:
  explicit IdleStop(const pb::mcp::Clock& clock, std::uint64_t timeout_ms = kSessionIdleMs)
      : clock_(clock), timeout_ms_(timeout_ms), last_ms_(clock.now_ms()) {}

  void activity() { last_ms_ = clock_.now_ms(); }
  [[nodiscard]] std::uint64_t remaining_ms() const;
  [[nodiscard]] bool due() const { return remaining_ms() == 0; }

 private:
  const pb::mcp::Clock& clock_;
  std::uint64_t timeout_ms_;
  std::uint64_t last_ms_;
};

}  // namespace pb::portal
