// SPDX-License-Identifier: GPL-3.0-or-later
#include "PocketBrainService.h"

#include <ESPmDNS.h>
#include <HalClock.h>
#include <Logging.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <esp_https_server.h>
#include <esp_random.h>
#include <lwip/sockets.h>

#include <ctime>
#include <optional>

#include <pb/mcp/http.hpp>
#include <pb/mcp/notebook_tools.hpp>
#include <pb/mcp/rate_limit.hpp>
#include <pb/mcp/server.hpp>
#include <pb/memory/habit_tools.hpp>
#include <pb/memory/memory_tools.hpp>
#include <pb/portal/auth.hpp>
#include <pb/portal/engine_indexer.hpp>
#include <pb/portal/page_data.hpp>
#include <pb/portal/service.hpp>
#include <pb/tls/identity.hpp>

#include "HalNoteStore.h"

namespace pocketbrain {
namespace {

constexpr const char* kNvsNamespace = "pocketbrain";
constexpr const char* kNvsKey = "id_key";
constexpr const char* kNvsCert = "id_cert";
constexpr const char* kNvsTokens = "tokens";
// The quiet time before the server stops, in minutes (D-054). New in RC6: RC5 neither
// reads nor writes it, so going back to RC5 leaves it in NVS, unused.
constexpr const char* kNvsIdleMinutes = "idle_min";
constexpr std::size_t kMaxNvsBytes = 8 * 1024;

// Request headers the two services read (names in lowercase). The last four are the
// web portal's: the name the browser called, its session cookie, its CSRF token and
// where the browser says the request comes from.
constexpr const char* kHeaders[] = {"authorization", "content-type", "accept",      "origin",
                                    "mcp-protocol-version", "mcp-method", "mcp-name",
                                    "host",          "cookie",       "x-pb-csrf",   "sec-fetch-site"};
// The whole header section of one request. The SDK's default is 1,024 bytes; a desktop
// Chromium sent up to 765 to the portal (docs/web-portal.md section 4.2) and other
// browsers were not measured. The buffer is a limit, taken only when a request needs it.
constexpr std::size_t kMaxRequestHeaderBytes = 2048;
// A client that stops sending in the middle of a body holds the only connection: after
// this many silent waits in a row (5 s each) the request is dropped.
constexpr int kMaxBodyTimeouts = 3;

class EspRandom final : public pb::mcp::RandomSource {
 public:
  void fill(std::uint8_t* out, std::size_t size) override { esp_fill_random(out, size); }
};

class MillisClock final : public pb::mcp::Clock {
 public:
  [[nodiscard]] std::uint64_t now_ms() const override { return millis(); }
};

bool readBlob(Preferences& prefs, const char* key, std::string& out) {
  const std::size_t size = prefs.getBytesLength(key);
  if (size == 0 || size > kMaxNvsBytes) {
    return false;
  }
  out.assign(size, '\0');
  return prefs.getBytes(key, out.data(), size) == size;
}

bool writeBlob(Preferences& prefs, const char* key, const std::string& value) {
  return prefs.putBytes(key, value.data(), value.size()) == value.size();
}

const char* statusLine(int status) {
  switch (status) {
    case 200: return "200 OK";
    case 202: return "202 Accepted";
    case 204: return "204 No Content";
    case 400: return "400 Bad Request";
    case 401: return "401 Unauthorized";
    case 403: return "403 Forbidden";
    case 404: return "404 Not Found";
    case 405: return "405 Method Not Allowed";
    case 406: return "406 Not Acceptable";
    case 409: return "409 Conflict";
    case 410: return "410 Gone";
    case 413: return "413 Payload Too Large";
    case 415: return "415 Unsupported Media Type";
    case 421: return "421 Misdirected Request";
    case 422: return "422 Unprocessable Content";
    case 429: return "429 Too Many Requests";
    case 501: return "501 Not Implemented";
    case 503: return "503 Service Unavailable";
    default: return "500 Internal Server Error";
  }
}

// Which tokens exist and what they may do. last_used_ms is left out on purpose:
// it changes on every request, and writing NVS that often would wear the flash.
std::string signature(const std::vector<pb::mcp::TokenRecord>& records) {
  std::string out;
  for (const auto& r : records) {
    out += r.id + ":" + std::to_string(r.scopes) + ";";
  }
  return out;
}

std::string peerAddress(httpd_req_t* req) {
  sockaddr_storage addr{};
  socklen_t size = sizeof addr;
  char text[48] = "?";
  if (getpeername(httpd_req_to_sockfd(req), reinterpret_cast<sockaddr*>(&addr), &size) == 0) {
    if (addr.ss_family == AF_INET) {
      inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in*>(&addr)->sin_addr, text, sizeof text);
    } else if (addr.ss_family == AF_INET6) {
      inet_ntop(AF_INET6, &reinterpret_cast<sockaddr_in6*>(&addr)->sin6_addr, text, sizeof text);
    }
  }
  return text;
}

// mbedTLS here allocates only from internal RAM (CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC),
// and one TLS session needs about 45 KB of it. By default malloc() keeps every
// block under 4 KB internal, so the many small blocks of the note index and of
// each MCP request ate the internal RAM the handshake needs (RC2 on the X4 Pro:
// 42 KB free, every handshake reset). While this guard lives, malloc() prefers
// PSRAM for every size. Explicit-caps allocations (DMA, Wi-Fi, mbedTLS) are not
// affected. The threshold is global, so the guard is held only around our own
// work, under the service mutex, and the default is restored afterwards.
class PreferPsram {
 public:
  PreferPsram() {
#if CONFIG_SPIRAM_USE_MALLOC
    heap_caps_malloc_extmem_enable(0);
#endif
  }
  ~PreferPsram() {
#if CONFIG_SPIRAM_USE_MALLOC
    heap_caps_malloc_extmem_enable(CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL);
#endif
  }
  PreferPsram(const PreferPsram&) = delete;
  PreferPsram& operator=(const PreferPsram&) = delete;
};

// The reader's local time, for the habit tools and for the portal. Empty while the
// clock is not set; both check what they get (valid_stamp).
std::optional<pb::memory::LocalStamp> localNow() {
  struct tm now {};
  std::optional<pb::memory::LocalStamp> stamp;
  if (halClock.localTime(now)) {
    stamp = pb::memory::LocalStamp{now.tm_year + 1900, now.tm_mon + 1, now.tm_mday, now.tm_hour, now.tm_min};
  }
  return stamp;
}

}  // namespace

struct PocketBrainService::Impl {
  EspRandom random;
  MillisClock clock;
  HalNoteStore store;
  pb::mcp::TokenStore tokens{random, clock};
  pb::mcp::PairingManager pairing{tokens, random, clock};
  pb::memory::MemoryEngine memory{store, random};
  pb::mcp::McpServer server{pb::mcp::ServerInfo{}};
  pb::mcp::AuthRateLimiter limiter{clock};
  std::unique_ptr<pb::mcp::HttpService> http;
  // The web portal: its own door, its own session, its own back-off. It alone holds
  // the replacer and the remover; the MCP server above is given neither.
  HalNoteReplacer replacer;
  HalNoteRemover remover;
  pb::portal::PortalAuth portalAuth{random, clock};
  pb::mcp::AuthRateLimiter portalLimiter{clock};
  pb::portal::EngineIndexer portalIndexer{memory};
  std::uint16_t idleMinutes = pb::portal::kIdleStopDefaultMinutes;
  pb::portal::IdleStop idle{clock, pb::portal::idle_stop_ms(pb::portal::kIdleStopDefaultMinutes)};
  std::unique_ptr<pb::portal::PortalService> portal;
  pb::tls::Identity identity;
  std::string savedSignature;  // token ids and scopes last written to NVS
  httpd_handle_t httpd = nullptr;
  std::mutex mutex;

  static esp_err_t handle(httpd_req_t* req);
  // The quiet time, and what agents are told about it at initialize. Call with the mutex held
  // once the server runs.
  void applyIdleStop(std::uint16_t minutes);
};

void PocketBrainService::Impl::applyIdleStop(std::uint16_t minutes) {
  idleMinutes = minutes;
  idle.set_timeout_ms(pb::portal::idle_stop_ms(minutes));
  server.set_instructions(pb::mcp::ServerInfo{}.instructions + " " + pb::portal::idle_stop_instructions(minutes));
}

esp_err_t PocketBrainService::Impl::handle(httpd_req_t* req) {
  auto* self = static_cast<Impl*>(req->user_ctx);
  pb::mcp::HttpRequest request;
  request.method = req->method == HTTP_POST ? "POST" : (req->method == HTTP_GET ? "GET" : "OTHER");
  request.path = req->uri;
  request.path = request.path.substr(0, request.path.find('?'));
  request.client = peerAddress(req);
  for (const char* name : kHeaders) {
    const std::size_t length = httpd_req_get_hdr_value_len(req, name);
    if (length > 0 && length < 1024) {
      std::string value(length + 1, '\0');
      if (httpd_req_get_hdr_value_str(req, name, value.data(), value.size()) == ESP_OK) {
        value.resize(length);
        request.headers.emplace_back(name, std::move(value));
      }
    }
  }
  // Each door has its own body limit: a note written through the portal is larger than
  // any agent request.
  const bool forPortal = pb::portal::PortalService::owns(request.path);
  const std::size_t maxBody = forPortal ? pb::portal::kMaxPortalBodyBytes : pb::mcp::HttpService::kMaxBodyBytes;
  if (req->content_len > maxBody) {
    // Do not read it: the service answers "too large" and the server closes the connection.
    request.body.assign(maxBody + 1, ' ');
  } else if (req->content_len > 0) {
    request.body.assign(req->content_len, '\0');
    std::size_t received = 0;
    int timeouts = 0;
    while (received < req->content_len) {
      const int n = httpd_req_recv(req, request.body.data() + received, req->content_len - received);
      if (n == HTTPD_SOCK_ERR_TIMEOUT) {
        if (++timeouts >= kMaxBodyTimeouts) {
          return ESP_FAIL;
        }
        continue;
      }
      if (n <= 0) {
        return ESP_FAIL;
      }
      timeouts = 0;
      received += static_cast<std::size_t>(n);
    }
  }

  pb::mcp::HttpResponse response;
  {
    std::lock_guard<std::mutex> guard(self->mutex);
    const PreferPsram psram;
    if (forPortal) {
      // The portal feeds the idle timer itself, for a sign-in and for each signed-in request.
      response = self->portal->handle(request);
    } else {
      response = self->http->handle(request);
      if (request.path == "/mcp" && request.method == "POST" && response.status == 200) {
        self->idle.activity();  // an agent with a valid token is at work
      }
    }
  }
  // Request and response bodies can hold notes, tokens and sign-in codes: never logged.
  LOG_INF("PB", "%s %s -> %d", request.method.c_str(), request.path.c_str(), response.status);

  httpd_resp_set_status(req, statusLine(response.status));
  std::string contentType = "application/json";
  for (const auto& [name, value] : response.headers) {
    if (name == "Content-Type") {
      contentType = value;
    } else {
      httpd_resp_set_hdr(req, name.c_str(), value.c_str());  // strings outlive the send below
    }
  }
  httpd_resp_set_type(req, contentType.c_str());
  return httpd_resp_send(req, response.body.data(), static_cast<ssize_t>(response.body.size()));
}

PocketBrainService::PocketBrainService() : impl_(new Impl) {
  pb::mcp::register_notebook_tools(impl_->server, impl_->memory);
  pb::memory::register_memory_tools(impl_->server, impl_->memory);
  pb::memory::register_habit_tools(impl_->server, impl_->memory, localNow);
  impl_->applyIdleStop(pb::portal::kIdleStopDefaultMinutes);  // until loadSecrets() reads the setting
}

PocketBrainService::~PocketBrainService() { stopServer(); }

bool PocketBrainService::loadSecrets() {
  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, false)) {
    status_.error = "NVS unavailable";
    return false;
  }
  {
    // The quiet time before the server stops (D-054). Nothing stored (a reader coming
    // from RC5), or a value that is not one of the choices: 15 minutes.
    const std::uint32_t stored = prefs.isKey(kNvsIdleMinutes)
                                     ? prefs.getUShort(kNvsIdleMinutes, pb::portal::kIdleStopDefaultMinutes)
                                     : pb::portal::kIdleStopDefaultMinutes;
    std::lock_guard<std::mutex> guard(impl_->mutex);
    impl_->applyIdleStop(pb::portal::idle_stop_minutes_or_default(stored));
  }
  std::string key;
  std::string cert;
  std::string error;
  bool ok = readBlob(prefs, kNvsKey, key) && readBlob(prefs, kNvsCert, cert) &&
            pb::tls::load_identity(impl_->random, key, cert, impl_->identity, error);
  if (!ok) {
    // First start, or unreadable identity: make a new one (agents must pair again).
    pb::tls::IdentityOptions options;
    options.dns_names = {std::string(kHostName) + ".local"};
    ok = pb::tls::generate_identity(impl_->random, options, impl_->identity, error) &&
         writeBlob(prefs, kNvsKey, impl_->identity.key_pem) && writeBlob(prefs, kNvsCert, impl_->identity.cert_pem);
    prefs.remove(kNvsTokens);  // tokens were bound to the old identity's pin
    LOG_INF("PB", "New device identity %s", ok ? "created" : "failed");
  }
  key.assign(key.size(), '\0');  // do not keep a copy of the private key around
  std::string tokens;
  if (ok && readBlob(prefs, kNvsTokens, tokens) && !impl_->tokens.from_json(tokens)) {
    LOG_ERR("PB", "Stored token list unreadable; starting with no agents");
  }
  impl_->savedSignature = signature(impl_->tokens.list());
  prefs.end();
  if (!ok) {
    status_.error = error.empty() ? "identity error" : error;
    return false;
  }
  status_.pin = impl_->identity.pin;
  std::string fingerprintError;
  if (!pb::tls::certificate_fingerprint(impl_->identity.cert_pem, status_.certFingerprint, fingerprintError)) {
    LOG_ERR("PB", "No certificate fingerprint to show: %s", fingerprintError.c_str());
  }
  return true;
}

void PocketBrainService::rebuildIndex() {
  std::lock_guard<std::mutex> guard(impl_->mutex);
  const PreferPsram psram;
  const unsigned long started = millis();
  const pb::memory::RebuildReport report = impl_->memory.rebuild();
  status_.indexMs = millis() - started;
  status_.notesIndexed = report.indexed;
  status_.notesSkipped = report.skipped;
  status_.indexTruncated = report.truncated;
  status_.terms = impl_->memory.stats().terms;
}

bool PocketBrainService::startServer(const std::string& ip) {
  if (impl_->httpd != nullptr) {
    return true;
  }
  ip_ = ip;
  pb::mcp::DeviceConfig config;
  config.host = std::string(kHostName) + ".local";
  config.port = kPort;
  config.tls_pin = impl_->identity.pin;
  impl_->http = std::make_unique<pb::mcp::HttpService>(impl_->server, impl_->tokens, impl_->pairing, config);
  impl_->http->set_rate_limiter(&impl_->limiter);

  // The web portal answers only to the two names this reader has: a request that
  // names another host is refused before anything else (421).
  pb::portal::PortalConfig portalConfig;
  const std::string port = ":" + std::to_string(kPort);
  portalConfig.guard.hosts = {config.host + port};
  if (!ip.empty()) {
    portalConfig.guard.hosts.push_back(ip + port);
  }
  portalConfig.firmware = pb::mcp::ServerInfo{}.version;
  impl_->portal =
      std::make_unique<pb::portal::PortalService>(impl_->portalAuth, impl_->store, impl_->replacer, portalConfig);
  impl_->portal->set_rate_limiter(&impl_->portalLimiter);
  impl_->portal->set_indexer(&impl_->portalIndexer);
  if (kPortalTrash) {
    impl_->portal->set_remover(&impl_->remover);
  }
  impl_->portal->set_local_clock(localNow);
  impl_->portal->set_idle_stop(&impl_->idle);
  // The page: the bytes and the policy hashes compiled into this firmware.
  impl_->portal->set_page(pb::portal::page_from_embedded(pb::portal::kEmbeddedPage));
  impl_->idle.activity();  // the quiet time is counted from the start of the server

  httpd_ssl_config_t conf = HTTPD_SSL_CONFIG_DEFAULT();
  conf.servercert = reinterpret_cast<const uint8_t*>(impl_->identity.cert_pem.c_str());
  conf.servercert_len = impl_->identity.cert_pem.size() + 1;
  conf.prvtkey_pem = reinterpret_cast<const uint8_t*>(impl_->identity.key_pem.c_str());
  conf.prvtkey_len = impl_->identity.key_pem.size() + 1;
  conf.port_secure = kPort;
  // Each TLS session keeps about 32 KB of internal RAM while open, and a
  // handshake needs about 45 KB: one session at a time, the oldest purged.
  conf.httpd.max_open_sockets = 1;
  conf.httpd.uri_match_fn = httpd_uri_match_wildcard;
  conf.httpd.stack_size = 10 * 1024;
  conf.httpd.lru_purge_enable = true;
  conf.httpd.max_req_hdr_len = kMaxRequestHeaderBytes;
  const esp_err_t err = httpd_ssl_start(&impl_->httpd, &conf);
  if (err != ESP_OK) {
    status_.error = "HTTPS server did not start";
    impl_->httpd = nullptr;
    return false;
  }
  for (const httpd_method_t method : {HTTP_GET, HTTP_POST}) {
    httpd_uri_t uri{};
    uri.uri = "/*";
    uri.method = method;
    uri.handler = Impl::handle;
    uri.user_ctx = impl_.get();
    httpd_register_uri_handler(impl_->httpd, &uri);
  }
  MDNS.end();
  if (MDNS.begin(kHostName)) {
    MDNS.addService("pocketbrain", "tcp", kPort);
    MDNS.addServiceTxt("pocketbrain", "tcp", "path", "/mcp");
    MDNS.addServiceTxt("pocketbrain", "tcp", "pair", "/pair");
    MDNS.addServiceTxt("pocketbrain", "tcp", "proto", "https");
    MDNS.addServiceTxt("pocketbrain", "tcp", "portal", kPortalPath);
  }
  status_.serverRunning = true;
  status_.error.clear();
  LOG_INF("PB", "Agent server on https://%s.local:%u", kHostName, static_cast<unsigned>(kPort));
  return true;
}

void PocketBrainService::stopServer() {
  if (impl_->httpd != nullptr) {
    httpd_ssl_stop(impl_->httpd);
    impl_->httpd = nullptr;
    MDNS.end();
  }
  {
    // The browser's session does not outlive the server: the next start asks for a new code.
    std::lock_guard<std::mutex> guard(impl_->mutex);
    impl_->portalAuth.close_login();
    impl_->portalAuth.end_session();
  }
  status_.serverRunning = false;
  persistIfChanged();
}

std::string PocketBrainService::openPortal() {
  std::lock_guard<std::mutex> guard(impl_->mutex);
  impl_->idle.activity();
  return impl_->portalAuth.open_login().code;
}

void PocketBrainService::closePortal() {
  std::lock_guard<std::mutex> guard(impl_->mutex);
  impl_->portalAuth.close_login();
  impl_->portalAuth.end_session();
}

PortalState PocketBrainService::portalState() {
  std::lock_guard<std::mutex> guard(impl_->mutex);
  const pb::portal::SessionStatus session = impl_->portalAuth.status();
  PortalState state;
  state.codeOpen = impl_->portalAuth.login_open();
  state.signedIn = session.active;
  state.idleLeftMs = session.idle_left_ms;
  return state;
}

std::string PocketBrainService::portalUrl() const {
  const std::string host = ip_.empty() ? std::string(kHostName) + ".local" : ip_;
  return "https://" + host + ":" + std::to_string(kPort) + kPortalPath;
}

std::string PocketBrainService::portalQrPayload(const std::string& code) const { return portalUrl() + "#code=" + code; }

void PocketBrainService::activity() {
  std::lock_guard<std::mutex> guard(impl_->mutex);
  impl_->idle.activity();
}

bool PocketBrainService::idleStopDue() {
  std::lock_guard<std::mutex> guard(impl_->mutex);
  return impl_->idle.due();
}

std::uint64_t PocketBrainService::idleLeftMs() {
  std::lock_guard<std::mutex> guard(impl_->mutex);
  return impl_->idle.remaining_ms();
}

std::uint16_t PocketBrainService::idleStopMinutes() {
  std::lock_guard<std::mutex> guard(impl_->mutex);
  return impl_->idleMinutes;
}

bool PocketBrainService::setIdleStopMinutes(std::uint16_t minutes) {
  const std::uint16_t safe = pb::portal::idle_stop_minutes_or_default(minutes);
  {
    std::lock_guard<std::mutex> guard(impl_->mutex);
    impl_->applyIdleStop(safe);
    impl_->idle.activity();  // the owner is at the reader: the quiet time starts again
  }
  bool saved = false;
  Preferences prefs;
  if (prefs.begin(kNvsNamespace, false)) {
    saved = prefs.putUShort(kNvsIdleMinutes, safe) == sizeof(std::uint16_t);
    prefs.end();
  }
  if (!saved) {
    LOG_ERR("PB", "The automatic stop could not be saved; the choice holds until this screen closes");
  }
  return saved;
}

pb::mcp::PairingStart PocketBrainService::startPairing() {
  std::lock_guard<std::mutex> guard(impl_->mutex);
  return impl_->pairing.start();
}

void PocketBrainService::cancelPairing() {
  std::lock_guard<std::mutex> guard(impl_->mutex);
  impl_->pairing.cancel();
}

std::optional<pb::mcp::PendingApproval> PocketBrainService::pendingApproval() {
  std::lock_guard<std::mutex> guard(impl_->mutex);
  return impl_->pairing.pending();
}

bool PocketBrainService::approve() {
  std::lock_guard<std::mutex> guard(impl_->mutex);
  const auto pending = impl_->pairing.pending();
  // The owner grants exactly what the agent asked for; it is shown before approval.
  return pending && impl_->pairing.approve(pending->requested_scopes);
}

bool PocketBrainService::deny() {
  std::lock_guard<std::mutex> guard(impl_->mutex);
  return impl_->pairing.deny();
}

bool PocketBrainService::pairingActive() {
  std::lock_guard<std::mutex> guard(impl_->mutex);
  return impl_->pairing.active();
}

std::vector<pb::mcp::TokenRecord> PocketBrainService::tokens() {
  std::lock_guard<std::mutex> guard(impl_->mutex);
  return impl_->tokens.list();
}

bool PocketBrainService::revoke(const std::string& tokenId) {
  bool done = false;
  {
    std::lock_guard<std::mutex> guard(impl_->mutex);
    done = impl_->tokens.revoke(tokenId);
  }
  persistIfChanged();
  return done;
}

std::string PocketBrainService::qrPayload(const std::string& code) const {
  std::string payload = pb::mcp::pairing_qr_payload(std::string(kHostName) + ".local", kPort, code,
                                                    pb::tls::pin_for_url(impl_->identity.pin));
  if (!ip_.empty()) {
    payload += "&ip=" + ip_;
  }
  return payload;
}

void PocketBrainService::persistIfChanged() {
  std::string current;
  std::string sig;
  {
    std::lock_guard<std::mutex> guard(impl_->mutex);
    sig = signature(impl_->tokens.list());
    if (sig == impl_->savedSignature) {
      return;
    }
    current = impl_->tokens.to_json();  // hashes only
  }
  Preferences prefs;
  if (prefs.begin(kNvsNamespace, false)) {
    if (writeBlob(prefs, kNvsTokens, current)) {
      impl_->savedSignature = sig;
    }
    prefs.end();
  }
}

}  // namespace pocketbrain
