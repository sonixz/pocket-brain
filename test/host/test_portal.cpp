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
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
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
#include "pb/memory/habits.hpp"
#include "pb/note_path.hpp"
#include "pb/portal/auth.hpp"
#include "pb/portal/engine_indexer.hpp"
#include "pb/portal/guard.hpp"
#include "pb/portal/note_check.hpp"
#include "pb/portal/page_data.hpp"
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
  void note_removed(std::string_view path) override { removed.emplace_back(path); }
  std::vector<std::string> paths;
  std::vector<std::string> removed;
};

// The card in memory, with the remove the portal's delete needs.
class TestCard : public MemoryNoteStore, public NoteRemover {
 public:
  pb::memory::StoreStatus remove(std::string_view path) override {
    if (fail_writes) {
      return pb::memory::StoreStatus::IoError;
    }
    return files.erase(std::string(path)) == 1 ? pb::memory::StoreStatus::Ok
                                               : pb::memory::StoreStatus::NotFound;
  }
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
  TestCard card;
  PortalAuth auth{random, clock};
  PortalService portal;
  RecordingIndexer indexer;
  std::string token;  // of the open session
  std::string csrf;

  Rig() : portal(auth, card, card, config()) {
    portal.set_indexer(&indexer);
    portal.set_remover(&card);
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

// The portal's service is handed the right to feed the idle stop, and nothing else:
// no request can change how long the quiet time is (D-054).
static_assert(std::is_same_v<decltype(&PortalService::set_idle_stop),
                             void (PortalService::*)(ActivitySink*)>);
static_assert(!std::is_convertible_v<ActivitySink*, IdleStop*>);

// The server's quiet time as a setting kept on the reader (D-054).
void test_idle_stop_setting() {
  FakeClock clock;
  constexpr std::string_view::size_type npos = std::string_view::npos;

  // The choices: the default first, "never" among them, nothing shorter than the default.
  CHECK(kIdleStopDefaultMinutes == 15);
  CHECK(kIdleStopChoices.front() == kIdleStopDefaultMinutes);
  CHECK(idle_stop_ms(kIdleStopDefaultMinutes) == kSessionIdleMs);
  bool has_never = false;
  for (const std::uint16_t choice : kIdleStopChoices) {
    has_never = has_never || choice == kIdleStopNever;
    CHECK(choice == kIdleStopNever || choice >= kIdleStopDefaultMinutes);
    CHECK(idle_stop_minutes_or_default(choice) == choice);  // what the owner chose is kept
  }
  CHECK(has_never);
  // Anything else found in storage gives the default: 65566 is 30 once cut to 16 bits.
  for (const std::uint32_t unknown :
       {1U, 5U, 14U, 16U, 29U, 45U, 119U, 121U, 240U, 1440U, 65535U, 65536U, 65566U, 4294967295U}) {
    CHECK(idle_stop_minutes_or_default(unknown) == kIdleStopDefaultMinutes);
  }

  CHECK(idle_stop_label(15) == "15 min" && idle_stop_label(30) == "30 min");
  CHECK(idle_stop_label(60) == "1 h" && idle_stop_label(120) == "2 h");
  CHECK(idle_stop_label(kIdleStopNever).empty());

  // No automatic stop: never due, whatever the clock says.
  IdleStop never(clock, idle_stop_ms(kIdleStopNever));
  CHECK(!never.enabled() && !never.due());
  clock.now += 365ULL * 24 * 60 * 60 * 1000;
  CHECK(!never.due() && never.remaining_ms() == 0);

  // A change applies at once, and the quiet time already spent still counts.
  IdleStop idle(clock, idle_stop_ms(15));
  CHECK(idle.enabled() && idle.timeout_ms() == 900'000);
  clock.now += idle_stop_ms(15) - 1;
  CHECK(!idle.due());
  idle.set_timeout_ms(idle_stop_ms(30));
  CHECK(idle.timeout_ms() == 1'800'000 && idle.remaining_ms() == 900'001);
  clock.now += 900'000;
  CHECK(!idle.due());
  clock.now += 1;
  CHECK(idle.due());
  idle.set_timeout_ms(idle_stop_ms(kIdleStopNever));
  CHECK(!idle.enabled() && !idle.due());
  idle.set_timeout_ms(idle_stop_ms(15));  // a time again: the silence was long, so it is due
  CHECK(idle.due());
  idle.activity();
  CHECK(!idle.due() && idle.remaining_ms() == 900'000);

  // What an agent is told at initialize.
  const std::string told = idle_stop_instructions(15);
  CHECK(told.find("stops by itself after 15 minutes without an authenticated request") != npos);
  CHECK(told.find("the owner sets that time on the reader") != npos);
  CHECK(told.find("ask the owner to open Pocket Brain on the reader again") != npos);
  CHECK(idle_stop_instructions(120).find("after 120 minutes without") != npos);
  CHECK(idle_stop_instructions(1).find("after 1 minute without") != npos);
  const std::string open_ended = idle_stop_instructions(kIdleStopNever);
  CHECK(open_ended.find("minute") == npos);
  CHECK(open_ended.find("runs until the owner leaves the Pocket Brain screen") != npos);
  CHECK(open_ended.find("ask the owner to open Pocket Brain on the reader again") != npos);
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

  // With no automatic stop chosen (D-054) the server is never due, and the browser's
  // own 15 quiet minutes still end its session (D-042).
  IdleStop never(rig.clock, idle_stop_ms(kIdleStopNever));
  rig.portal.set_idle_stop(&never);
  CHECK(rig.sign_in());
  CHECK(rig.portal.handle(rig.browser("/portal/api/v1/notes/list", "{}")).status == 200);
  rig.clock.now += kSessionIdleMs;
  CHECK(!never.due());
  CHECK(rig.portal.handle(rig.browser("/portal/api/v1/notes/list", "{}")).status == 401);
  CHECK(never.timeout_ms() == 0);
  rig.portal.set_idle_stop(nullptr);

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

void expand_strings(JsonVariant node, const Vars& vars) {
  if (node.is<JsonObject>()) {
    for (JsonPair pair : node.as<JsonObject>()) {
      expand_strings(pair.value(), vars);
    }
  } else if (node.is<JsonArray>()) {
    for (JsonVariant item : node.as<JsonArray>()) {
      expand_strings(item, vars);
    }
  } else if (node.is<const char*>()) {
    node.set(expand(node.as<std::string>(), vars));
  }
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
  // Whatever the exchanges ask, the quiet time stays what the owner chose (checked at the end).
  IdleStop idle(rig.clock, idle_stop_ms(30));
  rig.portal.set_idle_stop(&idle);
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
      // Inside a JSON body a {{name}} is replaced within its string, so a value
      // with quotes or line ends (a note's text) is escaped as JSON requires.
      JsonDocument body;
      body.set(step["request"]["body"]);
      expand_strings(body.as<JsonVariant>(), vars);
      serializeJson(body, request.body);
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
  if (idle.timeout_ms() != idle_stop_ms(30)) {
    std::fprintf(stderr, "FAIL %s: an exchange changed the server's quiet time\n",
                 file.string().c_str());
    ++g_failures;
  }
  ++g_checks;
  return steps;
}

// ---- Loop 016: Pocket Habit for the page, delete, kept versions ---------------

constexpr const char* kApi = "/portal/api/v1/";

HttpResponse post(Rig& rig, std::string_view route, const std::string& body) {
  return rig.portal.handle(rig.browser(std::string(kApi) + std::string(route), body));
}

// A day note exactly as the reader writes it.
pb::memory::DayNote sample_day() {
  pb::memory::DayNote note;
  note.when = pb::memory::LocalStamp{2026, 12, 16, 21, 4};
  note.sleep_hours = 7;
  note.pain_place = 2;  // back
  note.pain = 3;
  note.priority = "deepwork";
  note.kept = 1;
  note.day_rating = 7;
  note.evening_done = true;
  note.set_value("deepwork", 110);
  note.set_value("alcohol", 7);
  note.sessions.push_back(pb::memory::Session{"deepwork", 9 * 60 + 10, 50, 3});
  note.sessions.push_back(pb::memory::Session{"deepwork", 14 * 60, 60, 2});
  return note;
}

void test_service_habits() {
  Rig rig;
  rig.portal.set_local_clock([] { return pb::memory::LocalStamp{2026, 12, 17, 9, 5}; });
  CHECK(rig.sign_in());
  const std::vector<pb::memory::HabitDef> habits = pb::memory::default_habits();
  const std::string day_path = "Areas/Habits/2026-12/2026-12-16-day.md";
  rig.card.files[day_path] = pb::memory::day_note_markdown(sample_day(), habits);
  rig.card.files["Areas/Habits/2026-12/2026-12-14-0742.md"] = kCheckIn;
  rig.card.files["Areas/Habits/2026-12/2026-12-14-1830-log.md"] = kHabitLog;
  rig.card.files["Areas/Habits/2026-12/2026-12-16-0700.md"] =
      "---\ntitle: Check-in 2026-12-16 07:00\ntype: checkin\ndate: 2026-12-16\ntime: \"07:00\"\n"
      "energy: 4\nrecovery: 5\nmood: 6\ntags: [checkin, habits]\n---\n# Check-in\n";
  rig.card.files["Projects/plan.md"] = "# Plan\n";

  // The history is the reader's own, row for row.
  {
    const HttpResponse response = post(rig, "habits/summary", R"({"days":7})");
    CHECK(response.status == 200);
    CHECK(response.header("Cache-Control") == "no-store");
    const JsonDocument doc = parse(response.body);
    const pb::memory::HabitHistory expected =
        pb::memory::build_history(rig.card, pb::memory::LocalStamp{2026, 12, 17, 0, 0}, 7, false);
    CHECK(str(doc["from"]) == "2026-12-11");
    CHECK(str(doc["to"]) == "2026-12-17");
    CHECK(doc["days"].size() == 7);
    CHECK(doc["habits"].size() == expected.habits.size());
    CHECK(str(doc["habits"][0]["key"]) == expected.habits[0].key);
    CHECK(str(doc["habits"][0]["unit"]) == "minutes");
    CHECK(str(doc["habits"][0]["kind"]) == "good");
    CHECK(doc["gauges"].size() == pb::memory::kGaugeCount);
    CHECK(str(doc["gauges"][0]) == "recovery");  // the order the reader asks them in
    CHECK(doc["notes_read"].as<std::size_t>() == expected.notes_read);
    bool same = true;
    for (std::size_t d = 0; d < expected.days.size(); ++d) {
      const pb::memory::DaySummary& day = expected.days[d];
      const JsonVariantConst row = doc["days"][d];
      same = same && row["checkins"].as<std::size_t>() == day.checkins;
      for (std::size_t h = 0; h < expected.habits.size(); ++h) {
        const JsonVariantConst value = row["habits"][expected.habits[h].key];
        same = same && (day.habits[h] ? value.as<int>() == *day.habits[h] : value.isNull());
        const JsonVariantConst sessions = row["sessions"][expected.habits[h].key];
        same = same && (day.sessions[h] > 0 ? sessions["count"].as<int>() == day.sessions[h]
                                            : sessions.isNull());
      }
      for (std::size_t g = 0; g < pb::memory::kGaugeCount; ++g) {
        const JsonVariantConst value = row[pb::memory::kGaugeKeys[g]];
        same = same && (day.gauges[g].has_value() ? !value.isNull() : value.isNull());
      }
      same = same && (day.readiness ? row["readiness"].as<int>() == *day.readiness
                                    : row["readiness"].isNull());
      same = same && (day.sleep_hours ? row["sleep_hours"].as<int>() == *day.sleep_hours
                                      : row["sleep_hours"].isNull());
      same = same && (day.day_rating ? row["day_rating"].as<int>() == *day.day_rating
                                     : row["day_rating"].isNull());
    }
    CHECK(same);
    const JsonVariantConst sixteenth = doc["days"][5];
    CHECK(str(sixteenth["date"]) == "2026-12-16");
    CHECK(sixteenth["habits"]["deepwork"].as<int>() == 110);
    CHECK(sixteenth["habits"]["alcohol"].as<int>() == 7);
    CHECK(sixteenth["sessions"]["deepwork"]["count"].as<int>() == 2);
    CHECK(sixteenth["sessions"]["deepwork"]["satisfying"].as<int>() == 1);
    CHECK(str(sixteenth["pain_place"]) == "back");
    CHECK(sixteenth["priority_kept"].as<int>() == 1);
    CHECK(sixteenth["checkins"].as<int>() == 1);
    CHECK(sixteenth["energy"].as<double>() == 4.0);
    const JsonVariantConst fourteenth = doc["days"][3];
    CHECK(fourteenth["habits"]["exercise"].as<int>() == 30);
    CHECK(fourteenth["habits"]["alcohol"].as<int>() == 1);
  }
  // "until" moves the window; without a clock it is required.
  {
    const JsonDocument doc =
        parse(post(rig, "habits/summary", R"({"days":2,"until":"2026-12-14"})").body);
    CHECK(str(doc["from"]) == "2026-12-13");
    CHECK(doc["days"][1]["habits"]["exercise"].as<int>() == 30);
    CHECK(post(rig, "habits/summary", "{}").status == 200);  // 30 days by default
    CHECK(parse(post(rig, "habits/summary", "{}").body)["days"].size() == 30);
    CHECK(post(rig, "habits/summary", R"({"days":0})").status == 400);
    CHECK(post(rig, "habits/summary", R"({"days":91})").status == 400);
    CHECK(post(rig, "habits/summary", R"({"days":"7"})").status == 400);
    CHECK(post(rig, "habits/summary", R"({"until":"yesterday"})").status == 400);
    CHECK(post(rig, "habits/summary", R"({"until":20261214})").status == 400);
    CHECK(post(rig, "habits/summary", "[]").status == 400);
    Rig no_clock;
    CHECK(no_clock.sign_in());
    const HttpResponse refused = post(no_clock, "habits/summary", "{}");
    CHECK(refused.status == 409);
    CHECK(str(parse(refused.body)["error"]) == "clock_not_set");
    CHECK(post(no_clock, "habits/summary", R"({"until":"2026-12-17"})").status == 200);
  }

  // One day: its notes, and the day note as fields.
  std::string revision;
  {
    const HttpResponse response = post(rig, "habits/day", R"({"date":"2026-12-16"})");
    CHECK(response.status == 200);
    const JsonDocument doc = parse(response.body);
    CHECK(str(doc["path"]) == day_path);
    CHECK(doc["habits"].size() == habits.size());
    CHECK(doc["entries"].size() == 2);
    CHECK(str(doc["entries"][0]["kind"]) == "habit-checkin");
    CHECK(str(doc["entries"][0]["time"]) == "07:00");
    CHECK(doc["entries"][0]["values"]["energy"].as<int>() == 4);
    CHECK(doc["entries"][0]["ok"].as<bool>());
    CHECK(str(doc["entries"][1]["kind"]) == "habit-day");
    CHECK(str(doc["entries"][1]["path"]) == day_path);
    revision = str(doc["day_note"]["revision"]);
    CHECK(revision == note_revision(rig.card.files[day_path]));
    CHECK(doc["day_note"]["readable"].as<bool>());
    const JsonVariantConst fields = doc["day_note"]["fields"];
    CHECK(str(fields["time"]) == "21:04");
    CHECK(fields["values"]["deepwork"].as<int>() == 110);
    CHECK(fields["values"]["alcohol"].as<int>() == 7);
    CHECK(fields["sleep_hours"].as<int>() == 7);
    CHECK(str(fields["pain_place"]) == "back");
    CHECK(fields["pain"].as<int>() == 3);
    CHECK(str(fields["priority"]) == "deepwork");
    CHECK(fields["kept"].as<int>() == 1);
    CHECK(fields["day"].as<int>() == 7);
    CHECK(fields["evening"].as<bool>());
    CHECK(fields["sessions"].size() == 2);
    CHECK(str(fields["sessions"][0]["start"]) == "09:10");
    CHECK(fields["sessions"][0]["minutes"].as<int>() == 50);
    CHECK(!fields["running"].as<bool>());

    const JsonDocument other = parse(post(rig, "habits/day", R"({"date":"2026-12-14"})").body);
    CHECK(other["day_note"].isNull());
    CHECK(other["entries"].size() == 2);
    CHECK(str(other["entries"][1]["kind"]) == "habit-log");
    CHECK(str(other["entries"][1]["source"]) == "Claude");
    CHECK(other["entries"][1]["values"]["alcohol"].as<int>() == 1);
    CHECK(!other["entries"][1]["journal"].as<bool>());
    const JsonDocument empty = parse(post(rig, "habits/day", R"({"date":"2026-12-01"})").body);
    CHECK(empty["entries"].size() == 0);
    CHECK(empty["day_note"].isNull());
    CHECK(post(rig, "habits/day", "{}").status == 400);
    CHECK(post(rig, "habits/day", R"({"date":"2026-13-40"})").status == 400);
  }
  // A note the parsers refuse is listed, marked, and not counted.
  {
    rig.card.files["Areas/Habits/2026-12/2026-12-15-day.md"] = "# not a day note\n";
    const JsonDocument doc = parse(post(rig, "habits/day", R"({"date":"2026-12-15"})").body);
    CHECK(doc["entries"].size() == 1);
    CHECK(!doc["entries"][0]["ok"].as<bool>());
    CHECK(!str(doc["entries"][0]["message"]).empty());
    CHECK(!doc["day_note"]["readable"].as<bool>());
    CHECK(str(doc["day_note"]["revision"]) ==
          note_revision(rig.card.files["Areas/Habits/2026-12/2026-12-15-day.md"]));
    // The form cannot rewrite what it could not read.
    const HttpResponse refused =
        post(rig, "habits/day/render",
             R"({"date":"2026-12-15","base_revision":")" + str(doc["day_note"]["revision"]) +
                 R"(","fields":{"values":{}}})");
    CHECK(refused.status == 422);
    rig.card.files.erase("Areas/Habits/2026-12/2026-12-15-day.md");
  }

  // Correcting the day through the form: the reader writes the text, nothing is saved yet.
  const std::string before = rig.card.files[day_path];
  const std::string corrected_fields =
      R"("fields":{"values":{"deepwork":110,"alcohol":0,"reading":20},"sleep_hours":7,)"
      R"("pain_place":"back","pain":3,"priority":"deepwork","kept":2,"day":8,"evening":true}})";
  std::string content;
  {
    const HttpResponse response =
        post(rig, "habits/day/render",
             R"({"date":"2026-12-16","base_revision":")" + revision + R"(",)" + corrected_fields);
    CHECK(response.status == 200);
    const JsonDocument doc = parse(response.body);
    CHECK(str(doc["path"]) == day_path);
    CHECK(str(doc["kind"]) == "habit-day");
    CHECK(doc["exists"].as<bool>());
    CHECK(!doc["same"].as<bool>());
    content = str(doc["content"]);
    CHECK(str(doc["revision"]) == note_revision(content));
    CHECK(rig.card.files[day_path] == before);  // render writes nothing
    CHECK(rig.card.replaced == 0);
    const std::optional<pb::memory::DayNote> parsed = pb::memory::parse_day_note(content);
    CHECK(parsed.has_value());
    CHECK(parsed && parsed->value("alcohol") != nullptr && *parsed->value("alcohol") == 0);
    CHECK(parsed && parsed->value("reading") != nullptr && *parsed->value("reading") == 20);
    CHECK(parsed && parsed->value("deepwork") != nullptr && *parsed->value("deepwork") == 110);
    CHECK(parsed && parsed->kept == 2 && parsed->day_rating == 8);
    CHECK(parsed && parsed->sessions.size() == 2);                        // carried over
    CHECK(parsed && parsed->when.hour == 9 && parsed->when.minute == 5);  // the reader's clock
    CHECK(parsed && parsed->values.size() == 3 && parsed->values[0].first == "deepwork" &&
          parsed->values[2].first == "reading");
    // The text is exactly what the reader's own writer gives for these fields.
    CHECK(parsed && content == pb::memory::day_note_markdown(*parsed, habits));
  }
  // Rendering the unchanged fields at the note's own time gives the note back.
  {
    Rig still;
    still.portal.set_local_clock([] { return pb::memory::LocalStamp{2026, 12, 16, 21, 4}; });
    CHECK(still.sign_in());
    still.card.files[day_path] = before;
    const JsonDocument doc =
        parse(post(still, "habits/day/render",
                   R"({"date":"2026-12-16","base_revision":")" + revision +
                       R"(","fields":{"values":{"deepwork":110,"alcohol":7},"sleep_hours":7,)"
                       R"("pain_place":"back","pain":3,"priority":"deepwork","kept":1,"day":7,)"
                       R"("evening":true}})")
                  .body);
    CHECK(doc["same"].as<bool>());
    CHECK(str(doc["content"]) == before);
  }
  // Refusals of the form: a stale note, values out of range, wrong shapes.
  {
    const std::string head = R"({"date":"2026-12-16","base_revision":")" + revision + R"(",)";
    const HttpResponse stale = post(rig, "habits/day/render",
                                    R"({"date":"2026-12-16","base_revision":")" +
                                        std::string(64, 'a') + R"(",)" + corrected_fields);
    CHECK(stale.status == 409);
    CHECK(str(parse(stale.body)["error"]) == "revision_mismatch");
    CHECK(str(parse(stale.body)["current_revision"]) == revision);
    CHECK(post(rig, "habits/day/render", R"({"date":"2026-12-16",)" + corrected_fields).status ==
          409);  // no revision given while a note exists
    CHECK(post(rig, "habits/day/render",
               R"({"date":"2026-12-20","base_revision":")" + revision + R"(",)" + corrected_fields)
              .status == 409);  // a revision given while there is no note
    const auto refused = [&](const std::string& fields) {
      const HttpResponse response = post(rig, "habits/day/render", head + fields + "}");
      return response.status == 422 ? str(parse(response.body)["code"]) : std::string("?");
    };
    CHECK(refused(R"("fields":{"values":{"family":2}})") == "bad_habit_note");     // yes or no
    CHECK(refused(R"("fields":{"values":{"alcohol":100}})") == "bad_habit_note");  // a count
    CHECK(refused(R"("fields":{"values":{"deepwork":1441}})") == "bad_habit_note");
    CHECK(refused(R"("fields":{"values":{"deepwork":-1}})") == "bad_habit_note");
    CHECK(refused(R"("fields":{"values":{"Bad Key":1}})") == "bad_habit_note");
    CHECK(refused(R"("fields":{"values":{},"sleep_hours":12})") == "bad_habit_note");
    CHECK(refused(R"("fields":{"values":{},"pain":11})") == "bad_habit_note");
    CHECK(refused(R"("fields":{"values":{},"pain_place":"elbow"})") == "bad_habit_note");
    CHECK(refused(R"("fields":{"values":{},"priority":"Not A Key"})") == "bad_habit_note");
    CHECK(
        post(rig, "habits/day/render", head + R"("fields":{"values":{"deepwork":"x"}}})").status ==
        400);
    CHECK(post(rig, "habits/day/render", head + R"("fields":{"values":[]}})").status == 400);
    CHECK(post(rig, "habits/day/render", head + R"("fields":{"sleep_hours":"7"}})").status == 400);
    CHECK(post(rig, "habits/day/render", head + R"("fields":7})").status == 400);
    CHECK(post(rig, "habits/day/render", R"({"date":"2026-12-16","base_revision":"x","fields":{}})")
              .status == 400);
    CHECK(post(rig, "habits/day/render", R"({"fields":{}})").status == 400);
    CHECK(rig.card.files[day_path] == before);
  }
  // Answers left out are removed; values left out too.
  {
    const JsonDocument doc =
        parse(post(rig, "habits/day/render",
                   R"({"date":"2026-12-16","base_revision":")" + revision +
                       R"(","fields":{"values":{"alcohol":1},"evening":false}})")
                  .body);
    const std::optional<pb::memory::DayNote> parsed =
        pb::memory::parse_day_note(str(doc["content"]));
    CHECK(parsed.has_value());
    CHECK(parsed && parsed->values.size() == 1 && !parsed->sleep_hours && !parsed->pain_place &&
          !parsed->pain && !parsed->kept && !parsed->day_rating && parsed->priority.empty() &&
          !parsed->evening_done);
    CHECK(parsed && parsed->sessions.size() == 2);
  }
  // A day with no day note yet: the form creates one.
  {
    const HttpResponse response =
        post(rig, "habits/day/render",
             R"({"date":"2026-12-13","fields":{"values":{"exercise":45},"sleep_hours":8}})");
    CHECK(response.status == 200);
    const JsonDocument doc = parse(response.body);
    CHECK(!doc["exists"].as<bool>());
    CHECK(str(doc["path"]) == "Areas/Habits/2026-12/2026-12-13-day.md");
    CHECK(pb::memory::parse_day_note(str(doc["content"])).has_value());
  }

  // The save is the ordinary checked write: revision, kept version, index.
  {
    JsonDocument body;
    body["path"] = day_path;
    body["content"] = content;
    body["base_revision"] = revision;
    std::string json;
    serializeJson(body, json);
    const HttpResponse saved = post(rig, "notes/write", json);
    CHECK(saved.status == 200);
    const JsonDocument doc = parse(saved.body);
    CHECK(str(doc["kind"]) == "habit-day");
    CHECK(doc["previous_kept"].as<bool>());
    CHECK(rig.card.files[day_path] == content);
    CHECK(rig.card.files[".pocketbrain/history/Areas/Habits/2026-12/2026-12-16-day." +
                         revision.substr(0, 12) + ".md"] == before);
    const JsonDocument after = parse(post(rig, "habits/summary", R"({"days":2})").body);
    CHECK(after["days"][0]["habits"]["alcohol"].as<int>() == 0);
    CHECK(after["days"][0]["habits"]["reading"].as<int>() == 20);
    CHECK(after["days"][0]["priority_kept"].as<int>() == 2);
    // The form shown before this save can no longer render over it.
    CHECK(post(rig, "habits/day/render",
               R"({"date":"2026-12-16","base_revision":")" + revision + R"(",)" + corrected_fields)
              .status == 409);
  }
}

void test_service_delete_and_history() {
  Rig rig;
  CHECK(rig.sign_in());
  rig.card.files["Projects/plan.md"] = "# Plan\nv1\n";
  rig.card.files["Inbox/idea.md"] = "An idea.\n";
  const std::string v1 = note_revision("# Plan\nv1\n");
  const std::string idea = note_revision("An idea.\n");

  // The session says what this reader can do.
  {
    const HttpResponse status = rig.portal.handle(rig.browser("/portal/api/v1/session", ""));
    HttpRequest get = Rig::request("GET", "/portal/api/v1/session");
    get.headers.emplace_back("cookie", std::string(kSessionCookie) + "=" + rig.token);
    const JsonDocument doc = parse(rig.portal.handle(get).body);
    std::string features;
    for (JsonVariantConst feature : doc["features"].as<JsonArrayConst>()) {
      features += feature.as<std::string>() + " ";
    }
    CHECK(features == "notes import habits history delete ");
    CHECK(status.status == 405);  // the status is a GET
  }

  // Nothing is kept yet.
  {
    const JsonDocument doc = parse(post(rig, "history/list", "{}").body);
    CHECK(doc["total"].as<int>() == 0);
    CHECK(!doc["truncated"].as<bool>());
    CHECK(doc["versions"].size() == 0);
  }
  // A replace keeps the replaced version, and the list shows it.
  CHECK(post(rig, "notes/write",
             R"({"path":"Projects/plan.md","content":"# Plan\nv2\n","base_revision":")" + v1 +
                 R"("})")
            .status == 200);
  const std::string v2 = note_revision("# Plan\nv2\n");
  const std::string kept_id = "replaced/Projects/plan." + v1.substr(0, 12) + ".md";
  {
    const JsonDocument doc = parse(post(rig, "history/list", "{}").body);
    CHECK(doc["total"].as<int>() == 1);
    CHECK(str(doc["versions"][0]["id"]) == kept_id);
    CHECK(str(doc["versions"][0]["origin"]) == "replaced");
    CHECK(str(doc["versions"][0]["path"]) == "Projects/plan.md");
    CHECK(str(doc["versions"][0]["revision_prefix"]) == v1.substr(0, 12));
    CHECK(doc["versions"][0]["size"].as<int>() == 10);
  }

  // Delete: only the revision that was read, and never without a copy.
  {
    const HttpResponse stale =
        post(rig, "notes/delete", R"({"path":"Projects/plan.md","base_revision":")" + v1 + R"("})");
    CHECK(stale.status == 409);
    CHECK(str(parse(stale.body)["error"]) == "revision_mismatch");
    CHECK(str(parse(stale.body)["current_revision"]) == v2);
    CHECK(post(rig, "notes/delete", R"({"path":"Projects/plan.md"})").status == 400);
    CHECK(
        post(rig, "notes/delete", R"({"path":"Projects/plan.md","base_revision":"abc"})").status ==
        400);
    CHECK(post(rig, "notes/delete", R"({"path":"../secret.md","base_revision":")" + v2 + R"("})")
              .status == 400);
    CHECK(
        post(rig, "notes/delete", R"({"path":"Projects/none.md","base_revision":")" + v2 + R"("})")
            .status == 404);
    CHECK(rig.card.files.count("Projects/plan.md") == 1);

    rig.card.fail_writes = true;  // the copy cannot be made: the note stays
    const HttpResponse failed =
        post(rig, "notes/delete", R"({"path":"Projects/plan.md","base_revision":")" + v2 + R"("})");
    CHECK(failed.status == 500);
    CHECK(rig.card.files.count("Projects/plan.md") == 1);
    rig.card.fail_writes = false;

    const HttpResponse done =
        post(rig, "notes/delete", R"({"path":"Projects/plan.md","base_revision":")" + v2 + R"("})");
    CHECK(done.status == 200);
    const JsonDocument doc = parse(done.body);
    CHECK(doc["deleted"].as<bool>());
    CHECK(!doc["already"].as<bool>());
    CHECK(str(doc["kept_as"]) == "deleted/Projects/plan." + v2.substr(0, 12) + ".md");
    CHECK(rig.card.files.count("Projects/plan.md") == 0);
    CHECK(rig.card.files[".pocketbrain/trash/Projects/plan." + v2.substr(0, 12) + ".md"] ==
          "# Plan\nv2\n");
    CHECK(rig.indexer.removed.size() == 1 && rig.indexer.removed[0] == "Projects/plan.md");
    // The same request again, after a lost answer.
    const HttpResponse again =
        post(rig, "notes/delete", R"({"path":"Projects/plan.md","base_revision":")" + v2 + R"("})");
    CHECK(again.status == 200);
    CHECK(parse(again.body)["already"].as<bool>());
    CHECK(rig.indexer.removed.size() == 1);
    // Gone from the notebook.
    const JsonDocument list = parse(post(rig, "notes/list", "{}").body);
    CHECK(list["total"].as<int>() == 1);
    CHECK(post(rig, "notes/read", R"({"path":"Projects/plan.md"})").status == 404);
  }

  // Both kept versions are listed; one note's alone when asked.
  const std::string trashed_id = "deleted/Projects/plan." + v2.substr(0, 12) + ".md";
  {
    CHECK(post(rig, "notes/delete", R"({"path":"Inbox/idea.md","base_revision":")" + idea + R"("})")
              .status == 200);
    const JsonDocument all = parse(post(rig, "history/list", "{}").body);
    CHECK(all["total"].as<int>() == 3);
    CHECK(str(all["versions"][0]["origin"]) == "deleted");  // sorted by id
    const JsonDocument one =
        parse(post(rig, "history/list", R"({"path":"Projects/plan.md"})").body);
    CHECK(one["total"].as<int>() == 2);
    CHECK(str(one["versions"][0]["id"]) == trashed_id);
    CHECK(str(one["versions"][1]["id"]) == kept_id);
    CHECK(post(rig, "history/list", R"({"path":"../x.md"})").status == 400);
    CHECK(post(rig, "history/list", R"({"path":7})").status == 400);
    // A file that is not a kept version is not listed.
    rig.card.files[".pocketbrain/history/Projects/stray.md"] = "x";
    rig.card.files[".pocketbrain/history/readme.txt"] = "x";
    CHECK(parse(post(rig, "history/list", "{}").body)["total"].as<int>() == 3);
  }
  // Reading one, and only one of these.
  {
    const HttpResponse response = post(rig, "history/read", R"({"id":")" + kept_id + R"("})");
    CHECK(response.status == 200);
    const JsonDocument doc = parse(response.body);
    CHECK(str(doc["path"]) == "Projects/plan.md");
    CHECK(str(doc["origin"]) == "replaced");
    CHECK(str(doc["content"]) == "# Plan\nv1\n");
    CHECK(str(doc["revision"]) == v1);
    CHECK(doc["intact"].as<bool>());
    CHECK(str(parse(
              post(rig, "history/read", R"({"id":")" + trashed_id + R"("})").body)["content"]) ==
          "# Plan\nv2\n");
    for (const char* bad :
         {"replaced/../../Projects/plan.aaaaaaaaaaaa.md", "replaced/Projects/plan.md",
          "other/Projects/plan.aaaaaaaaaaaa.md", "Projects/plan.aaaaaaaaaaaa.md",
          "replaced/.pocketbrain/x.aaaaaaaaaaaa.md", "replaced//etc/passwd", "",
          "replaced/Projects/plan.AAAAAAAAAAAA.md", "deleted/Outside/plan.aaaaaaaaaaaa.md"}) {
      JsonDocument body;
      body["id"] = bad;
      std::string json;
      serializeJson(body, json);
      const HttpResponse refused = post(rig, "history/read", json);
      CHECK(refused.status == 400);
      CHECK(str(parse(refused.body)["error"]) == "bad_id");
    }
    CHECK(post(rig, "history/read", R"({"id":"replaced/Projects/none.aaaaaaaaaaaa.md"})").status ==
          404);
    CHECK(post(rig, "history/read", "{}").status == 400);
    // A kept file changed by hand no longer is the version its name says.
    rig.card.files[".pocketbrain/history/Projects/plan." + v1.substr(0, 12) + ".md"] = "edited\n";
    CHECK(!parse(post(rig, "history/read", R"({"id":")" + kept_id + R"("})").body)["intact"]
               .as<bool>());
  }
  // Restoring is an ordinary write of what was read; it never erases a kept version.
  {
    const HttpResponse restored =
        post(rig, "notes/write", R"({"path":"Projects/plan.md","content":"# Plan\nv2\n"})");
    CHECK(restored.status == 200);
    CHECK(parse(restored.body)["created"].as<bool>());
    CHECK(rig.card.files["Projects/plan.md"] == "# Plan\nv2\n");
    CHECK(parse(post(rig, "history/list", "{}").body)["total"].as<int>() == 3);
  }
  // A reader without a remove: delete is refused, and the session does not offer it.
  {
    Rig plain;
    plain.portal.set_remover(nullptr);
    CHECK(plain.sign_in());
    plain.card.files["Inbox/a.md"] = "a\n";
    const HttpResponse refused =
        post(plain, "notes/delete",
             R"({"path":"Inbox/a.md","base_revision":")" + note_revision("a\n") + R"("})");
    CHECK(refused.status == 501);
    CHECK(str(parse(refused.body)["error"]) == "not_supported");
    CHECK(plain.card.files.count("Inbox/a.md") == 1);
    HttpRequest get = Rig::request("GET", "/portal/api/v1/session");
    get.headers.emplace_back("cookie", std::string(kSessionCookie) + "=" + plain.token);
    CHECK(parse(plain.portal.handle(get).body)["features"].size() == 4);
  }
}

// Every route added in Loop 016 sits behind the same door as the others.
void test_new_routes_are_guarded() {
  Rig rig;
  rig.card.files["Inbox/a.md"] = "a\n";
  const std::vector<std::string> routes = {"notes/delete",      "habits/summary", "habits/day",
                                           "habits/day/render", "history/list",   "history/read"};
  for (const std::string& route : routes) {
    const std::string path = std::string(kApi) + route;
    // Signed out.
    CHECK(rig.portal.handle(Rig::request("POST", path, "{}")).status == 401);
    // A GET, and a body that is not declared as JSON.
    CHECK(rig.portal.handle(Rig::request("GET", path)).status == 405);
    HttpRequest form = Rig::request("POST", path, "{}");
    form.headers.clear();
    form.headers.emplace_back("host", kHost);
    form.headers.emplace_back("content-type", "text/plain");
    CHECK(rig.portal.handle(form).status == 415);
  }
  CHECK(rig.sign_in());
  for (const std::string& route : routes) {
    const std::string path = std::string(kApi) + route;
    // Another site, with the owner's cookie.
    HttpRequest foreign = rig.browser(path, "{}");
    for (auto& header : foreign.headers) {
      if (header.first == "origin") {
        header.second = "https://evil.example";
      } else if (header.first == "sec-fetch-site") {
        header.second = "cross-site";
      }
    }
    CHECK(rig.portal.handle(foreign).status == 403);
    // The cookie without the CSRF token.
    HttpRequest no_csrf = rig.browser(path, "{}");
    no_csrf.headers.erase(std::remove_if(no_csrf.headers.begin(), no_csrf.headers.end(),
                                         [](const auto& h) { return h.first == "x-pb-csrf"; }),
                          no_csrf.headers.end());
    CHECK(rig.portal.handle(no_csrf).status == 403);
    // An agent token is not a portal session.
    HttpRequest agent = Rig::request("POST", path, "{}");
    agent.headers.emplace_back("authorization", "Bearer pbt_agent-token-of-the-mcp-door");
    CHECK(rig.portal.handle(agent).status == 401);
    // A name that is not the reader's.
    HttpRequest rebound = rig.browser(path, "{}");
    for (auto& header : rebound.headers) {
      if (header.first == "host") {
        header.second = "evil.example:8765";
      }
    }
    CHECK(rig.portal.handle(rebound).status == 421);
  }
  CHECK(rig.card.files.size() == 1);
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

// The exchange format's path table (test/fixtures/exchange/paths.json) is what
// the page and the reference tool are tested against; the reader's own rule,
// pb::validate_note_path, has to agree with every line of it.
void test_exchange_paths(const std::string& folder) {
  std::ifstream in(folder + "/paths.json", std::ios::binary);
  CHECK(in.good());
  std::stringstream buffer;
  buffer << in.rdbuf();
  JsonDocument doc;
  CHECK(!deserializeJson(doc, buffer.str()));
  int paths = 0;
  for (JsonVariantConst line : doc["paths"].as<JsonArrayConst>()) {
    const std::string path = line["path"].as<std::string>();
    const bool accepted = pb::validate_note_path(path).ok();
    if (accepted != line["ok"].as<bool>()) {
      std::printf("paths.json: \"%s\" is %s by the reader\n", path.c_str(),
                  accepted ? "accepted" : "refused");
    }
    CHECK(accepted == line["ok"].as<bool>());
    ++paths;
  }
  CHECK(paths >= 30);
  std::printf("test_portal: %d paths of the exchange format checked against the reader's rule\n",
              paths);
}

// ---- Loop 022: what the firmware carries --------------------------------------

std::string search_answers(pb::memory::MemoryEngine& engine, const std::string& query) {
  std::string out;
  for (const pb::memory::SearchResult& result : engine.search(query, 10)) {
    out += result.path + "|" + result.title + ";";
  }
  return out;
}

// The page the firmware carries is the page of the repository: same size, same
// SHA-256 once unpacked (tools/pbportal/embed_page.py proves the unpacking), and the
// policy made from the two embedded hashes is the one made from the page's text.
void test_embedded_page(const std::string& page_path) {
  std::ifstream in(page_path, std::ios::binary);
  std::stringstream text;
  text << in.rdbuf();
  const std::string html = text.str();
  CHECK(!html.empty());
  if (html.empty()) {
    std::fprintf(stderr, "cannot read the portal page %s\n", page_path.c_str());
    return;
  }
  const EmbeddedPage& embedded = kEmbeddedPage;
  CHECK(embedded.page_size == html.size());
  CHECK(pb::mcp::to_hex(pb::mcp::Sha256::hash(html)) == embedded.page_sha256);
  CHECK(embedded.gzip_size > 18 && embedded.gzip_size < 64 * 1024);  // the budget of section 4.1
  CHECK(embedded.gzip[0] == 0x1f && embedded.gzip[1] == 0x8b && embedded.gzip[2] == 8);
  // A gzip file ends with the unpacked size, little-endian, modulo 2^32.
  const unsigned char* tail = embedded.gzip + embedded.gzip_size - 4;
  const std::size_t stated =
      static_cast<std::size_t>(tail[0]) | (static_cast<std::size_t>(tail[1]) << 8U) |
      (static_cast<std::size_t>(tail[2]) << 16U) | (static_cast<std::size_t>(tail[3]) << 24U);
  CHECK(stated == html.size());

  const PortalPage from_text = page_from_html(html);
  const PortalPage from_firmware = page_from_embedded(embedded);
  CHECK(from_firmware.gzip && !from_text.gzip);
  CHECK(from_firmware.csp == from_text.csp);
  CHECK(from_firmware.csp.find(std::string("script-src 'sha256-") + embedded.script_hash + "'") !=
        std::string::npos);
  CHECK(from_firmware.csp.find(std::string("style-src 'sha256-") + embedded.style_hash + "'") !=
        std::string::npos);
  CHECK(from_firmware.csp.find("'none'; script-src") != std::string::npos);
  CHECK(from_firmware.body.size() == embedded.gzip_size);
  CHECK(from_firmware.body ==
        std::string(reinterpret_cast<const char*>(embedded.gzip), embedded.gzip_size));

  // Served: the same bytes, declared gzip, under that policy, never cached.
  Rig rig;
  rig.portal.set_page(page_from_embedded(embedded));
  const HttpResponse served = rig.portal.handle(Rig::request("GET", "/portal"));
  CHECK(served.status == 200 && served.header("Content-Encoding") == "gzip");
  CHECK(served.header("Content-Type") == "text/html; charset=utf-8");
  CHECK(served.header("Content-Security-Policy") == from_text.csp);
  CHECK(served.header("Cache-Control") == "no-store");
  CHECK(served.body == from_firmware.body);
}

// On the reader the search index follows the portal one note at a time
// (EngineIndexer). After each write, restore and delete made through the portal's
// routes, an agent's search must answer what a full rebuild of the card answers.
void test_index_follows_the_portal() {
  Rig rig;
  rig.card.files["Projects/plan.md"] = "---\ntitle: Plan\n---\nShip the walrus feature.\n";
  rig.card.files["Areas/health.md"] = "# Health\nDrink water.\n";
  pb::memory::MemoryEngine engine(rig.card, rig.random);
  engine.rebuild();
  EngineIndexer indexer(engine);
  rig.portal.set_indexer(&indexer);
  CHECK(rig.sign_in());

  const std::vector<std::string> queries = {"walrus", "water", "narwhal", "plan", "heron", "fresh"};
  const auto same_as_a_rebuild = [&] {
    pb::memory::MemoryEngine fresh(rig.card, rig.random);
    fresh.rebuild();
    bool same = engine.stats().notes == fresh.stats().notes;
    for (const std::string& query : queries) {
      same = same && search_answers(engine, query) == search_answers(fresh, query);
    }
    return same;
  };
  const auto write = [&](const std::string& path, const std::string& content,
                         const std::string& base) {
    JsonDocument body;
    body["path"] = path;
    body["content"] = content;
    if (!base.empty()) {
      body["base_revision"] = base;
    }
    std::string payload;
    serializeJson(body, payload);
    return post(rig, "notes/write", payload);
  };
  CHECK(same_as_a_rebuild());

  // A new note is found at once.
  const std::string fresh_text = "---\ntitle: Fresh\n---\nA heron by the river.\n";
  CHECK(write("Inbox/fresh.md", fresh_text, "").status == 200);
  CHECK(search_answers(engine, "heron") == "Inbox/fresh.md|Fresh;");
  CHECK(same_as_a_rebuild());

  // A replaced note: the old words are gone, the new ones are found.
  const std::string plan_v1 = rig.card.files["Projects/plan.md"];
  const std::string plan_v2 = "---\ntitle: Plan\n---\nShip the narwhal feature.\n";
  CHECK(write("Projects/plan.md", plan_v2, note_revision(plan_v1)).status == 200);
  CHECK(engine.search("walrus", 5).empty());
  CHECK(search_answers(engine, "narwhal") == "Projects/plan.md|Plan;");
  CHECK(same_as_a_rebuild());

  // A refused write changes neither the card nor the index.
  CHECK(write("Projects/plan.md", "walrus again\n", note_revision("stale")).status == 409);
  CHECK(engine.search("walrus", 5).empty());
  CHECK(same_as_a_rebuild());

  // The kept version is not a note of the notebook: it is never searchable.
  CHECK(engine.stats().notes == 3);

  // The version kept by the replace comes back, as the page does it: read the kept
  // version, write it over the note. The index follows.
  const JsonDocument history =
      parse(post(rig, "history/list", R"({"path":"Projects/plan.md"})").body);
  const std::string version = str(history["versions"][0]["id"]);
  CHECK(!version.empty());
  const JsonDocument kept = parse(post(rig, "history/read", R"({"id":")" + version + R"("})").body);
  CHECK(str(kept["content"]) == plan_v1);
  CHECK(write("Projects/plan.md", str(kept["content"]), note_revision(plan_v2)).status == 200);
  CHECK(rig.card.files["Projects/plan.md"] == plan_v1);
  CHECK(search_answers(engine, "walrus") == "Projects/plan.md|Plan;");
  CHECK(engine.search("narwhal", 5).empty());
  CHECK(same_as_a_rebuild());

  // A deleted note leaves the index; its copy in the trash is not searchable.
  CHECK(post(rig, "notes/delete",
             R"({"path":"Areas/health.md","base_revision":")" +
                 note_revision("# Health\nDrink water.\n") + R"("})")
            .status == 200);
  CHECK(rig.card.files.count("Areas/health.md") == 0);
  CHECK(engine.search("water", 5).empty());
  CHECK(engine.stats().notes == 2);
  CHECK(same_as_a_rebuild());
}

int main(int argc, char** argv) {
  test_auth();
  test_idle_stop_setting();
  test_guard();
  test_note_check();
  test_service_guard_and_routing();
  test_service_session();
  test_service_rate_limit();
  test_service_notes();
  test_isolation();
  test_service_habits();
  test_service_delete_and_history();
  test_new_routes_are_guarded();
  test_contract_fixtures(argc > 1 ? argv[1] : "test/fixtures/portal-api");
  test_exchange_paths(argc > 2 ? argv[2] : "test/fixtures/exchange");
  test_embedded_page(argc > 3 ? argv[3] : "lib/pb_portal/web/portal.html");
  test_index_follows_the_portal();
  std::printf("test_portal: %d checks, %d failures\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
