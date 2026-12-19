// pbsim: Pocket Brain device simulator for the host.
// SPDX-License-Identifier: MIT
//
// Serves the same HttpService as the firmware will, over a real TCP socket, so
// coding agents and curl can talk MCP to it. The terminal plays the device
// screen and buttons: type `pair`, then `approve` or `deny`, `tokens`,
// `revoke <id>`, `help`, `quit`.
//
// Usage: pbsim [--host 127.0.0.1] [--port 8765] [--card DIR] [--state FILE]
//              [--advertise HOST] [--portal-page FILE] [--max-header-bytes N]
//              [--idle-stop-s N] [--idle-stop-minutes N] [--clock YYYY-MM-DDTHH:MM]
// The web portal (lib/pb_portal) answers under /portal: type `portal` to show a
// sign-in code, `portal-off` to disconnect. --portal-page gives the page to
// serve: an HTML file, or @firmware for the gzip bytes and the policy hashes the
// firmware carries (tools/pbportal/embed_page.py), so that what is tried here is
// what the reader will send; --max-header-bytes refuses larger request headers with 431, as the
// reader's web server does at its own limit; --idle-stop-s stops the simulator
// after that long without activity, as the reader will stop its server.
// --idle-stop-minutes is the reader's own setting (D-054) and goes through the
// same rule: 15, 30, 60, 120, or 0 for no automatic stop; any other number gives
// 15. Type `idle <minutes>` to change it as the reader's menu does, `idle` to see
// it. Without either option the simulator never stops on its own.
// --clock fixes the local date and time the habit tools and the portal read, so
// that recorded exchanges can be replayed on any day; without it they read the
// computer's clock. The agent door serves the nine tools the firmware registers.
// Defaults bind to 127.0.0.1 only. HTTPS only: the simulator makes its own
// P-256 key and self-signed certificate (identity.pem next to the state file,
// mode 0600) and prints the pin agents use. Tokens and the private key are
// never printed; a token appears only in the one-time pairing response.
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cctype>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "folder_note_store.hpp"
#include "pb/mcp/http.hpp"
#include "pb/mcp/notebook_tools.hpp"
#include "pb/mcp/rate_limit.hpp"
#include "pb/memory/engine.hpp"
#include "pb/memory/habit_tools.hpp"
#include "pb/memory/memory_tools.hpp"
#include "pb/portal/engine_indexer.hpp"
#include "pb/portal/page_data.hpp"
#include "pb/portal/service.hpp"
#include "pb/tls/identity.hpp"
#include "tls_stream.hpp"

namespace fs = std::filesystem;
using namespace pb::mcp;

namespace {

class OsRandom : public RandomSource {
 public:
  void fill(std::uint8_t* out, std::size_t size) override {
    std::size_t done = 0;
    while (done < size) {
      const ssize_t n = getrandom(out + done, size - done, 0);
      if (n < 0) {
        if (errno == EINTR) {
          continue;
        }
        std::perror("getrandom");
        std::abort();
      }
      done += static_cast<std::size_t>(n);
    }
  }
};

class SteadyClock : public Clock {
 public:
  [[nodiscard]] std::uint64_t now_ms() const override {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                          std::chrono::steady_clock::now().time_since_epoch())
                                          .count());
  }
};

const char* reason(int status) {
  switch (status) {
    case 200:
      return "OK";
    case 202:
      return "Accepted";
    case 400:
      return "Bad Request";
    case 401:
      return "Unauthorized";
    case 403:
      return "Forbidden";
    case 404:
      return "Not Found";
    case 405:
      return "Method Not Allowed";
    case 406:
      return "Not Acceptable";
    case 409:
      return "Conflict";
    case 410:
      return "Gone";
    case 413:
      return "Payload Too Large";
    case 415:
      return "Unsupported Media Type";
    case 421:
      return "Misdirected Request";
    case 422:
      return "Unprocessable Content";
    case 429:
      return "Too Many Requests";
    case 431:
      return "Request Header Fields Too Large";
    case 500:
      return "Internal Server Error";
    case 503:
      return "Service Unavailable";
    default:
      return "Error";
  }
}

std::string lower(std::string text) {
  for (char& c : text) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return text;
}

// Reads one HTTP/1.1 request. Returns false on malformed or oversized input.
// `header_bytes` gets the size of the header lines, without the request line.
bool read_request(pbsim::TlsStream& stream, HttpRequest& request, std::size_t& header_bytes) {
  std::string data;
  char buffer[4096];
  std::size_t header_end = std::string::npos;
  while ((header_end = data.find("\r\n\r\n")) == std::string::npos) {
    if (data.size() > 16 * 1024) {
      return false;
    }
    const ssize_t n = stream.read(buffer, sizeof buffer);
    if (n <= 0) {
      return false;
    }
    data.append(buffer, static_cast<std::size_t>(n));
  }
  std::istringstream head(data.substr(0, header_end));
  std::string line;
  std::getline(head, line);
  header_bytes = header_end > line.size() ? header_end - line.size() - 1 : 0;
  if (!line.empty() && line.back() == '\r') {
    line.pop_back();
  }
  std::istringstream request_line(line);
  std::string target, version;
  request_line >> request.method >> target >> version;
  if (request.method.empty() || target.empty() || version.rfind("HTTP/1.", 0) != 0) {
    return false;
  }
  request.path = target.substr(0, target.find('?'));
  std::size_t content_length = 0;
  while (std::getline(head, line)) {
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    const std::size_t colon = line.find(':');
    if (colon == std::string::npos) {
      continue;
    }
    std::string name = lower(line.substr(0, colon));
    std::string value = line.substr(colon + 1);
    value.erase(0, value.find_first_not_of(' '));
    if (name == "content-length") {
      char* end = nullptr;
      const unsigned long parsed = std::strtoul(value.c_str(), &end, 10);
      // The portal takes larger bodies than /mcp; each service checks its own limit.
      if (end == value.c_str() || parsed > pb::portal::kMaxPortalBodyBytes + 1) {
        return false;
      }
      content_length = parsed;
    }
    request.headers.emplace_back(std::move(name), std::move(value));
  }
  request.body = data.substr(header_end + 4);
  while (request.body.size() < content_length) {
    const ssize_t n = stream.read(buffer, sizeof buffer);
    if (n <= 0) {
      return false;
    }
    request.body.append(buffer, static_cast<std::size_t>(n));
  }
  request.body.resize(content_length);
  return true;
}

std::string serialize(const HttpResponse& response) {
  std::string out =
      "HTTP/1.1 " + std::to_string(response.status) + " " + reason(response.status) + "\r\n";
  for (const auto& [name, value] : response.headers) {
    out.append(name).append(": ").append(value).append("\r\n");
  }
  out += "Content-Length: " + std::to_string(response.body.size()) + "\r\n";
  out += "Connection: close\r\n\r\n";
  out += response.body;
  return out;
}

struct Options {
  std::string host = "127.0.0.1";
  std::uint16_t port = 8765;
  std::string advertise;
  fs::path card = "pbsim-card";
  fs::path state = "pbsim-tokens.json";
  std::string pin;       // filled at start from the identity
  fs::path portal_page;  // "" = the portal answers, without a page; "@firmware" = the embedded one
  std::size_t max_header_bytes = 0;  // 0 = no limit below the simulator's own 16 KB
  std::uint64_t idle_stop_s = 0;     // 0 = never stop on its own
  bool idle_minutes_given = false;   // --idle-stop-minutes: the reader's setting, made safe
  std::uint32_t idle_minutes = 0;
  std::optional<pb::memory::LocalStamp> clock;  // --clock: a fixed local time, for replays
};

// "2026-12-17T09:05" -> that local time, or nullopt.
std::optional<pb::memory::LocalStamp> parse_clock(const std::string& text) {
  if (text.size() != 16 || text[10] != 'T') {
    return std::nullopt;
  }
  std::optional<pb::memory::LocalStamp> stamp = pb::memory::parse_day(text.substr(0, 10));
  const auto time = pb::memory::parse_hour_minute(text.substr(11, 5));
  if (!stamp || !time) {
    return std::nullopt;
  }
  stamp->hour = time->first;
  stamp->minute = time->second;
  return pb::memory::valid_stamp(*stamp) ? stamp : std::nullopt;
}

bool parse_options(int argc, char** argv, Options& options) {
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (i + 1 >= argc) {
      return false;
    }
    const std::string value = argv[++i];
    if (arg == "--host") {
      options.host = value;
    } else if (arg == "--port") {
      const long port = std::strtol(value.c_str(), nullptr, 10);
      if (port <= 0 || port > 65535) {
        return false;
      }
      options.port = static_cast<std::uint16_t>(port);
    } else if (arg == "--card") {
      options.card = value;
    } else if (arg == "--state") {
      options.state = value;
    } else if (arg == "--advertise") {
      options.advertise = value;
    } else if (arg == "--portal-page") {
      options.portal_page = value;
    } else if (arg == "--clock") {
      options.clock = parse_clock(value);
      if (!options.clock) {
        return false;
      }
    } else if (arg == "--max-header-bytes" || arg == "--idle-stop-s" ||
               arg == "--idle-stop-minutes") {
      char* end = nullptr;
      const unsigned long number = std::strtoul(value.c_str(), &end, 10);
      if (end == value.c_str() || *end != '\0') {
        return false;
      }
      if (arg == "--idle-stop-s") {
        options.idle_stop_s = number;
      } else if (arg == "--idle-stop-minutes") {
        options.idle_minutes_given = true;
        options.idle_minutes =
            number > 0xFFFFFFFFUL ? 0xFFFFFFFFU : static_cast<std::uint32_t>(number);
      } else {
        options.max_header_bytes = number;
      }
    } else {
      return false;
    }
  }
  if (options.advertise.empty()) {
    // The certificate names localhost, not 127.0.0.1: advertise the name.
    options.advertise = options.host == "127.0.0.1" ? "localhost" : options.host;
  }
  return true;
}

// Writes a private file (mode 0600 from the start, then renamed into place).
bool write_private(const fs::path& path, const std::string& content) {
  const fs::path temp = path.string() + ".tmp";
  ::unlink(temp.c_str());
  const int fd = ::open(temp.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
  if (fd < 0) {
    return false;
  }
  const ssize_t written = ::write(fd, content.data(), content.size());
  ::close(fd);
  if (written != static_cast<ssize_t>(content.size())) {
    return false;
  }
  std::error_code ec;
  fs::rename(temp, path, ec);
  return !ec;
}

void save_tokens(const TokenStore& tokens, const fs::path& state) {
  if (!write_private(state, tokens.to_json())) {
    std::fprintf(stderr, "error: cannot write token state %s\n", state.c_str());
  }
}

// Loads the simulator's TLS identity, or makes one the first time.
bool load_or_create_identity(const fs::path& file, pb::mcp::RandomSource& random,
                             const std::string& advertise, pb::tls::Identity& identity,
                             std::string& error) {
  static constexpr std::string_view kCertStart = "-----BEGIN CERTIFICATE-----";
  if (fs::exists(file)) {
    std::ifstream in(file, std::ios::binary);
    std::string text(16 * 1024, '\0');
    in.read(text.data(), static_cast<std::streamsize>(text.size()));
    text.resize(static_cast<std::size_t>(in.gcount()));
    const std::size_t split = text.find(kCertStart);
    if (split == std::string::npos) {
      error = "no certificate in " + file.string();
      return false;
    }
    return pb::tls::load_identity(random, text.substr(0, split), text.substr(split), identity,
                                  error);
  }
  pb::tls::IdentityOptions options;
  options.dns_names = {"pocketbrain.local", "localhost"};
  if (advertise != "localhost" && advertise != "pocketbrain.local" &&
      advertise.find_first_not_of("0123456789.") != std::string::npos) {
    options.dns_names.push_back(advertise);
  }
  if (!pb::tls::generate_identity(random, options, identity, error)) {
    return false;
  }
  if (!write_private(file, identity.key_pem + identity.cert_pem)) {
    error = "cannot write " + file.string();
    return false;
  }
  return true;
}

// Takes a note off the simulated card, for the portal's delete. The portal has
// already checked the path and copied the note to its trash folder.
class FolderRemover : public pb::portal::NoteRemover {
 public:
  explicit FolderRemover(fs::path root) : root_(std::move(root)) {}
  pb::memory::StoreStatus remove(std::string_view path) override {
    std::error_code ec;
    const fs::path target = root_ / std::string(path);
    if (!fs::is_regular_file(target, ec)) {
      return pb::memory::StoreStatus::NotFound;
    }
    return fs::remove(target, ec) && !ec ? pb::memory::StoreStatus::Ok
                                         : pb::memory::StoreStatus::IoError;
  }

 private:
  fs::path root_;
};

// Set once at start from --clock, before any request is served.
std::optional<pb::memory::LocalStamp>
    fixed_clock;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

std::optional<pb::memory::LocalStamp> local_now() {
  if (fixed_clock) {
    return fixed_clock;
  }
  const std::time_t now = std::time(nullptr);
  std::tm local{};
  if (::localtime_r(&now, &local) == nullptr) {
    return std::nullopt;
  }
  return pb::memory::LocalStamp{local.tm_year + 1900, local.tm_mon + 1, local.tm_mday,
                                local.tm_hour, local.tm_min};
}

// "15 min", "1 h", or "none": what the reader's Ready screen shows.
std::string idle_stop_shown(const pb::portal::IdleStop& idle) {
  if (!idle.enabled()) {
    return "none";
  }
  const std::uint64_t seconds = idle.timeout_ms() / 1000;
  return seconds % 60 == 0 ? pb::portal::idle_stop_label(static_cast<std::uint16_t>(seconds / 60))
                           : std::to_string(seconds) + " s";
}

// What an agent is told at initialize, for the quiet time of the moment.
void tell_agents(McpServer& server, const pb::portal::IdleStop& idle) {
  const std::uint64_t minutes = (idle.timeout_ms() + 59'999) / 60'000;  // --idle-stop-s rounds up
  server.set_instructions(ServerInfo{}.instructions + " " +
                          pb::portal::idle_stop_instructions(static_cast<std::uint16_t>(minutes)));
}

void device_command(const std::string& line, TokenStore& tokens, PairingManager& pairing,
                    pb::portal::PortalAuth& portal_auth, pb::portal::IdleStop& idle,
                    McpServer& server, const Options& options, bool& running) {
  std::istringstream in(line);
  std::string command;
  in >> command;
  if (command == "idle") {
    // The reader's menu "Automatic stop": the same rule, applied at once.
    std::string typed;
    if (in >> typed) {
      char* end = nullptr;
      const unsigned long number = std::strtoul(typed.c_str(), &end, 10);
      const bool is_number = end != typed.c_str() && *end == '\0' && number <= 0xFFFFFFFFUL;
      const std::uint16_t minutes = pb::portal::idle_stop_minutes_or_default(
          is_number ? static_cast<std::uint32_t>(number) : 0xFFFFFFFFU);
      idle.set_timeout_ms(pb::portal::idle_stop_ms(minutes));
      tell_agents(server, idle);
    }
    std::printf("[device] Automatic stop: %s.\n", idle_stop_shown(idle).c_str());
  } else if (command == "portal") {
    const pb::portal::LoginWindow window = portal_auth.open_login();
    const std::string shown = window.code.substr(0, 4) + "-" + window.code.substr(4);
    std::printf(
        "[device] Portal sign-in open for %llu s. Code: %s\n"
        "[device] QR payload: https://%s:%u/portal#code=%s\n",
        static_cast<unsigned long long>(pb::portal::kLoginWindowMs / 1000), shown.c_str(),
        options.advertise.c_str(), options.port, shown.c_str());
  } else if (command == "portal-off") {
    portal_auth.close_login();
    portal_auth.end_session();
    std::puts("[device] Portal disconnected.");
  } else if (command == "portal-status") {
    const pb::portal::SessionStatus status = portal_auth.status();
    if (status.active) {
      std::printf("[device] Portal session open, %llu s before it ends if nothing is asked.\n",
                  static_cast<unsigned long long>(status.idle_left_ms / 1000));
    } else {
      std::puts(portal_auth.login_open() ? "[device] Portal waiting for its code."
                                         : "[device] Portal: nobody signed in.");
    }
  } else if (command == "pair") {
    const PairingStart start = pairing.start();
    std::printf("[device] Pairing open for %llu s. Code: %s\n[device] QR payload: %s\n",
                static_cast<unsigned long long>(kPairingWindowMs / 1000), start.code.c_str(),
                pairing_qr_payload(options.advertise, options.port, start.code,
                                   pb::tls::pin_for_url(options.pin))
                    .c_str());
  } else if (command == "approve") {
    const auto pending = pairing.pending();
    if (!pending) {
      std::puts("[device] Nothing to approve.");
      return;
    }
    std::vector<std::string> words;
    for (std::string word; in >> word;) {
      words.push_back(word);
    }
    std::uint8_t granted = pending->requested_scopes;
    if (!words.empty()) {
      std::vector<std::string_view> views(words.begin(), words.end());
      granted = scopes_from_words(views).value_or(kScopeNone);
    }
    if (pairing.approve(granted)) {
      save_tokens(tokens, options.state);
      std::printf("[device] Approved \"%s\" with %s permission.\n", pending->client_name.c_str(),
                  scopes_to_string(granted).c_str());
    } else {
      std::puts("[device] Approval refused (scopes must be within the request).");
    }
  } else if (command == "deny") {
    std::puts(pairing.deny() ? "[device] Denied." : "[device] Nothing to deny.");
  } else if (command == "pending") {
    const auto pending = pairing.pending();
    if (pending) {
      std::printf("[device] \"%s\" asks for %s. Type approve [read|write...] or deny.\n",
                  pending->client_name.c_str(),
                  scopes_to_string(pending->requested_scopes).c_str());
    } else {
      std::puts("[device] No request waiting.");
    }
  } else if (command == "tokens") {
    if (tokens.list().empty()) {
      std::puts("[device] No paired agents.");
    }
    for (const TokenRecord& record : tokens.list()) {
      std::printf("[device] %s  %-24s %s\n", record.id.c_str(), record.client_name.c_str(),
                  scopes_to_string(record.scopes).c_str());
    }
  } else if (command == "revoke") {
    std::string id;
    in >> id;
    if (tokens.revoke(id)) {
      save_tokens(tokens, options.state);
      std::printf("[device] Revoked %s.\n", id.c_str());
    } else {
      std::puts("[device] No such token id.");
    }
  } else if (command == "quit") {
    running = false;
  } else if (!command.empty()) {
    std::puts(
        "[device] Commands: pair, pending, approve [read|write...], deny, tokens, "
        "revoke <id>, portal, portal-off, portal-status, idle [minutes], quit");
  }
  std::fflush(stdout);
}

}  // namespace

int main(int argc, char** argv) {
  Options options;
  if (!parse_options(argc, argv, options)) {
    std::fprintf(stderr,
                 "usage: pbsim [--host 127.0.0.1] [--port 8765] [--card DIR] [--state FILE] "
                 "[--advertise HOST] [--portal-page FILE] [--max-header-bytes N] "
                 "[--idle-stop-s N] [--idle-stop-minutes N] [--clock YYYY-MM-DDTHH:MM]\n");
    return 2;
  }
  fixed_clock = options.clock;
  std::signal(SIGPIPE, SIG_IGN);
  setvbuf(stdout, nullptr, _IOLBF, 0);

  OsRandom random;
  SteadyClock clock;
  TokenStore tokens(random, clock);
  if (fs::exists(options.state)) {
    std::ifstream in(options.state, std::ios::binary);
    std::string json(16 * 1024, '\0');
    in.read(json.data(), static_cast<std::streamsize>(json.size()));
    json.resize(static_cast<std::size_t>(in.gcount()));
    if (!tokens.from_json(json)) {
      std::fprintf(stderr, "error: cannot read token state %s\n", options.state.c_str());
      return 2;
    }
  }
  PairingManager pairing(tokens, random, clock);
  pb::memory::FolderNoteStore store(options.card);
  pb::memory::MemoryEngine memory(store, random);
  const pb::memory::RebuildReport indexed = memory.rebuild();
  McpServer server{ServerInfo{}};
  register_notebook_tools(server, memory);
  pb::memory::register_memory_tools(server, memory);
  // The firmware registers these too (PocketBrainService): the same nine tools here.
  pb::memory::register_habit_tools(server, memory, local_now);
  const fs::path identity_file = options.state.parent_path() / "identity.pem";
  pb::tls::Identity identity;
  std::string tls_error;
  pbsim::TlsServer tls;
  if (!load_or_create_identity(identity_file, random, options.advertise, identity, tls_error) ||
      !tls.init(random, identity, tls_error)) {
    std::fprintf(stderr, "error: TLS identity: %s\n", tls_error.c_str());
    return 2;
  }
  options.pin = identity.pin;
  DeviceConfig config;
  config.host = options.advertise;
  config.port = options.port;
  config.tls_pin = identity.pin;
  HttpService http(server, tokens, pairing, config);
  pb::mcp::AuthRateLimiter limiter(clock);
  http.set_rate_limiter(&limiter);

  // The web portal: its own door, its own session, its own back-off.
  pb::portal::PortalAuth portal_auth(random, clock);
  pb::portal::PortalConfig portal_config;
  const std::string port_text = ":" + std::to_string(options.port);
  portal_config.guard.hosts = {options.advertise + port_text, "localhost" + port_text,
                               "127.0.0.1" + port_text, "pocketbrain.local" + port_text};
  portal_config.firmware = "pbsim";
  pb::portal::PortalService portal(portal_auth, store, store, portal_config);
  pb::mcp::AuthRateLimiter portal_limiter(clock);
  portal.set_rate_limiter(&portal_limiter);
  // The same adapter as on the reader: one entry of the index follows each write.
  pb::portal::EngineIndexer portal_indexer(memory);
  portal.set_indexer(&portal_indexer);
  FolderRemover portal_remover(options.card);
  portal.set_remover(&portal_remover);
  portal.set_local_clock(local_now);
  // --idle-stop-minutes is the reader's setting and goes through the reader's rule;
  // --idle-stop-s is a raw time, for tests that cannot wait 15 minutes.
  pb::portal::IdleStop idle(
      clock,
      options.idle_minutes_given
          ? pb::portal::idle_stop_ms(pb::portal::idle_stop_minutes_or_default(options.idle_minutes))
          : options.idle_stop_s * 1000);
  portal.set_idle_stop(&idle);
  tell_agents(server, idle);
  if (options.portal_page == "@firmware") {
    portal.set_page(pb::portal::page_from_embedded(pb::portal::kEmbeddedPage));
  } else if (!options.portal_page.empty()) {
    std::ifstream page_in(options.portal_page, std::ios::binary);
    std::stringstream page_text;
    page_text << page_in.rdbuf();
    if (!page_in || page_text.str().empty()) {
      std::fprintf(stderr, "error: cannot read portal page %s\n", options.portal_page.c_str());
      return 2;
    }
    portal.set_page(pb::portal::page_from_html(page_text.str()));
  }

  const int listener = ::socket(AF_INET, SOCK_STREAM, 0);
  if (listener < 0) {
    std::perror("error: socket");
    return 2;
  }
  const int yes = 1;
  ::setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(options.port);
  if (::inet_pton(AF_INET, options.host.c_str(), &address.sin_addr) != 1 ||
      ::bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof address) != 0 ||
      ::listen(listener, 8) != 0) {
    std::fprintf(stderr, "error: cannot listen on %s:%u: %s\n", options.host.c_str(), options.port,
                 std::strerror(errno));
    return 2;
  }
  std::printf("pbsim: Pocket Brain simulator listening on https://%s:%u (MCP at /mcp)\n",
              options.host.c_str(), options.port);
  std::printf("pbsim: certificate pin sha256//%s (identity in %s)\n", identity.pin.c_str(),
              identity_file.c_str());
  // What the reader's Web portal screen shows for a person to compare with the browser's
  // certificate viewer (D-041).
  std::string fingerprint;
  std::string fingerprint_error;
  if (pb::tls::certificate_fingerprint(identity.cert_pem, fingerprint, fingerprint_error)) {
    std::puts(
        "pbsim: certificate SHA-256 fingerprint, as a browser shows it and as the reader's "
        "screen does:");
    for (const std::string& line : pb::tls::fingerprint_lines(fingerprint, 8)) {
      std::printf("pbsim:   %s\n", line.c_str());
    }
  }
  std::printf("pbsim: card folder %s, %zu note(s) indexed, %zu skipped, %zu paired agent(s).\n",
              options.card.c_str(), indexed.indexed, indexed.skipped, tokens.list().size());
  std::printf("pbsim: web portal at https://%s:%u/portal (%s), type `portal` for a sign-in code.\n",
              options.advertise.c_str(), options.port,
              options.portal_page.empty() ? "no page given" : "page loaded");
  std::printf("pbsim: automatic stop: %s.\n", idle_stop_shown(idle).c_str());
  if (options.clock) {
    std::printf("pbsim: clock fixed at %04d-%02d-%02d %02d:%02d.\n", options.clock->year,
                options.clock->month, options.clock->day, options.clock->hour,
                options.clock->minute);
  }
  std::puts("pbsim: type `help` for device commands.");

  bool running = true;
  bool stdin_open = true;
  while (running) {
    if (idle.due()) {
      std::printf("[device] Nothing asked for %llu s: the server and Wi-Fi stop.\n",
                  static_cast<unsigned long long>(idle.timeout_ms() / 1000));
      break;
    }
    pollfd fds[2] = {{listener, POLLIN, 0}, {STDIN_FILENO, POLLIN, 0}};
    const nfds_t count = stdin_open ? 2 : 1;
    if (::poll(fds, count, 1000) < 0) {
      if (errno == EINTR) {
        continue;
      }
      break;
    }
    if (stdin_open && (fds[1].revents & (POLLIN | POLLHUP)) != 0) {
      std::string line;
      if (std::getline(std::cin, line)) {
        idle.activity();  // a key press on the device
        device_command(line, tokens, pairing, portal_auth, idle, server, options, running);
      } else {
        stdin_open = false;  // keep serving without a terminal
      }
    }
    if ((fds[0].revents & POLLIN) != 0) {
      sockaddr_in peer{};
      socklen_t peer_size = sizeof peer;
      const int client = ::accept(listener, reinterpret_cast<sockaddr*>(&peer), &peer_size);
      if (client < 0) {
        continue;
      }
      char peer_text[INET_ADDRSTRLEN] = "?";
      ::inet_ntop(AF_INET, &peer.sin_addr, peer_text, sizeof peer_text);
      timeval timeout{2, 0};
      ::setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
      ::setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof timeout);
      pbsim::TlsStream stream(tls, client);
      std::string handshake_error;
      if (!stream.handshake(handshake_error)) {
        std::printf("[tls] handshake refused from %s: %s\n", peer_text, handshake_error.c_str());
        ::close(client);
        continue;
      }
      HttpRequest request;
      request.client = peer_text;
      HttpResponse response;
      std::size_t header_bytes = 0;
      if (!read_request(stream, request, header_bytes)) {
        response.status = 400;
        response.body = "{\"error\":\"bad_request\"}";
      } else if (options.max_header_bytes != 0 && header_bytes > options.max_header_bytes) {
        response.status = 431;
        response.body = "{\"error\":\"headers_too_large\"}";
      } else if (pb::portal::PortalService::owns(request.path)) {
        response = portal.handle(request);
      } else {
        response = http.handle(request);
        if (request.path == "/mcp" && request.method == "POST" && response.status == 200) {
          idle.activity();  // an agent with a valid token is at work
        }
      }
      stream.write_all(serialize(response));
      stream.close_notify();
      ::close(client);
      std::printf("[http] %s %s -> %d\n", request.method.c_str(), request.path.c_str(),
                  response.status);
      if (pb::portal::PortalService::owns(request.path)) {
        std::printf("[portal] request headers: %zu bytes\n", header_bytes);
      }
      const auto pending = pairing.pending();
      if (request.path == "/pair" && response.status == 202 && pending) {
        std::printf("[device] \"%s\" asks for %s. Type approve [read|write...] or deny.\n",
                    pending->client_name.c_str(),
                    scopes_to_string(pending->requested_scopes).c_str());
      }
    }
  }
  ::close(listener);
  return 0;
}
