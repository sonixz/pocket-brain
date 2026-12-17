// Host unit tests for pb_portal: login code and session, request guard, note
// check, the portal routes, and the contract exchanges of test/fixtures/portal-api.
// SPDX-License-Identifier: MIT
//
// Usage: test_portal [fixture-folder]   (default: test/fixtures/portal-api)
#include <ArduinoJson.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "memory_note_store.hpp"
#include "pb/mcp/crypto.hpp"
#include "pb/mcp/http.hpp"
#include "pb/mcp/notebook_tools.hpp"
#include "pb/mcp/pairing.hpp"
#include "pb/mcp/rate_limit.hpp"
#include "pb/mcp/server.hpp"
#include "pb/mcp/tokens.hpp"
#include "pb/memory/engine.hpp"
#include "pb/portal/auth.hpp"
#include "pb/portal/guard.hpp"
#include "pb/portal/note_check.hpp"
#include "pb/portal/service.hpp"

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool condition, const char* expression, const char* file, int line) {
  ++g_checks;
  if (!condition) {
    ++g_failures;
    std::fprintf(stderr, "FAIL %s:%d: %s\n", file, line, expression);
  }
}

#define CHECK(expr) check((expr), #expr, __FILE__, __LINE__)

using namespace pb::portal;
using pb::mcp::HttpRequest;
using pb::mcp::HttpResponse;
using pb::memory::MemoryNoteStore;

// Deterministic test doubles: never use these outside tests.
class CountingRandom : public pb::mcp::RandomSource {
 public:
  void fill(std::uint8_t* out, std::size_t size) override {
    for (std::size_t i = 0; i < size; ++i) {
      out[i] = static_cast<std::uint8_t>(next_++ * 37U + 11U);
    }
  }

 private:
  unsigned next_ = 1;
};

class FakeClock : public pb::mcp::Clock {
 public:
  [[nodiscard]] std::uint64_t now_ms() const override { return now; }
  std::uint64_t now = 1'000;
};

class RecordingIndexer : public NoteIndexer {
 public:
  void note_written(std::string_view path, std::string_view) override { paths.emplace_back(path); }
  std::vector<std::string> paths;
};

constexpr const char* kHost = "pocketbrain.local:8765";
constexpr const char* kOrigin = "https://pocketbrain.local:8765";

constexpr const char* kCheckIn =
    "---\ntitle: Check-in 2026-12-14 07:42\ntype: checkin\ndate: 2026-12-14\ntime: \"07:42\"\n"
    "energy: 7\nrecovery: 6\nmood: 8\nmotivation: 5\ntags: [checkin, habits]\n---\n"
    "# Check-in 2026-12-14 07:42\n";
constexpr const char* kDayNote =
    "---\ntitle: Day 2026-12-16\ntype: habit-day\ndate: 2026-12-16\ntime: \"09:00\"\n"
    "sleep_hours: 7\nexercise: 30\ntags: [habits]\n---\n# Day 2026-12-16\n";
constexpr const char* kHabitLog =
    "---\ntitle: Habits 2026-12-14 18:30\ntype: habit-log\ndate: 2026-12-14\ntime: \"18:30\"\n"
    "exercise: 30\nalcohol: 1\nsource: Claude\ntags: [habits]\n---\n";
constexpr const char* kHabitConfig =
    "---\ntitle: Habits to track\ntype: habit-config\ndate: 2026-12-10\ntime: \"08:00\"\n"
    "habits: [exercise, alcohol, projects]\nlabels: [Exercise, Alcohol, Personal projects]\n"
    "units: [minutes, count, minutes]\ntags: [habits]\n---\n# Habits to track\n";

JsonDocument parse(const std::string& text) {
  JsonDocument doc;
  deserializeJson(doc, text);
  return doc;
}

std::string str(JsonVariantConst value) {
  return value.is<std::string>() ? value.as<std::string>() : std::string();
}

// One device with the portal on it, as the firmware would wire it.
struct Rig {
  CountingRandom random;
  FakeClock clock;
  MemoryNoteStore card;
  PortalAuth auth{random, clock};
  PortalService portal;
  RecordingIndexer indexer;
  std::string token;  // of the open session
  std::string csrf;

  Rig() : portal(auth, card, card, config()) {
    portal.set_indexer(&indexer);
    portal.set_page(PortalPage{"<!doctype html><title>Pocket Brain</title>", false, {}});
  }

  static PortalConfig config() {
    PortalConfig config;
    config.guard.hosts = {kHost, "192.168.1.20:8765"};
    config.firmware = "0.0.0-test";
    return config;
  }

  static HttpRequest request(std::string_view method, std::string_view route,
                             std::string_view body = {}) {
    HttpRequest r;
    r.method = std::string(method);
    r.path = std::string(route);
    r.headers.emplace_back("host", kHost);
    if (method == "POST") {
      r.headers.emplace_back("content-type", "application/json");
    }
    r.body = std::string(body);
    r.client = "192.168.1.50";
    return r;
  }

  // A browser: the cookie, the CSRF header, and the Origin a browser adds to a POST.
  HttpRequest browser(std::string_view route, std::string_view body) const {
    HttpRequest r = request("POST", route, body);
    r.headers.emplace_back("origin", kOrigin);
    r.headers.emplace_back("sec-fetch-site", "same-origin");
    r.headers.emplace_back("cookie", std::string(kSessionCookie) + "=" + token);
    r.headers.emplace_back("x-pb-csrf", csrf);
    return r;
  }

  // The Desktop Hub: a bearer token and nothing a browser adds.
  HttpRequest hub(std::string_view route, std::string_view body) const {
    HttpRequest r = request("POST", route, body);
    r.headers.emplace_back("authorization", "Bearer " + token);
    return r;
  }

  bool sign_in(std::string_view transport = "cookie") {
    const LoginWindow window = auth.open_login();
    const HttpResponse response = portal.handle(request(
        "POST", "/portal/api/v1/session/login",
        R"({"code":")" + window.code + R"(","transport":")" + std::string(transport) + R"("})"));
    if (response.status != 200) {
      return false;
    }
    const JsonDocument doc = parse(response.body);
    csrf = str(doc["csrf"]);
    if (transport == "bearer") {
      token = str(doc["token"]);
    } else {
      const std::string_view cookie = response.header("Set-Cookie");
      token = std::string(cookie_value(cookie.substr(0, cookie.find(';')), kSessionCookie));
    }
    return !token.empty() && !csrf.empty();
  }
};

void test_auth() {
  CountingRandom random;
  FakeClock clock;
  PortalAuth auth(random, clock);

  // Nothing opens without the device.
  CHECK(!auth.login_open());
  CHECK(auth.login("AAAAAAAA").error == LoginError::Closed);
  CHECK(!auth.status().active);

  // The code: 8 base32 characters, good for two minutes.
  const LoginWindow window = auth.open_login();
  CHECK(window.code.size() == kLoginCodeChars);
  CHECK(std::all_of(window.code.begin(), window.code.end(),
                    [](char c) { return (c >= 'A' && c <= 'Z') || (c >= '2' && c <= '7'); }));
  CHECK(window.expires_at_ms == clock.now + kLoginWindowMs);
  CHECK(auth.login_open());

  // A wrong code is counted; the right one still works afterwards.
  const LoginResult wrong = auth.login("ZZZZZZZZ");
  CHECK(wrong.error == LoginError::WrongCode && wrong.attempts_left == kMaxLoginAttempts - 1);
  CHECK(!wrong.grant);

  // Typed the way a person types it: lower case, a hyphen in the middle.
  std::string typed;
  for (char c : window.code) {
    typed.push_back(c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c);
  }
  typed.insert(4, "-");
  CHECK(normalize_login_code(typed) == window.code);
  LoginResult ok = auth.login(typed);
  CHECK(ok.error == LoginError::None && ok.grant);
  const std::string token = ok.grant->token;
  const std::string csrf = ok.grant->csrf;
  CHECK(token.rfind("pbs_", 0) == 0 && token.size() == 4 + 43);
  CHECK(csrf.size() == 24 && csrf != token.substr(4, 24));

  // The code worked once.
  CHECK(!auth.login_open());
  CHECK(auth.login(window.code).error == LoginError::Closed);

  // The session: a bearer needs no CSRF token, a cookie does.
  CHECK(auth.check(token, false, {}) == SessionCheck::Ok);
  CHECK(auth.check(token, true, csrf) == SessionCheck::Ok);
  CHECK(auth.check(token, true, {}) == SessionCheck::BadCsrf);
  CHECK(auth.check(token, true, "not-the-token") == SessionCheck::BadCsrf);
  CHECK(auth.check({}, false, {}) == SessionCheck::NoSession);
  CHECK(auth.check("pbs_", false, {}) == SessionCheck::NoSession);
  CHECK(auth.check("pbs_AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA", false, {}) ==
        SessionCheck::NoSession);
  CHECK(auth.check("pbt_" + token.substr(4), false, {}) == SessionCheck::NoSession);
  CHECK(auth.csrf() == csrf);

  // Idle: a request moves the deadline, a status peek does not.
  clock.now += kSessionIdleMs - 1'000;
  CHECK(auth.status().active && auth.status().idle_left_ms == 1'000);
  CHECK(auth.check(token, false, {}, false) == SessionCheck::Ok);  // a peek
  CHECK(auth.status().idle_left_ms == 1'000);
  CHECK(auth.check(token, false, {}) == SessionCheck::Ok);  // a request
  CHECK(auth.status().idle_left_ms == kSessionIdleMs);
  clock.now += kSessionIdleMs;
  CHECK(!auth.status().active);
  CHECK(auth.check(token, false, {}) == SessionCheck::Expired);
  CHECK(auth.check(token, false, {}) == SessionCheck::NoSession);  // and it is gone
  CHECK(auth.csrf().empty());

  // Absolute limit: an active session still ends after kSessionMaxMs.
  auth.open_login();
  const std::string long_token = auth.login(auth.open_login().code).grant->token;
  for (std::uint64_t t = 0; t + 60'000 < kSessionMaxMs; t += 60'000) {
    clock.now += 60'000;
    if (auth.check(long_token, false, {}) != SessionCheck::Ok) {
      CHECK(false);
      break;
    }
  }
  clock.now += 60'000;
  CHECK(auth.check(long_token, false, {}) == SessionCheck::Expired);

  // One session at a time: a new login ends the earlier one.
  const std::string first = auth.login(auth.open_login().code).grant->token;
  CHECK(auth.check(first, false, {}) == SessionCheck::Ok);
  // Opening a window alone does not end the session.
  const LoginWindow again = auth.open_login();
  CHECK(auth.check(first, false, {}) == SessionCheck::Ok);
  const std::string second = auth.login(again.code).grant->token;
  CHECK(second != first);
  CHECK(auth.check(first, false, {}) == SessionCheck::NoSession);
  CHECK(auth.check(second, false, {}) == SessionCheck::Ok);

  // Logout needs the session's own token.
  CHECK(!auth.logout(first));
  CHECK(auth.check(second, false, {}) == SessionCheck::Ok);
  CHECK(auth.logout(second));
  CHECK(auth.check(second, false, {}) == SessionCheck::NoSession);

  // Five wrong codes close the window, even for the right code.
  const LoginWindow guarded = auth.open_login();
  for (int i = 0; i < kMaxLoginAttempts; ++i) {
    const LoginResult r = auth.login("AAAAAAAA");
    CHECK(r.error == LoginError::WrongCode && r.attempts_left == kMaxLoginAttempts - 1 - i);
  }
  CHECK(!auth.login_open());
  CHECK(auth.login(guarded.code).error == LoginError::Closed);

  // An old code is refused, and says so once.
  const LoginWindow old = auth.open_login();
  clock.now += kLoginWindowMs;
  CHECK(!auth.login_open());
  CHECK(auth.login(old.code).error == LoginError::Expired);
  CHECK(auth.login(old.code).error == LoginError::Closed);

  // The device can end the session at any time.
  const std::string ended = auth.login(auth.open_login().code).grant->token;
  auth.end_session();
  CHECK(auth.check(ended, false, {}) == SessionCheck::NoSession);

  // Two logins never give the same secrets.
  const SessionGrant a = *auth.login(auth.open_login().code).grant;
  const SessionGrant b = *auth.login(auth.open_login().code).grant;
  CHECK(a.token != b.token && a.csrf != b.csrf);

  // The idle stop of the server.
  IdleStop idle(clock, 900'000);
  CHECK(!idle.due() && idle.remaining_ms() == 900'000);
  clock.now += 899'999;
  CHECK(!idle.due() && idle.remaining_ms() == 1);
  idle.activity();
  clock.now += 899'999;
  CHECK(!idle.due());
  clock.now += 1;
  CHECK(idle.due() && idle.remaining_ms() == 0);
  clock.now += 5'000'000;
  CHECK(idle.due());
}

void test_guard() {
  GuardConfig config;
  config.hosts = {kHost, "192.168.1.20:8765"};
  const auto verdict = [&config](std::string_view host, std::string_view origin,
                                 std::string_view site) {
    HttpRequest r;
    r.method = "POST";
    if (!host.empty()) {
      r.headers.emplace_back("host", std::string(host));
    }
    if (!origin.empty()) {
      r.headers.emplace_back("origin", std::string(origin));
    }
    if (!site.empty()) {
      r.headers.emplace_back("sec-fetch-site", std::string(site));
    }
    return check_request_origin(r, config);
  };

  // The device's own names, any case; nothing else.
  CHECK(verdict(kHost, "", "") == GuardVerdict::Ok);
  CHECK(verdict("PocketBrain.local:8765", "", "") == GuardVerdict::Ok);
  CHECK(verdict("192.168.1.20:8765", "", "") == GuardVerdict::Ok);
  CHECK(verdict("", "", "") == GuardVerdict::BadHost);
  CHECK(verdict("pocketbrain.local", "", "") == GuardVerdict::BadHost);  // no port
  CHECK(verdict("pocketbrain.local:443", "", "") == GuardVerdict::BadHost);
  CHECK(verdict("evil.example:8765", "", "") == GuardVerdict::BadHost);  // DNS rebinding
  CHECK(verdict("pocketbrain.local:8765.evil.example", "", "") == GuardVerdict::BadHost);

  // Origin, when present, is the device itself over HTTPS, under the same name.
  CHECK(verdict(kHost, kOrigin, "") == GuardVerdict::Ok);
  CHECK(verdict(kHost, "HTTPS://PocketBrain.local:8765", "") == GuardVerdict::Ok);
  CHECK(verdict(kHost, "http://pocketbrain.local:8765", "") == GuardVerdict::BadOrigin);
  CHECK(verdict(kHost, "https://evil.example", "") == GuardVerdict::BadOrigin);
  CHECK(verdict(kHost, "https://192.168.1.20:8765", "") == GuardVerdict::BadOrigin);
  CHECK(verdict(kHost, "https://pocketbrain.local:8765.evil.example", "") ==
        GuardVerdict::BadOrigin);
  CHECK(verdict(kHost, "null", "") == GuardVerdict::BadOrigin);  // a sandboxed frame, a file

  // Sec-Fetch-Site, when present.
  CHECK(verdict(kHost, kOrigin, "same-origin") == GuardVerdict::Ok);
  CHECK(verdict(kHost, "", "none") == GuardVerdict::Ok);  // typed address, bookmark
  CHECK(verdict(kHost, "", "cross-site") == GuardVerdict::CrossSite);
  CHECK(verdict(kHost, "", "same-site") == GuardVerdict::CrossSite);
  CHECK(!describe(GuardVerdict::BadHost).empty() && describe(GuardVerdict::Ok) == "ok");

  // Cookies.
  CHECK(cookie_value("__Host-pb_session=pbs_x", kSessionCookie) == "pbs_x");
  CHECK(cookie_value("a=1; __Host-pb_session=pbs_x; b=2", kSessionCookie) == "pbs_x");
  CHECK(cookie_value("a=1;__Host-pb_session=pbs_x", kSessionCookie) == "pbs_x");
  CHECK(cookie_value("x__Host-pb_session=no; a=1", kSessionCookie).empty());
  CHECK(cookie_value("__Host-pb_session", kSessionCookie).empty());
  CHECK(cookie_value("", kSessionCookie).empty());
  CHECK(cookie_value("a=b=c", "a") == "b=c");

  // Headers of every answer.
  HttpResponse response;
  add_security_headers(response, kApiCsp);
  CHECK(response.header("Cache-Control") == "no-store");
  CHECK(response.header("X-Content-Type-Options") == "nosniff");
  CHECK(response.header("Referrer-Policy") == "no-referrer");
  CHECK(response.header("Content-Security-Policy") == kApiCsp);
  const std::string csp = page_csp("c2NyaXB0", "c3R5bGU=");
  CHECK(csp.find("script-src 'sha256-c2NyaXB0'") != std::string::npos);
  CHECK(csp.find("style-src 'sha256-c3R5bGU='") != std::string::npos);
  CHECK(csp.find("default-src 'none'") == 0);
  CHECK(csp.find("connect-src 'self'") != std::string::npos);
  CHECK(csp.find("frame-ancestors 'none'") != std::string::npos);
  CHECK(csp.find("unsafe") == std::string::npos);
  CHECK(page_csp({}, {}).find("script-src 'none'") != std::string::npos);
  // The hash a policy names: SHA-256 in standard base64 (the example of the CSP specification).
  CHECK(csp_hash("alert('Hello, world.');") == "qznLcsROx4GACP2dm0UCKCzCG+HiZ1guq6ZZDob/Tng=");
  CHECK(csp_hash("") == "47DEQpj8HBSa+/TImW+5JCeuQeRkm5NMpJWZG3hSuFU=");
  const PortalPage built = page_from_html(
      "<!doctype html><style>p{margin:0}</style><p>x</p><script>alert('Hello, world.');</script>");
  CHECK(built.csp.find("script-src 'sha256-qznLcsROx4GACP2dm0UCKCzCG+HiZ1guq6ZZDob/Tng='") !=
        std::string::npos);
  CHECK(built.csp.find("style-src 'sha256-" + csp_hash("p{margin:0}") + "'") != std::string::npos);
  CHECK(built.body.find("<p>x</p>") != std::string::npos && !built.gzip);
  // A page without script or style allows none; a script with attributes is not named.
  CHECK(page_from_html("<p>x</p>").csp.find("script-src 'none'; style-src 'none'") !=
        std::string::npos);
  CHECK(page_from_html("<script src=\"https://evil.example/x.js\"></script>")
            .csp.find("script-src 'none'") != std::string::npos);
}

void test_note_check() {
  // The revision is the SHA-256 of the bytes (FIPS 180-4 test vectors).
  CHECK(note_revision("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  CHECK(note_revision("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  CHECK(is_revision(note_revision("x")));
  CHECK(!is_revision("") && !is_revision(std::string(64, 'g')) &&
        !is_revision(std::string(63, 'a')));
  CHECK(!is_revision(std::string(64, 'A')));

  // UTF-8.
  CHECK(valid_utf8("") && valid_utf8("plain") && valid_utf8("caf\xC3\xA9"));
  CHECK(valid_utf8("\xE2\x82\xAC") && valid_utf8("\xF0\x9F\x98\x80"));
  CHECK(!valid_utf8("\xC3"));              // cut short
  CHECK(!valid_utf8("\xE9t\xE9"));         // Latin-1
  CHECK(!valid_utf8("\xC0\xAF"));          // overlong
  CHECK(!valid_utf8("\xE0\x80\xAF"));      // overlong
  CHECK(!valid_utf8("\xED\xA0\x80"));      // surrogate
  CHECK(!valid_utf8("\xF4\x90\x80\x80"));  // above U+10FFFF
  CHECK(!valid_utf8("\xF8\x88\x80\x80\x80"));
  CHECK(!valid_utf8("\x80"));

  // Ordinary notes.
  const NoteCheck plain = check_note("Projects/plan.md", "# Plan\nShip it.\n");
  CHECK(plain.ok && plain.kind == NoteKind::Markdown && plain.warnings.size() == 1);
  const NoteCheck titled =
      check_note("Projects/plan.md", "---\ntitle: Plan\ntags: [a, b]\n---\n# Plan\n");
  CHECK(titled.ok && titled.warnings.empty());
  CHECK(check_note("Inbox/empty.md", "").ok);
  CHECK(
      check_note("Resources/accents.md", "---\ntitle: \xC3\x89t\xC3\xA9\n---\nCaf\xC3\xA9\r\n").ok);

  const auto refused = [](std::string_view path, std::string_view content) {
    const NoteCheck c = check_note(path, content);
    return c.ok ? std::string("ok") : c.code;
  };
  // Paths: the same guard as everywhere else.
  CHECK(refused("plan.md", "x") == "bad_path");
  CHECK(refused("Projects/../plan.md", "x") == "bad_path");
  CHECK(refused("/Projects/plan.md", "x") == "bad_path");
  CHECK(refused("Projects/.hidden.md", "x") == "bad_path");
  CHECK(refused("Projects/plan.txt", "x") == "bad_path");
  CHECK(refused("Elsewhere/plan.md", "x") == "bad_path");
  CHECK(refused(".pocketbrain/history/Projects/plan.md", "x") == "bad_path");
  // Content.
  CHECK(refused("Projects/big.md", std::string(kMaxPortalNoteBytes + 1, 'a')) == "too_large");
  CHECK(check_note("Projects/big.md", std::string(kMaxPortalNoteBytes, 'a')).ok);
  CHECK(check_note("Projects/big.md", std::string(40'000, 'a')).warnings.size() == 2);
  CHECK(refused("Projects/latin1.md", "\xE9t\xE9") == "bad_utf8");
  CHECK(refused("Projects/nul.md", std::string("a\0b", 3)) == "control_character");
  CHECK(refused("Projects/esc.md", "a\x1B[31m") == "control_character");
  CHECK(refused("Projects/del.md", "a\x7F") == "control_character");
  CHECK(check_note("Projects/tabs.md", "a\tb\r\nc\n").ok);
  CHECK(refused("Projects/open.md", "---\ntitle: never closed\n") == "bad_front_matter");
  CHECK(refused("Projects/line.md", "---\nno colon here\n---\n") == "bad_front_matter");
  // JSON files are data: they must parse.
  CHECK(check_note("Resources/data.json", R"({"a":[1,2,3]})").kind == NoteKind::Json);
  CHECK(check_note("Resources/data.json", R"({"a":[1,2,3]})").ok);
  CHECK(refused("Resources/data.json", "{not json") == "bad_json");
  CHECK(refused("Resources/data.json", "42") == "bad_json");

  // Pocket Habit notes must be what their name says.
  const NoteCheck checkin = check_note("Areas/Habits/2026-12/2026-12-14-0742.md", kCheckIn);
  CHECK(checkin.ok && checkin.kind == NoteKind::HabitCheckIn);
  CHECK(check_note("Areas/Habits/2026-12/2026-12-14-0742-2.md", kCheckIn).ok);
  const NoteCheck day = check_note("Areas/Habits/2026-12/2026-12-16-day.md", kDayNote);
  CHECK(day.ok && day.kind == NoteKind::HabitDay);
  const NoteCheck log = check_note("Areas/Habits/2026-12/2026-12-14-1830-log.md", kHabitLog);
  CHECK(log.ok && log.kind == NoteKind::HabitLog);
  const NoteCheck config =
      check_note("Areas/Habits/config/habits-2026-12-10-0800.md", kHabitConfig);
  CHECK(config.ok && config.kind == NoteKind::HabitConfig);

  // A configuration: the reader takes the one whose name sorts last, so the name is fixed.
  CHECK(check_note("Areas/Habits/config/habits-2026-12-10-0800-2.md", kHabitConfig).ok);
  CHECK(refused("Areas/Habits/config/zzz.md", kHabitConfig) == "bad_habit_path");
  CHECK(refused("Areas/Habits/config/habits-2026-12-10.md", kHabitConfig) == "bad_habit_path");
  CHECK(refused("Areas/Habits/config/habits-2026-12-10-2500.md", kHabitConfig) == "bad_habit_path");
  CHECK(refused("Areas/Habits/config/habits-2026-12-10-0860.md", kHabitConfig) == "bad_habit_path");
  CHECK(refused("Areas/Habits/config/habits-2026-12-10-0800-5.md", kHabitConfig) ==
        "bad_habit_path");
  CHECK(refused("Areas/Habits/config/habits-2026-13-10-0800.md", kHabitConfig) == "bad_habit_path");
  CHECK(refused("Areas/Habits/config/Habits-2026-12-10-0800.md", kHabitConfig) == "bad_habit_path");
  CHECK(refused("Areas/Habits/config/habits-2026-12-11-0800.md", kHabitConfig) == "bad_habit_note");
  CHECK(refused("Areas/Habits/config/habits-2099-01-01-0000.md", kHabitConfig) == "bad_habit_note");

  // The date of the note is the date of its name, and the month folder agrees.
  CHECK(refused("Areas/Habits/2026-12/2026-12-15-0742.md", kCheckIn) == "bad_habit_note");
  CHECK(refused("Areas/Habits/2026-11/2026-12-14-0742.md", kCheckIn) == "bad_habit_path");
  CHECK(refused("Areas/Habits/2026-12/2026-12-17-day.md", kDayNote) == "bad_habit_note");
  CHECK(refused("Areas/Habits/2026-12/notes.md", kCheckIn) == "bad_habit_path");
  CHECK(refused("Areas/Habits/loose.md", kCheckIn) == "bad_habit_path");
  CHECK(refused("Areas/Habits/2026-12/deep/2026-12-14-0742.md", kCheckIn) == "bad_habit_path");
  CHECK(refused("Areas/Habits/2026-12/2026-12-14-0742.json", "{}") == "bad_habit_path");
  // The wrong kind, or free text, under the habit folder.
  CHECK(refused("Areas/Habits/2026-12/2026-12-14-day.md", kCheckIn) == "bad_habit_note");
  CHECK(refused("Areas/Habits/2026-12/2026-12-14-0742.md", "# just a note\n") == "bad_habit_note");
  CHECK(refused("Areas/Habits/config/habits-2026-12-10-0800.md", kCheckIn) == "bad_habit_note");
  CHECK(refused("Areas/Habits/2026-12/2026-12-14-0742.md",
                "---\ntype: checkin\ndate: 2026-02-30\ntime: \"07:00\"\n---\n") ==
        "bad_habit_note");
  const std::string padded = std::string(kCheckIn) + std::string(kMaxPortalHabitNoteBytes, ' ');
  CHECK(refused("Areas/Habits/2026-12/2026-12-14-0742.md", padded) == "too_large");
  // Next to the habit folder, a note is an ordinary note.
  CHECK(check_note("Areas/Habitsx/notes.md", "# free\n").kind == NoteKind::Markdown);
  CHECK(kind_name(NoteKind::HabitDay) == "habit-day" && kind_name(NoteKind::Json) == "json");
}

void test_service_guard_and_routing() {
  Rig rig;
  // The page: one file, strict policy, never cached.
  HttpResponse page = rig.portal.handle(Rig::request("GET", "/portal"));
  CHECK(page.status == 200 && page.header("Content-Type") == "text/html; charset=utf-8");
  CHECK(page.header("Content-Security-Policy").find("frame-ancestors 'none'") !=
        std::string_view::npos);
  CHECK(page.header("Cache-Control") == "no-store");
  CHECK(page.header("Content-Encoding").empty());
  rig.portal.set_page(PortalPage{"\x1f\x8b gz", true, page_csp("aGFzaA==", {})});
  page = rig.portal.handle(Rig::request("GET", "/portal/"));
  CHECK(page.status == 200 && page.header("Content-Encoding") == "gzip");
  CHECK(page.header("Content-Security-Policy").find("'sha256-aGFzaA=='") != std::string_view::npos);
  CHECK(rig.portal.handle(Rig::request("POST", "/portal", "{}")).status == 405);
  rig.portal.set_page(PortalPage{});
  CHECK(rig.portal.handle(Rig::request("GET", "/portal")).status == 503);

  CHECK(PortalService::owns("/portal") && PortalService::owns("/portal/api/v1/session"));
  CHECK(!PortalService::owns("/portalx") && !PortalService::owns("/mcp") &&
        !PortalService::owns("/"));

  // Host first: nothing is answered under a foreign name, not even the page.
  HttpRequest foreign = Rig::request("GET", "/portal");
  foreign.headers[0].second = "evil.example:8765";
  CHECK(rig.portal.handle(foreign).status == 421);
  HttpRequest nameless = Rig::request("GET", "/portal/api/v1/session");
  nameless.headers.clear();
  CHECK(rig.portal.handle(nameless).status == 421);

  // Another site's script or form: refused before the login is even looked at.
  rig.auth.open_login();
  HttpRequest cross =
      Rig::request("POST", "/portal/api/v1/session/login", R"({"code":"AAAAAAAA"})");
  cross.headers.emplace_back("origin", "https://evil.example");
  HttpResponse refused = rig.portal.handle(cross);
  CHECK(refused.status == 403 && str(parse(refused.body)["error"]) == "forbidden_origin");
  // A link on another site may open the page, and nothing else.
  rig.portal.set_page(PortalPage{"<!doctype html><title>Pocket Brain</title>", false, {}});
  HttpRequest navigated = Rig::request("GET", "/portal");
  navigated.headers.emplace_back("sec-fetch-site", "cross-site");
  CHECK(rig.portal.handle(navigated).status == 200);
  navigated.path = "/portal/api/v1/session";
  CHECK(rig.portal.handle(navigated).status == 403);
  navigated.path = "/portal";
  navigated.method = "POST";
  CHECK(rig.portal.handle(navigated).status == 403);
  navigated.method = "GET";
  navigated.headers.emplace_back("origin", "https://evil.example");
  CHECK(rig.portal.handle(navigated).status == 403);
  // None of them used up a try.
  CHECK(rig.auth.login("ZZZZZZZZ").attempts_left == kMaxLoginAttempts - 1);

  // Routing.
  CHECK(rig.portal.handle(Rig::request("GET", "/portal/api/v1/nothing")).status == 404);
  CHECK(rig.portal.handle(Rig::request("GET", "/portal/other")).status == 404);
  CHECK(rig.portal.handle(Rig::request("GET", "/portal/api/v2/session")).status == 404);
  const HttpResponse get_on_post =
      rig.portal.handle(Rig::request("GET", "/portal/api/v1/notes/list"));
  CHECK(get_on_post.status == 405 && get_on_post.header("Allow") == "POST");
  const HttpResponse post_on_get =
      rig.portal.handle(Rig::request("POST", "/portal/api/v1/session", "{}"));
  CHECK(post_on_get.status == 405 && post_on_get.header("Allow") == "GET");

  // Only JSON bodies: what a plain HTML form can send is refused.
  for (const char* type :
       {"text/plain", "application/x-www-form-urlencoded", "multipart/form-data; boundary=x", ""}) {
    HttpRequest form =
        Rig::request("POST", "/portal/api/v1/session/login", R"({"code":"AAAAAAAA"})");
    form.headers[1].second = type;
    CHECK(rig.portal.handle(form).status == 415);
  }
  HttpRequest charset = Rig::request("POST", "/portal/api/v1/session/login", R"({"code":"A"})");
  charset.headers[1].second = "Application/JSON; charset=utf-8";
  CHECK(rig.portal.handle(charset).status == 403);  // read, and the code is wrong

  // Size.
  HttpRequest big = Rig::request("POST", "/portal/api/v1/notes/write");
  big.body.assign(kMaxPortalBodyBytes + 1, 'a');
  CHECK(rig.portal.handle(big).status == 413);

  // Every answer carries the security headers, errors included.
  for (const HttpResponse& r :
       {refused, get_on_post, rig.portal.handle(Rig::request("GET", "/portal/api/v1/session"))}) {
    CHECK(r.header("Cache-Control") == "no-store");
    CHECK(r.header("X-Content-Type-Options") == "nosniff");
    CHECK(r.header("Content-Security-Policy") == kApiCsp);
    CHECK(r.header("Content-Type") == "application/json");
  }
}

void test_service_session() {
  Rig rig;
  const auto status = [&rig](const HttpRequest& r) { return parse(rig.portal.handle(r).body); };

  // Signed out: the answer says only whether a code can be typed.
  JsonDocument out = status(Rig::request("GET", "/portal/api/v1/session"));
  CHECK(out["authenticated"] == false && out["login_open"] == false);
  CHECK(str(out["api"]) == "pocket-brain-portal/1");
  CHECK(out["device"].isNull() && out["csrf"].isNull());

  // No session, no notes.
  HttpResponse denied = rig.portal.handle(Rig::request("POST", "/portal/api/v1/notes/list", "{}"));
  CHECK(denied.status == 401 && denied.header("WWW-Authenticate").find("Bearer") == 0);
  CHECK(str(parse(denied.body)["error"]) == "unauthorized");

  // Login needs the device.
  HttpResponse closed = rig.portal.handle(
      Rig::request("POST", "/portal/api/v1/session/login", R"({"code":"AAAAAAAA"})"));
  CHECK(closed.status == 409 && str(parse(closed.body)["error"]) == "login_closed");
  CHECK(rig.portal.handle(Rig::request("POST", "/portal/api/v1/session/login", "nope")).status ==
        400);
  CHECK(rig.portal.handle(Rig::request("POST", "/portal/api/v1/session/login", R"({"code":7})"))
            .status == 400);

  const LoginWindow window = rig.auth.open_login();
  CHECK(status(Rig::request("GET", "/portal/api/v1/session"))["login_open"] == true);
  HttpResponse wrong = rig.portal.handle(
      Rig::request("POST", "/portal/api/v1/session/login", R"({"code":"ZZZZZZZZ"})"));
  CHECK(wrong.status == 403 && parse(wrong.body)["attempts_left"] == kMaxLoginAttempts - 1);
  CHECK(wrong.header("Set-Cookie").empty());
  CHECK(rig.portal
            .handle(Rig::request("POST", "/portal/api/v1/session/login",
                                 R"({"code":")" + window.code + R"(","transport":"query"})"))
            .status == 400);

  // A browser signs in: the token goes in a cookie the page cannot read, never in the body.
  HttpResponse in = rig.portal.handle(
      Rig::request("POST", "/portal/api/v1/session/login", R"({"code":")" + window.code + R"("})"));
  CHECK(in.status == 200);
  const std::string cookie(in.header("Set-Cookie"));
  CHECK(cookie.rfind("__Host-pb_session=pbs_", 0) == 0);
  CHECK(cookie.find("; Path=/; Secure; HttpOnly; SameSite=Strict") != std::string::npos);
  CHECK(cookie.find("Max-Age") == std::string::npos && cookie.find("Domain") == std::string::npos);
  out = parse(in.body);
  CHECK(out["authenticated"] == true && out["token"].isNull());
  CHECK(in.body.find("pbs_") == std::string::npos);
  CHECK(out["idle_timeout_s"] == 900 && out["max_session_s"] == 28'800);
  rig.token = cookie.substr(cookie.find('=') + 1, cookie.find(';') - cookie.find('=') - 1);
  rig.csrf = str(out["csrf"]);
  CHECK(!rig.csrf.empty());

  // The cookie alone is not enough for anything that acts.
  HttpRequest no_csrf = rig.browser("/portal/api/v1/notes/list", "{}");
  no_csrf.headers.pop_back();
  HttpResponse csrf_refused = rig.portal.handle(no_csrf);
  CHECK(csrf_refused.status == 403 && str(parse(csrf_refused.body)["error"]) == "bad_csrf");
  no_csrf.headers.emplace_back("x-pb-csrf", "guess");
  CHECK(rig.portal.handle(no_csrf).status == 403);
  CHECK(rig.portal.handle(rig.browser("/portal/api/v1/notes/list", "{}")).status == 200);

  // A reloaded page gets its CSRF token back from the session route.
  HttpRequest peek = Rig::request("GET", "/portal/api/v1/session");
  peek.headers.emplace_back("cookie", std::string(kSessionCookie) + "=" + rig.token);
  out = status(peek);
  CHECK(out["authenticated"] == true && str(out["csrf"]) == rig.csrf);
  CHECK(str(out["device"]["name"]) == "Pocket Brain" &&
        str(out["device"]["firmware"]) == "0.0.0-test");
  CHECK(out["device"]["time"].isNull());  // no clock given
  CHECK(out["limits"]["note_bytes"] == 65'536 && out["limits"]["read_bytes"] == 262'144);
  CHECK(out["idle_left_s"] == 900);
  rig.portal.set_local_clock([] { return pb::memory::LocalStamp{2026, 12, 17, 9, 5}; });
  CHECK(str(status(peek)["device"]["time"]) == "2026-12-17T09:05");
  rig.portal.set_local_clock(
      []() -> std::optional<pb::memory::LocalStamp> { return std::nullopt; });
  CHECK(status(peek)["device"]["time"].isNull());

  // Polling the status does not keep the session alive.
  rig.clock.now += kSessionIdleMs - 60'000;
  CHECK(status(peek)["idle_left_s"] == 60);
  rig.clock.now += 30'000;
  CHECK(status(peek)["idle_left_s"] == 30);
  // A request does.
  CHECK(rig.portal.handle(rig.browser("/portal/api/v1/notes/list", "{}")).status == 200);
  CHECK(status(peek)["idle_left_s"] == 900);
  // Then silence ends it.
  rig.clock.now += kSessionIdleMs;
  CHECK(status(peek)["authenticated"] == false);
  CHECK(rig.portal.handle(rig.browser("/portal/api/v1/notes/list", "{}")).status == 401);

  // Logout clears the cookie.
  CHECK(rig.sign_in());
  HttpResponse bye = rig.portal.handle(rig.browser("/portal/api/v1/session/logout", "{}"));
  CHECK(bye.status == 200 && bye.header("Set-Cookie").find("Max-Age=0") != std::string_view::npos);
  CHECK(rig.portal.handle(rig.browser("/portal/api/v1/notes/list", "{}")).status == 401);

  // The idle stop of the server follows the session, not the traffic.
  IdleStop idle(rig.clock, kSessionIdleMs);
  rig.portal.set_idle_stop(&idle);
  rig.clock.now += 600'000;
  CHECK(idle.remaining_ms() == kSessionIdleMs - 600'000);
  rig.portal.handle(Rig::request("GET", "/portal"));                           // a page load
  rig.portal.handle(Rig::request("POST", "/portal/api/v1/notes/list", "{}"));  // refused
  rig.portal.handle(peek);                                                     // a status look
  CHECK(idle.remaining_ms() == kSessionIdleMs - 600'000);
  CHECK(rig.sign_in());  // a sign-in is activity
  CHECK(idle.remaining_ms() == kSessionIdleMs);
  rig.clock.now += 1'000;
  HttpRequest status_look = Rig::request("GET", "/portal/api/v1/session");
  status_look.headers.emplace_back("cookie", std::string(kSessionCookie) + "=" + rig.token);
  CHECK(parse(rig.portal.handle(status_look).body)["authenticated"] == true);
  CHECK(idle.remaining_ms() == kSessionIdleMs - 1'000);
  CHECK(rig.portal.handle(rig.browser("/portal/api/v1/notes/list", "{}")).status == 200);
  CHECK(idle.remaining_ms() == kSessionIdleMs);
  rig.portal.set_idle_stop(nullptr);
  CHECK(rig.portal.handle(rig.browser("/portal/api/v1/session/logout", "{}")).status == 200);

  // The Desktop Hub: the token in the body, once; Authorization afterwards; no cookie, no CSRF.
  CHECK(rig.sign_in("bearer"));
  CHECK(rig.token.rfind("pbs_", 0) == 0);
  CHECK(rig.portal.handle(rig.hub("/portal/api/v1/notes/list", "{}")).status == 200);
  HttpResponse hub_bye = rig.portal.handle(rig.hub("/portal/api/v1/session/logout", "{}"));
  CHECK(hub_bye.status == 200 && hub_bye.header("Set-Cookie").empty());
  CHECK(rig.portal.handle(rig.hub("/portal/api/v1/notes/list", "{}")).status == 401);

  // A request that names Authorization is judged on it alone, even with a good cookie.
  CHECK(rig.sign_in());
  HttpRequest both = rig.browser("/portal/api/v1/notes/list", "{}");
  both.headers.emplace_back("authorization", "Bearer pbs_wrong");
  CHECK(rig.portal.handle(both).status == 401);

  // A new login ends the earlier session.
  const std::string earlier = rig.token;
  CHECK(rig.sign_in("bearer") && rig.token != earlier);
  HttpRequest stale = Rig::request("POST", "/portal/api/v1/notes/list", "{}");
  stale.headers.emplace_back("authorization", "Bearer " + earlier);
  CHECK(rig.portal.handle(stale).status == 401);
}

void test_service_rate_limit() {
  Rig rig;
  pb::mcp::AuthRateLimiter limiter(rig.clock);
  rig.portal.set_rate_limiter(&limiter);
  const auto attempt = [&rig](std::string_view code, std::string_view client) {
    HttpRequest r = Rig::request("POST", "/portal/api/v1/session/login",
                                 R"({"code":")" + std::string(code) + R"("})");
    r.client = std::string(client);
    return rig.portal.handle(r);
  };
  // Wrong codes from one address: five are answered, then it waits.
  LoginWindow window = rig.auth.open_login();
  for (std::uint32_t i = 0; i < pb::mcp::AuthRateLimiter::kFreeFailures; ++i) {
    if (!rig.auth.login_open()) {
      window = rig.auth.open_login();  // the owner asks for a new code
    }
    CHECK(attempt("ZZZZZZZZ", "192.168.1.66").status == 403);
  }
  window = rig.auth.open_login();
  const HttpResponse blocked = attempt(window.code, "192.168.1.66");
  CHECK(blocked.status == 429 && blocked.header("Retry-After") == "1");
  CHECK(rig.auth.login_open());  // the blocked try did not reach the code
  // Another address is not held back.
  CHECK(attempt(window.code, "192.168.1.50").status == 200);
  // A closed window or a malformed body is not a guess.
  for (int i = 0; i < 8; ++i) {
    CHECK(attempt("AAAAAAAA", "192.168.1.77").status == 409);
  }
  CHECK(limiter.retry_after_ms("192.168.1.77") == 0);
}

void test_service_notes() {
  Rig rig;
  rig.card.files["Projects/plan.md"] = "---\ntitle: Plan\n---\n# Plan\n";
  rig.card.files["Projects/sub/deep.md"] = "deep";
  rig.card.files["Areas/garden.md"] = "# Garden\n";
  rig.card.files["Areas/garden.md.tmp"] = "half written";
  rig.card.files["Areas/photo.png"] = "not a note";
  rig.card.files["Inbox/idea.md"] = "idea";
  rig.card.files["Resources/huge.md"] = std::string(pb::memory::kMaxNoteReadBytes + 1, 'h');
  rig.card.files["Resources/long.md"] = std::string(kMaxPortalNoteBytes + 1, 'l');
  rig.card.files["Resources/latin1.md"] = "\xE9t\xE9";
  rig.card.files[".pocketbrain/secret.md"] = "outside the notebook";
  CHECK(rig.sign_in("bearer"));
  const auto call = [&rig](std::string_view route, const std::string& body) {
    return rig.portal.handle(rig.hub(std::string("/portal/api/v1/") + std::string(route), body));
  };

  // List: every PARA folder, sorted, only what the path guard accepts.
  JsonDocument out = parse(call("notes/list", "{}").body);
  CHECK(out["total"] == 7 && out["notes"].size() == 7 && out["next"].isNull());
  CHECK(str(out["notes"][0]["path"]) == "Areas/garden.md" && out["notes"][0]["size"] == 9);
  CHECK(str(out["notes"][6]["path"]) == "Resources/long.md");
  CHECK(out["truncated"] == false);
  out = parse(call("notes/list", R"({"folder":"Projects"})").body);
  CHECK(out["total"] == 2 && str(out["notes"][1]["path"]) == "Projects/sub/deep.md");
  CHECK(parse(call("notes/list", R"({"folder":"Archives"})").body)["total"] == 0);
  CHECK(call("notes/list", R"({"folder":"Projects/sub"})").status == 400);
  CHECK(call("notes/list", R"({"folder":".pocketbrain"})").status == 400);
  CHECK(call("notes/list", R"({"limit":0})").status == 400);
  CHECK(call("notes/list", "[]").status == 400);
  // Pages: "next" is sent back as "after".
  out = parse(call("notes/list", R"({"limit":3})").body);
  CHECK(out["notes"].size() == 3 && str(out["next"]) == "Projects/plan.md" && out["total"] == 7);
  out = parse(call("notes/list", R"({"limit":3,"after":"Projects/plan.md"})").body);
  CHECK(out["notes"].size() == 3 && str(out["notes"][0]["path"]) == "Projects/sub/deep.md");
  CHECK(str(out["next"]) == "Resources/latin1.md");
  out = parse(call("notes/list", R"({"limit":3,"after":"Resources/latin1.md"})").body);
  CHECK(out["notes"].size() == 1 && out["next"].isNull());

  // Read: the text and its revision.
  HttpResponse read = call("notes/read", R"({"path":"Projects/plan.md"})");
  out = parse(read.body);
  CHECK(read.status == 200 && str(out["content"]) == "---\ntitle: Plan\n---\n# Plan\n");
  CHECK(str(out["revision"]) == note_revision("---\ntitle: Plan\n---\n# Plan\n"));
  CHECK(out["size"] == 27 && out["writable"] == true);
  CHECK(call("notes/read", R"({"path":"Projects/none.md"})").status == 404);
  CHECK(call("notes/read", R"({"path":"../etc/passwd"})").status == 400);
  CHECK(call("notes/read", R"({"path":".pocketbrain/secret.md"})").status == 400);
  CHECK(call("notes/read", R"({"path":"Areas/garden.md.tmp"})").status == 400);
  CHECK(call("notes/read", R"({"path":"Resources/huge.md"})").status == 413);
  CHECK(call("notes/read", R"({"path":"Resources/latin1.md"})").status == 422);
  CHECK(call("notes/read", R"({})").status == 400);
  CHECK(parse(call("notes/read", R"({"path":"Resources/long.md"})").body)["writable"] == false);

  // Create.
  const std::string fresh = "---\ntitle: Fresh\n---\nNew note.\n";
  JsonDocument body;
  body["path"] = "Inbox/fresh.md";
  body["content"] = fresh;
  std::string payload;
  serializeJson(body, payload);
  HttpResponse made = call("notes/write", payload);
  out = parse(made.body);
  CHECK(made.status == 200 && out["created"] == true && out["previous_kept"] == false);
  CHECK(str(out["revision"]) == note_revision(fresh) && str(out["kind"]) == "markdown");
  CHECK(rig.card.files["Inbox/fresh.md"] == fresh && rig.card.replaced == 0);
  CHECK(rig.indexer.paths.size() == 1 && rig.indexer.paths[0] == "Inbox/fresh.md");

  // Creating over a note never overwrites it.
  body["content"] = "other text\n";
  payload.clear();
  serializeJson(body, payload);
  HttpResponse exists = call("notes/write", payload);
  out = parse(exists.body);
  CHECK(exists.status == 409 && str(out["error"]) == "exists");
  CHECK(str(out["current_revision"]) == note_revision(fresh));
  CHECK(rig.card.files["Inbox/fresh.md"] == fresh);

  // Update: only the revision that was read.
  const std::string edited = "---\ntitle: Fresh\n---\nEdited note.\n";
  body["content"] = edited;
  body["base_revision"] = note_revision("something else");
  payload.clear();
  serializeJson(body, payload);
  HttpResponse stale = call("notes/write", payload);
  CHECK(stale.status == 409 && str(parse(stale.body)["error"]) == "revision_mismatch");
  CHECK(rig.card.files["Inbox/fresh.md"] == fresh && rig.card.replaced == 0);

  body["base_revision"] = note_revision(fresh);
  payload.clear();
  serializeJson(body, payload);
  HttpResponse updated = call("notes/write", payload);
  out = parse(updated.body);
  CHECK(updated.status == 200 && out["created"] == false && out["previous_kept"] == true);
  CHECK(out["unchanged"] == false && str(out["revision"]) == note_revision(edited));
  CHECK(rig.card.files["Inbox/fresh.md"] == edited && rig.card.replaced == 1);
  // What was replaced is kept, outside the notebook.
  const std::string kept =
      ".pocketbrain/history/Inbox/fresh." + note_revision(fresh).substr(0, 12) + ".md";
  CHECK(rig.card.files.count(kept) == 1 && rig.card.files[kept] == fresh);
  CHECK(call("notes/read", R"({"path":")" + kept + R"("})").status == 400);
  CHECK(parse(call("notes/list", "{}").body)["total"] == 8);  // the history is not listed
  CHECK(rig.indexer.paths.size() == 2);

  // The same request again (a retry after a lost answer): the card already holds
  // these bytes, so it is a success that writes nothing, and keeps no second copy.
  const std::size_t files_after_update = rig.card.files.size();
  HttpResponse retried = call("notes/write", payload);
  out = parse(retried.body);
  CHECK(retried.status == 200 && out["unchanged"] == true && out["created"] == false);
  CHECK(str(out["revision"]) == note_revision(edited) && rig.card.replaced == 1);
  body["base_revision"] = note_revision(edited);
  payload.clear();
  serializeJson(body, payload);
  HttpResponse same = call("notes/write", payload);
  CHECK(same.status == 200 && parse(same.body)["unchanged"] == true && rig.card.replaced == 1);
  // A create sent twice is the same case.
  JsonDocument again;
  again["path"] = "Inbox/fresh.md";
  again["content"] = edited;
  std::string again_payload;
  serializeJson(again, again_payload);
  CHECK(parse(call("notes/write", again_payload).body)["unchanged"] == true);
  CHECK(rig.indexer.paths.size() == 2 && rig.card.files.size() == files_after_update);

  // An update of a note that is gone.
  body["path"] = "Inbox/gone.md";
  payload.clear();
  serializeJson(body, payload);
  HttpResponse gone = call("notes/write", payload);
  out = parse(gone.body);
  CHECK(gone.status == 409 && str(out["error"]) == "revision_mismatch");
  CHECK(out["current_revision"].isNull() && rig.card.files.count("Inbox/gone.md") == 0);

  // Refused content writes nothing.
  CHECK(call("notes/write", R"({"path":"Inbox/x.md"})").status == 400);
  CHECK(
      call("notes/write", R"({"path":"Inbox/x.md","content":"x","base_revision":"abc"})").status ==
      400);
  CHECK(call("notes/write", R"({"path":"Inbox/x.md","content":"x","base_revision":7})").status ==
        400);
  HttpResponse invalid = call("notes/write", R"({"path":"../x.md","content":"x"})");
  out = parse(invalid.body);
  CHECK(invalid.status == 422 && str(out["error"]) == "invalid_note" &&
        str(out["code"]) == "bad_path");
  CHECK(call("notes/write", R"({"path":"Inbox/x.md","content":"a\u0001b"})").status == 422);
  CHECK(call("notes/write", R"({"path":".pocketbrain/history/x.md","content":"x"})").status == 422);
  CHECK(rig.card.files.count("Inbox/x.md") == 0);

  // A habit note is written only when it is one; a wrong entry can then be corrected.
  body.clear();
  body["path"] = "Areas/Habits/2026-12/2026-12-16-day.md";
  body["content"] = "# not a day note\n";
  payload.clear();
  serializeJson(body, payload);
  CHECK(call("notes/write", payload).status == 422);
  body["content"] = kDayNote;
  payload.clear();
  serializeJson(body, payload);
  HttpResponse day = call("notes/write", payload);
  CHECK(day.status == 200 && str(parse(day.body)["kind"]) == "habit-day");
  std::string corrected(kDayNote);
  corrected.replace(corrected.find("exercise: 30"), 12, "exercise: 45");
  body["content"] = corrected;
  body["base_revision"] = note_revision(kDayNote);
  payload.clear();
  serializeJson(body, payload);
  CHECK(call("notes/write", payload).status == 200);
  CHECK(rig.card.files["Areas/Habits/2026-12/2026-12-16-day.md"] == corrected);

  // A note too large to read is never replaced blindly.
  CHECK(call("notes/write", R"({"path":"Resources/huge.md","content":"x"})").status == 413);
  CHECK(rig.card.files["Resources/huge.md"].size() == pb::memory::kMaxNoteReadBytes + 1);

  // A card that refuses writes: an error, and the note is as it was.
  const int replaced_before = rig.card.replaced;
  rig.card.fail_writes = true;
  CHECK(call("notes/write", R"({"path":"Inbox/new.md","content":"x"})").status == 500);
  body.clear();
  body["path"] = "Inbox/fresh.md";
  body["content"] = "third\n";
  body["base_revision"] = note_revision(edited);
  payload.clear();
  serializeJson(body, payload);
  HttpResponse failed = call("notes/write", payload);
  CHECK(failed.status == 500 && rig.card.files["Inbox/fresh.md"] == edited);
  CHECK(rig.card.replaced == replaced_before);  // no copy kept, so no replace was tried
  rig.card.fail_writes = false;

  // Import check: says what a write would do, and writes nothing.
  const std::size_t files_before = rig.card.files.size();
  out = parse(call("import/check", R"({"path":"Inbox/new.md","content":"# New\n"})").body);
  CHECK(out["ok"] == true && out["exists"] == false && out["warnings"].size() == 1);
  CHECK(str(out["revision"]) == note_revision("# New\n") && out["current_revision"].isNull());
  body.clear();
  body["path"] = "Inbox/fresh.md";
  body["content"] = edited;
  payload.clear();
  serializeJson(body, payload);
  out = parse(call("import/check", payload).body);
  CHECK(out["ok"] == true && out["exists"] == true && out["same"] == true);
  out = parse(call("import/check", R"({"path":"Inbox/fresh.md","content":"different"})").body);
  CHECK(out["exists"] == true && out["same"] == false);
  CHECK(str(out["current_revision"]) == note_revision(edited));
  HttpResponse bad = call("import/check", R"({"path":"Notes/x.md","content":"x"})");
  out = parse(bad.body);
  CHECK(bad.status == 200 && out["ok"] == false && str(out["code"]) == "bad_path");
  CHECK(out["exists"] == false);
  out = parse(call("import/check", R"({"path":".pocketbrain/secret.md","content":"x"})").body);
  CHECK(out["ok"] == false && out["exists"] == false);  // tells nothing about hidden files
  CHECK(call("import/check", R"({"path":"Inbox/x.md"})").status == 400);
  CHECK(rig.card.files.size() == files_before);

  // Without a history folder, a replace keeps no copy and says so.
  PortalConfig bare = Rig::config();
  bare.history_folder.clear();
  PortalService plain(rig.auth, rig.card, rig.card, bare);
  body.clear();
  body["path"] = "Inbox/idea.md";
  body["content"] = "idea, refined\n";
  body["base_revision"] = note_revision("idea");
  payload.clear();
  serializeJson(body, payload);
  HttpResponse unkept = plain.handle(rig.hub("/portal/api/v1/notes/write", payload));
  CHECK(unkept.status == 200 && parse(unkept.body)["previous_kept"] == false);
  CHECK(rig.card.files["Inbox/idea.md"] == "idea, refined\n");
}

// The two doors are separate: an agent token opens nothing on the portal, and
// a portal session opens nothing on /mcp.
void test_isolation() {
  Rig rig;
  pb::mcp::TokenStore tokens(rig.random, rig.clock);
  pb::mcp::PairingManager pairing(tokens, rig.random, rig.clock);
  pb::mcp::McpServer server{pb::mcp::ServerInfo{}};
  pb::mcp::HttpService mcp(server, tokens, pairing, pb::mcp::DeviceConfig{});
  const auto agent =
      tokens.issue("agent", static_cast<std::uint8_t>(pb::mcp::kScopeRead | pb::mcp::kScopeWrite));
  CHECK(agent.has_value());
  const std::string ping = R"({"jsonrpc":"2.0","id":1,"method":"ping"})";
  const auto mcp_call = [&](const std::string& bearer) {
    HttpRequest r;
    r.method = "POST";
    r.path = "/mcp";
    r.headers.emplace_back("content-type", "application/json");
    r.headers.emplace_back("accept", "application/json, text/event-stream");
    r.headers.emplace_back("authorization", "Bearer " + bearer);
    r.body = ping;
    return mcp.handle(r);
  };
  CHECK(mcp_call(agent->token).status == 200);

  // An agent token on the portal: no session.
  HttpRequest with_agent_token = Rig::request("POST", "/portal/api/v1/notes/list", "{}");
  with_agent_token.headers.emplace_back("authorization", "Bearer " + agent->token);
  CHECK(rig.portal.handle(with_agent_token).status == 401);
  HttpRequest as_cookie = Rig::request("POST", "/portal/api/v1/notes/list", "{}");
  as_cookie.headers.emplace_back("cookie", std::string(kSessionCookie) + "=" + agent->token);
  as_cookie.headers.emplace_back("x-pb-csrf", "x");
  CHECK(rig.portal.handle(as_cookie).status == 401);

  // A portal session on /mcp: not a token.
  CHECK(rig.sign_in("bearer"));
  CHECK(rig.portal.handle(rig.hub("/portal/api/v1/notes/list", "{}")).status == 200);
  CHECK(mcp_call(rig.token).status == 401);
  CHECK(tokens.list().size() == 1);  // signing in to the portal issued no agent token

  // /mcp keeps refusing every browser origin, the portal's own included.
  HttpRequest from_page;
  from_page.method = "POST";
  from_page.path = "/mcp";
  from_page.headers.emplace_back("origin", kOrigin);
  from_page.headers.emplace_back("authorization", "Bearer " + agent->token);
  from_page.body = ping;
  CHECK(mcp.handle(from_page).status == 403);

  // The dispatcher's rule: the portal owns /portal and nothing else.
  CHECK(!PortalService::owns("/mcp") && !PortalService::owns("/pair") &&
        !PortalService::owns("/.well-known/pocket-brain"));
}

// --- The contract exchanges, replayed from test/fixtures/portal-api -------------

using Vars = std::map<std::string, std::string>;

// Request side: every {{name}} becomes its remembered value.
std::string expand(std::string text, const Vars& vars) {
  for (const auto& [name, value] : vars) {
    const std::string mark = "{{" + name + "}}";
    for (std::size_t at = text.find(mark); at != std::string::npos; at = text.find(mark, at)) {
      text.replace(at, mark.size(), value);
      at += value.size();
    }
  }
  return text;
}

// Response side: a {{name}} stands for a non-empty text, remembered under that
// name; when the name is already known the text must be the same.
bool match_text(std::string_view pattern, std::string_view actual, Vars& vars) {
  const std::size_t open = pattern.find("{{");
  const std::size_t close = pattern.find("}}");
  if (open == std::string_view::npos || close == std::string_view::npos || close < open) {
    return pattern == actual;
  }
  const std::string_view before = pattern.substr(0, open);
  const std::string_view after = pattern.substr(close + 2);
  if (actual.size() <= before.size() + after.size() || actual.substr(0, before.size()) != before ||
      actual.substr(actual.size() - after.size()) != after) {
    return false;
  }
  const std::string name(pattern.substr(open + 2, close - open - 2));
  const std::string value(
      actual.substr(before.size(), actual.size() - before.size() - after.size()));
  const auto known = vars.find(name);
  if (known != vars.end() && name != "any") {
    return known->second == value;
  }
  vars[name] = value;
  return true;
}

// Every key the fixture names must be in the answer with that value; the answer
// may hold more. "$absent" lists keys the answer must not have.
bool match_json(JsonVariantConst expected, JsonVariantConst actual, Vars& vars, std::string& why,
                const std::string& where) {
  if (expected.is<JsonObjectConst>()) {
    if (!actual.is<JsonObjectConst>()) {
      why = where + ": not an object";
      return false;
    }
    for (JsonPairConst pair : expected.as<JsonObjectConst>()) {
      const std::string key(pair.key().c_str());
      if (key == "$absent") {
        for (JsonVariantConst name : pair.value().as<JsonArrayConst>()) {
          if (!actual[name.as<const char*>()].isUnbound()) {
            why = where + "." + name.as<std::string>() + ": must be absent";
            return false;
          }
        }
        continue;
      }
      if (actual[key].isUnbound()) {
        why = where + "." + key + ": missing";
        return false;
      }
      if (!match_json(pair.value(), actual[key], vars, why, where + "." + key)) {
        return false;
      }
    }
    return true;
  }
  if (expected.is<JsonArrayConst>()) {
    if (!actual.is<JsonArrayConst>() || actual.size() != expected.size()) {
      why = where + ": not an array of " + std::to_string(expected.size());
      return false;
    }
    for (std::size_t i = 0; i < expected.size(); ++i) {
      if (!match_json(expected[i], actual[i], vars, why, where + "[" + std::to_string(i) + "]")) {
        return false;
      }
    }
    return true;
  }
  if (expected.is<const char*>()) {
    if (!actual.is<const char*>() ||
        !match_text(expected.as<std::string_view>(), actual.as<std::string_view>(), vars)) {
      why = where + ": expected \"" + expected.as<std::string>() + "\"";
      return false;
    }
    return true;
  }
  std::string a;
  std::string b;
  serializeJson(expected, a);
  serializeJson(actual, b);
  if (a != b) {
    why = where + ": expected " + a + ", got " + b;
    return false;
  }
  return true;
}

int replay_fixture(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  JsonDocument doc;
  if (deserializeJson(doc, buffer.str()) != DeserializationError::Ok ||
      !doc["steps"].is<JsonArrayConst>()) {
    std::fprintf(stderr, "FAIL %s: not a fixture\n", file.string().c_str());
    ++g_failures;
    return 0;
  }
  Rig rig;
  rig.portal.set_local_clock([] { return pb::memory::LocalStamp{2026, 12, 17, 9, 5}; });
  for (JsonPairConst note : doc["card"].as<JsonObjectConst>()) {
    rig.card.files[note.key().c_str()] = note.value().as<std::string>();
  }
  Vars vars;
  int steps = 0;
  for (JsonVariantConst step : doc["steps"].as<JsonArrayConst>()) {
    ++steps;
    const std::string label = file.filename().string() + " step " + std::to_string(steps);
    // What the owner does on the device before this request.
    for (JsonVariantConst action : step["device"].as<JsonArrayConst>()) {
      const std::string what = action.as<std::string>();
      if (what == "open_login") {
        vars["code"] = rig.auth.open_login().code;
      } else if (what == "close_login") {
        rig.auth.close_login();
      } else if (what == "end_session") {
        rig.auth.end_session();
      } else if (what.rfind("wait_s:", 0) == 0) {
        rig.clock.now += std::stoull(what.substr(7)) * 1000;
      } else {
        std::fprintf(stderr, "FAIL %s: unknown device action %s\n", label.c_str(), what.c_str());
        ++g_failures;
      }
    }
    HttpRequest request;
    request.method = step["request"]["method"].as<std::string>();
    request.path = step["request"]["path"].as<std::string>();
    request.client = "192.168.1.50";
    for (JsonPairConst header : step["request"]["headers"].as<JsonObjectConst>()) {
      request.headers.emplace_back(header.key().c_str(),
                                   expand(header.value().as<std::string>(), vars));
    }
    if (step["request"]["body"].is<const char*>()) {
      request.body = expand(step["request"]["body"].as<std::string>(), vars);  // sent as it is
    } else if (!step["request"]["body"].isNull()) {
      std::string body;
      serializeJson(step["request"]["body"], body);
      request.body = expand(body, vars);
    }
    const HttpResponse response = rig.portal.handle(request);

    bool ok = response.status == step["response"]["status"].as<int>();
    std::string why = ok ? "" : "status " + std::to_string(response.status);
    for (JsonPairConst header : step["response"]["headers"].as<JsonObjectConst>()) {
      const std::string_view got = response.header(header.key().c_str());
      if (header.value().isNull() ? !got.empty()
                                  : !match_text(header.value().as<std::string_view>(), got, vars)) {
        ok = false;
        why += std::string(" header ") + header.key().c_str();  // the value may be a token
      }
    }
    if (!step["response"]["body"].isNull()) {
      const JsonDocument body = parse(response.body);
      std::string reason;
      if (!match_json(step["response"]["body"], body.as<JsonVariantConst>(), vars, reason,
                      "body")) {
        ok = false;
        why += " " + reason;
      }
    }
    ++g_checks;
    if (!ok) {
      ++g_failures;
      std::fprintf(stderr, "FAIL %s (%s):%s\n", label.c_str(),
                   step["note"].as<std::string>().c_str(), why.c_str());
    }
  }
  return steps;
}

void test_contract_fixtures(const std::string& folder) {
  std::vector<std::filesystem::path> files;
  std::error_code ec;
  for (const auto& entry : std::filesystem::directory_iterator(folder, ec)) {
    if (entry.path().extension() == ".json") {
      files.push_back(entry.path());
    }
  }
  std::sort(files.begin(), files.end());
  CHECK(!files.empty());
  int steps = 0;
  for (const auto& file : files) {
    steps += replay_fixture(file);
  }
  std::printf("test_portal: %zu contract fixtures, %d exchanges replayed\n", files.size(), steps);
}

}  // namespace

int main(int argc, char** argv) {
  test_auth();
  test_guard();
  test_note_check();
  test_service_guard_and_routing();
  test_service_session();
  test_service_rate_limit();
  test_service_notes();
  test_isolation();
  test_contract_fixtures(argc > 1 ? argv[1] : "test/fixtures/portal-api");
  std::printf("test_portal: %d checks, %d failures\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
