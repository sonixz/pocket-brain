// Pocket Brain firmware skeleton (Loop 002): links the core and the MCP
// service (pb_mcp) with the Arduino WebServer and mDNS so the real flash and
// RAM cost can be measured. Wi-Fi starts only when PB_WIFI_SSID is defined at
// build time; the default build opens no network.
// This firmware has never been uploaded: do not upload it without the owner's
// explicit authorisation and a tested restore procedure.
// SPDX-License-Identifier: MIT
#include <Arduino.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_random.h>

#include <memory>

#include "pb/mcp/http.hpp"
#include "pb/mcp/notebook_tools.hpp"
#include "pb/note_path.hpp"

namespace {

class EspRandom : public pb::mcp::RandomSource {
 public:
  // Hardware RNG; true random once the RF subsystem (Wi-Fi) is running.
  void fill(std::uint8_t* out, std::size_t size) override { esp_fill_random(out, size); }
};

class MillisClock : public pb::mcp::Clock {
 public:
  [[nodiscard]] std::uint64_t now_ms() const override { return millis(); }
};

// Placeholder until the microSD notebook is wired: refuses captures.
class NoCardSink : public pb::mcp::NoteSink {
 public:
  pb::mcp::CaptureResult capture(std::string_view, std::string_view) override {
    return pb::mcp::CaptureResult{false, {}, "no microSD notebook mounted"};
  }
};

EspRandom g_random;
MillisClock g_clock;
NoCardSink g_sink;
pb::mcp::TokenStore g_tokens(g_random, g_clock);
pb::mcp::PairingManager g_pairing(g_tokens, g_random, g_clock);
pb::mcp::McpServer g_mcp{pb::mcp::ServerInfo{}};
std::unique_ptr<pb::mcp::HttpService> g_http;
std::unique_ptr<WebServer> g_web;

#ifdef PB_WIFI_SSID
const char* kCollectedHeaders[] = {"Authorization",        "Content-Type", "Accept",  "Origin",
                                   "MCP-Protocol-Version", "Mcp-Method",   "Mcp-Name"};

void serve() {
  pb::mcp::HttpRequest request;
  request.method = g_web->method() == HTTP_POST  ? "POST"
                   : g_web->method() == HTTP_GET ? "GET"
                                                 : "OTHER";
  request.path = g_web->uri().c_str();
  for (const char* name : kCollectedHeaders) {
    if (g_web->hasHeader(name)) {
      String lower = name;
      lower.toLowerCase();
      request.headers.emplace_back(lower.c_str(), g_web->header(name).c_str());
    }
  }
  if (g_web->hasArg("plain")) {
    request.body = g_web->arg("plain").c_str();
  }
  const pb::mcp::HttpResponse response = g_http->handle(request);
  std::string content_type = "application/json";
  for (const auto& [name, value] : response.headers) {
    if (name == "Content-Type") {
      content_type = value;
    } else {
      g_web->sendHeader(name.c_str(), value.c_str());
    }
  }
  g_web->send(response.status, content_type.c_str(), response.body.c_str());
}
#endif

}  // namespace

void setup() {
  Serial.begin(115200);
  const pb::PathCheck check = pb::validate_note_path("Inbox/hello.md");
  Serial.printf("Pocket Brain skeleton - core self-check: %s\n", check.ok() ? "ok" : "failed");

  pb::mcp::register_notebook_tools(g_mcp, g_sink);
  pb::mcp::DeviceConfig config;
  g_http = std::make_unique<pb::mcp::HttpService>(g_mcp, g_tokens, g_pairing, config);
  Serial.printf("MCP service ready: %u tools, free heap %u, free PSRAM %u\n",
                static_cast<unsigned>(g_mcp.tools().size()),
                static_cast<unsigned>(ESP.getFreeHeap()),
                static_cast<unsigned>(ESP.getFreePsram()));

#ifdef PB_WIFI_SSID
  WiFi.mode(WIFI_STA);
  WiFi.begin(PB_WIFI_SSID, PB_WIFI_PASSWORD);
  g_web = std::make_unique<WebServer>(config.port);
  g_web->collectHeaders(kCollectedHeaders, sizeof kCollectedHeaders / sizeof kCollectedHeaders[0]);
  g_web->onNotFound(serve);
  g_web->begin();
  const pb::mcp::MdnsService mdns = pb::mcp::make_mdns_service(config);
  if (MDNS.begin(mdns.hostname.c_str())) {
    MDNS.addService(mdns.service.c_str(), mdns.protocol.c_str(), mdns.port);
    for (const auto& [key, value] : mdns.txt) {
      MDNS.addServiceTxt(mdns.service.c_str(), mdns.protocol.c_str(), key.c_str(), value.c_str());
    }
  }
#endif
}

void loop() {
  if (g_web) {
    g_web->handleClient();
  }
  delay(2);
}
