// pbsim: Pocket Brain device simulator for the host.
// SPDX-License-Identifier: MIT
//
// Serves the same HttpService as the firmware will, over a real TCP socket, so
// coding agents and curl can talk MCP to it. The terminal plays the device
// screen and buttons: type `pair`, then `approve` or `deny`, `tokens`,
// `revoke <id>`, `help`, `quit`.
//
// Usage: pbsim [--host 127.0.0.1] [--port 8765] [--card DIR] [--state FILE]
//              [--advertise HOST]
// Defaults bind to 127.0.0.1 only. Tokens are never printed except in the
// one-time pairing response sent to the agent.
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
#include <sstream>
#include <string>
#include <vector>

#include "pb/mcp/http.hpp"
#include "pb/mcp/notebook_tools.hpp"
#include "pb/note_path.hpp"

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

// Writes captures as files in <card>/Inbox.
class FolderSink : public NoteSink {
 public:
  FolderSink(fs::path card, RandomSource& random) : card_(std::move(card)), random_(random) {}

  CaptureResult capture(std::string_view, std::string_view markdown) override {
    std::uint8_t suffix[3];
    random_.fill(suffix, sizeof suffix);
    char stamp[32];
    const std::time_t now = std::time(nullptr);
    std::tm utc{};
    gmtime_r(&now, &utc);
    std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &utc);
    const std::string relative =
        std::string("Inbox/capture-") + stamp + "-" + to_hex(suffix, sizeof suffix) + ".md";
    if (!pb::validate_note_path(relative).ok()) {
      return CaptureResult{false, {}, "generated name is not a valid note path"};
    }
    std::error_code ec;
    fs::create_directories(card_ / "Inbox", ec);
    const fs::path target = card_ / relative;
    const int fd = ::open(target.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd < 0) {
      return CaptureResult{false, {}, std::strerror(errno)};
    }
    const ssize_t written = ::write(fd, markdown.data(), markdown.size());
    ::close(fd);
    if (written != static_cast<ssize_t>(markdown.size())) {
      return CaptureResult{false, {}, "short write"};
    }
    return CaptureResult{true, relative, {}};
  }

 private:
  fs::path card_;
  RandomSource& random_;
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
bool read_request(int fd, HttpRequest& request) {
  std::string data;
  char buffer[4096];
  std::size_t header_end = std::string::npos;
  while ((header_end = data.find("\r\n\r\n")) == std::string::npos) {
    if (data.size() > 16 * 1024) {
      return false;
    }
    const ssize_t n = ::recv(fd, buffer, sizeof buffer, 0);
    if (n <= 0) {
      return false;
    }
    data.append(buffer, static_cast<std::size_t>(n));
  }
  std::istringstream head(data.substr(0, header_end));
  std::string line;
  std::getline(head, line);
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
      if (end == value.c_str() || parsed > HttpService::kMaxBodyBytes + 1) {
        return false;
      }
      content_length = parsed;
    }
    request.headers.emplace_back(std::move(name), std::move(value));
  }
  request.body = data.substr(header_end + 4);
  while (request.body.size() < content_length) {
    const ssize_t n = ::recv(fd, buffer, sizeof buffer, 0);
    if (n <= 0) {
      return false;
    }
    request.body.append(buffer, static_cast<std::size_t>(n));
  }
  request.body.resize(content_length);
  return true;
}

void send_all(int fd, const std::string& data) {
  std::size_t sent = 0;
  while (sent < data.size()) {
    const ssize_t n = ::send(fd, data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
    if (n <= 0) {
      return;
    }
    sent += static_cast<std::size_t>(n);
  }
}

std::string serialize(const HttpResponse& response) {
  std::string out =
      "HTTP/1.1 " + std::to_string(response.status) + " " + reason(response.status) + "\r\n";
  for (const auto& [name, value] : response.headers) {
    out += name + ": " + value + "\r\n";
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
};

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
    } else {
      return false;
    }
  }
  if (options.advertise.empty()) {
    options.advertise = options.host;
  }
  return true;
}

void save_tokens(const TokenStore& tokens, const fs::path& state) {
  const fs::path temp = state.string() + ".tmp";
  {
    std::ofstream out(temp, std::ios::trunc);
    out << tokens.to_json();
  }
  fs::permissions(temp, fs::perms::owner_read | fs::perms::owner_write);
  fs::rename(temp, state);
}

void device_command(const std::string& line, TokenStore& tokens, PairingManager& pairing,
                    const Options& options, bool& running) {
  std::istringstream in(line);
  std::string command;
  in >> command;
  if (command == "pair") {
    const PairingStart start = pairing.start();
    std::printf("[device] Pairing open for %llu s. Code: %s\n[device] QR payload: %s\n",
                static_cast<unsigned long long>(kPairingWindowMs / 1000), start.code.c_str(),
                pairing_qr_payload(options.advertise, options.port, start.code).c_str());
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
        "revoke <id>, quit");
  }
  std::fflush(stdout);
}

}  // namespace

int main(int argc, char** argv) {
  Options options;
  if (!parse_options(argc, argv, options)) {
    std::fprintf(stderr,
                 "usage: pbsim [--host 127.0.0.1] [--port 8765] [--card DIR] [--state FILE] "
                 "[--advertise HOST]\n");
    return 2;
  }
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
  FolderSink sink(options.card, random);
  McpServer server{ServerInfo{}};
  register_notebook_tools(server, sink);
  DeviceConfig config;
  config.host = options.advertise;
  config.port = options.port;
  HttpService http(server, tokens, pairing, config);

  const int listener = ::socket(AF_INET, SOCK_STREAM, 0);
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
  std::printf("pbsim: Pocket Brain simulator listening on http://%s:%u (MCP at /mcp)\n",
              options.host.c_str(), options.port);
  std::printf("pbsim: card folder %s, %zu paired agent(s). Type `help` for device commands.\n",
              options.card.c_str(), tokens.list().size());

  bool running = true;
  bool stdin_open = true;
  while (running) {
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
        device_command(line, tokens, pairing, options, running);
      } else {
        stdin_open = false;  // keep serving without a terminal
      }
    }
    if ((fds[0].revents & POLLIN) != 0) {
      const int client = ::accept(listener, nullptr, nullptr);
      if (client < 0) {
        continue;
      }
      timeval timeout{2, 0};
      ::setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
      HttpRequest request;
      HttpResponse response;
      if (read_request(client, request)) {
        response = http.handle(request);
      } else {
        response.status = 400;
        response.body = "{\"error\":\"bad_request\"}";
      }
      send_all(client, serialize(response));
      ::close(client);
      std::printf("[http] %s %s -> %d\n", request.method.c_str(), request.path.c_str(),
                  response.status);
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
