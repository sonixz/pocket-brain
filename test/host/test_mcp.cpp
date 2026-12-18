// Host unit tests for pb_mcp: crypto helpers, tokens, pairing, MCP server, HTTP.
// SPDX-License-Identifier: MIT
#include <ArduinoJson.h>

#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include "pb/mcp/crypto.hpp"
#include "pb/mcp/http.hpp"
#include "pb/mcp/notebook_tools.hpp"
#include "pb/mcp/pairing.hpp"
#include "pb/mcp/server.hpp"
#include "pb/mcp/tokens.hpp"
#include "pb/mcp/tunnel.hpp"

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

using namespace pb::mcp;

// Deterministic test doubles: never use these outside tests.
class CountingRandom : public RandomSource {
 public:
  void fill(std::uint8_t* out, std::size_t size) override {
    for (std::size_t i = 0; i < size; ++i) {
      out[i] = static_cast<std::uint8_t>(next_++ * 37U + 11U);
    }
  }

 private:
  unsigned next_ = 1;
};

class FakeClock : public Clock {
 public:
  [[nodiscard]] std::uint64_t now_ms() const override { return now; }
  std::uint64_t now = 1'000;
};

class MemorySink : public NoteSink {
 public:
  CaptureResult capture(std::string_view title, std::string_view body) override {
    titles.emplace_back(title);
    bodies.emplace_back(body);
    return CaptureResult{true, "Inbox/capture-test.md", {}};
  }
  std::vector<std::string> titles;
  std::vector<std::string> bodies;
};

std::string hex_of(std::string_view text) { return to_hex(Sha256::hash(text)); }

void test_sha256() {
  CHECK(hex_of("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  CHECK(hex_of("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  CHECK(hex_of("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
        "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
  Sha256 sha;
  const std::string chunk(1000, 'a');
  for (int i = 0; i < 1000; ++i) {
    sha.update(chunk);
  }
  CHECK(to_hex(sha.finish()) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

void test_encodings() {
  auto b64 = [](std::string_view s) {
    return base64url_encode(reinterpret_cast<const std::uint8_t*>(s.data()), s.size());
  };
  auto b32 = [](std::string_view s) {
    return base32_encode(reinterpret_cast<const std::uint8_t*>(s.data()), s.size());
  };
  CHECK(b64("") == "");
  CHECK(b64("f") == "Zg");
  CHECK(b64("fo") == "Zm8");
  CHECK(b64("foo") == "Zm9v");
  CHECK(b64("foobar") == "Zm9vYmFy");
  CHECK(b64("\xfb\xff") == "-_8");
  CHECK(b32("f") == "MY");
  CHECK(b32("fo") == "MZXQ");
  CHECK(b32("foo") == "MZXW6");
  CHECK(b32("foobar") == "MZXW6YTBOI");
  CHECK(constant_time_equal("abc", "abc"));
  CHECK(!constant_time_equal("abc", "abd"));
  CHECK(!constant_time_equal("abc", "abcd"));
}

void test_tokens() {
  CountingRandom random;
  FakeClock clock;
  TokenStore store(random, clock);

  CHECK(!store.issue("", kScopeRead).has_value());
  CHECK(!store.issue("agent", kScopeNone).has_value());
  const auto issued = store.issue("  Claude Code\n ", kScopeRead);
  CHECK(issued.has_value());
  if (!issued) {
    return;
  }
  CHECK(issued->token.rfind("pbt_", 0) == 0);
  CHECK(issued->token.size() == 4 + 43);
  CHECK(issued->record.client_name == "Claude Code");
  CHECK(issued->record.id.rfind("tk_", 0) == 0);

  clock.now = 5'000;
  const auto principal = store.authenticate(issued->token);
  CHECK(principal.has_value() && principal->can(kScopeRead) && !principal->can(kScopeWrite));
  CHECK(store.list().front().last_used_ms == 5'000);
  CHECK(!store.authenticate("pbt_wrong").has_value());
  CHECK(!store.authenticate("").has_value());
  CHECK(!store.authenticate(issued->record.hash_hex).has_value());  // the hash is not a token

  // Persistence keeps hashes only and survives a reload.
  const std::string json = store.to_json();
  CHECK(json.find(issued->token) == std::string::npos);
  TokenStore reloaded(random, clock);
  CHECK(reloaded.from_json(json));
  CHECK(reloaded.authenticate(issued->token).has_value());
  CHECK(!reloaded.from_json("{not json"));
  CHECK(reloaded.list().empty());
  CHECK(!reloaded.from_json(
      R"({"version":1,"tokens":[{"id":"x","client_name":"a","scopes":1,"sha256":"00"}]})"));

  // Revocation.
  CHECK(store.revoke(issued->record.id));
  CHECK(!store.authenticate(issued->token).has_value());
  CHECK(!store.revoke(issued->record.id));

  // Capacity.
  for (std::size_t i = 0; i < kMaxTokens; ++i) {
    CHECK(store.issue("agent " + std::to_string(i), kScopeRead).has_value());
  }
  CHECK(!store.issue("one too many", kScopeRead).has_value());

  const auto parsed = scopes_from_words({"read", "write"});
  CHECK(parsed.has_value() && *parsed == (kScopeRead | kScopeWrite));
  CHECK(!scopes_from_words({"admin"}).has_value());
  CHECK(scopes_to_string(kScopeRead | kScopeWrite) == "read write");
  const auto habits = scopes_from_words({"read", "habits"});
  CHECK(habits.has_value() && *habits == (kScopeRead | kScopeHabits));
  CHECK(scopes_to_string(kScopeHabits) == "habits");
  CHECK(scopes_to_string(kAllScopes) == "read write habits");
}

void test_pairing() {
  CountingRandom random;
  FakeClock clock;
  TokenStore store(random, clock);
  PairingManager pairing(store, random, clock);

  CHECK(pairing.request("ANY", "agent", kScopeRead).error == PairingRequestError::NoSession);

  // Wrong codes close the session after kMaxPairingAttempts.
  PairingStart start = pairing.start();
  CHECK(start.code.size() == 8);
  for (int i = 0; i < kMaxPairingAttempts; ++i) {
    CHECK(pairing.request("WRONG123", "agent", kScopeRead).error == PairingRequestError::WrongCode);
  }
  CHECK(pairing.request(start.code, "agent", kScopeRead).error == PairingRequestError::NoSession);

  // Happy path with an owner downgrade from read+write to read.
  start = pairing.start();
  CHECK(pairing.request(start.code, "", kScopeRead).error == PairingRequestError::BadName);
  CHECK(pairing.request(start.code, "agent", kScopeNone).error == PairingRequestError::BadScopes);
  CHECK(pairing.request(start.code, "agent", 1U << 5).error == PairingRequestError::BadScopes);
  const auto request = pairing.request(start.code, "Codex", kScopeRead | kScopeWrite);
  CHECK(request.error == PairingRequestError::None);
  CHECK(pairing.request(start.code, "other", kScopeRead).error ==
        PairingRequestError::AlreadyRequested);
  const auto shown = pairing.pending();
  CHECK(shown.has_value() && shown->client_name == "Codex");
  CHECK(pairing.poll(request.request_id).status == PairingStatus::Pending);
  CHECK(pairing.poll("pr_unknown").status == PairingStatus::Unknown);
  CHECK(!pairing.approve(kScopeNone));
  CHECK(pairing.approve(kScopeRead));
  auto first = pairing.poll(request.request_id);
  CHECK(first.status == PairingStatus::Approved && first.token.has_value());
  CHECK(pairing.poll(request.request_id).status == PairingStatus::Unknown);  // only once
  if (first.token) {
    const auto principal = store.authenticate(first.token->token);
    CHECK(principal.has_value() && !principal->can(kScopeWrite));
  }

  // The owner cannot grant more than requested.
  start = pairing.start();
  const auto read_only = pairing.request(start.code, "reader", kScopeRead);
  CHECK(!pairing.approve(kScopeRead | kScopeWrite));
  CHECK(pairing.deny());
  CHECK(pairing.poll(read_only.request_id).status == PairingStatus::Denied);

  // Codes expire.
  start = pairing.start();
  clock.now += kPairingWindowMs;
  CHECK(pairing.request(start.code, "late", kScopeRead).error == PairingRequestError::Expired);

  // A token nobody collects is revoked.
  start = pairing.start();
  const auto slow = pairing.request(start.code, "slow agent", kScopeRead);
  const std::size_t before = store.list().size();
  CHECK(pairing.approve(kScopeRead));
  CHECK(store.list().size() == before + 1);
  clock.now += kTokenPickupWindowMs;
  CHECK(pairing.poll(slow.request_id).status == PairingStatus::Expired);
  CHECK(store.list().size() == before);

  CHECK(pairing_qr_payload("pocketbrain.local", 8765, "ABCDEFGH") ==
        "pocketbrain://pair?host=pocketbrain.local&port=8765&code=ABCDEFGH");
  CHECK(pairing_qr_payload("pocketbrain.local", 8765, "ABCDEFGH", "a-b_c") ==
        "pocketbrain://pair?host=pocketbrain.local&port=8765&code=ABCDEFGH&pin=a-b_c");
}

// --- MCP server ---------------------------------------------------------------

struct ServerFixture {
  MemorySink sink;
  McpServer server{ServerInfo{}};
  Principal reader{"tk_R", "reader", kScopeRead};
  Principal writer{"tk_W", "writer", static_cast<std::uint8_t>(kScopeRead | kScopeWrite)};
  ServerFixture() { register_notebook_tools(server, sink); }

  RpcResponse call(const std::string& body, const Principal& who, std::string_view version = "",
                   std::string_view method = "", std::string_view name = "") const {
    return server.handle(RpcRequest{body, version, method, name, &who});
  }
};

JsonDocument parse(const std::string& text) {
  JsonDocument doc;
  deserializeJson(doc, text);
  return doc;
}

std::string modern(std::string_view method, std::string_view extra_params = "",
                   std::string_view version = "2026-07-28") {
  std::string body = R"({"jsonrpc":"2.0","id":7,"method":")" + std::string(method) +
                     R"(","params":{)" + std::string(extra_params);
  if (!extra_params.empty()) {
    body += ",";
  }
  body +=
      R"("_meta":{"io.modelcontextprotocol/protocolVersion":")" + std::string(version) +
      R"(","io.modelcontextprotocol/clientCapabilities":{},"io.modelcontextprotocol/clientInfo":{"name":"test","version":"1"}}}})";
  return body;
}

void test_server_legacy() {
  ServerFixture f;
  auto init = parse(
      f.call(
           R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"t","version":"1"}}})",
           f.reader)
          .body);
  CHECK(init["result"]["protocolVersion"] == "2025-11-25");
  CHECK(init["result"]["serverInfo"]["name"] == "pocket-brain");
  CHECK(init["result"]["capabilities"]["tools"].is<JsonObjectConst>());

  auto older = parse(
      f.call(
           R"({"jsonrpc":"2.0","id":"a","method":"initialize","params":{"protocolVersion":"1999-01-01"}})",
           f.reader)
          .body);
  CHECK(older["result"]["protocolVersion"] == "2025-11-25");
  CHECK(older["id"] == "a");

  const auto note = f.call(R"({"jsonrpc":"2.0","method":"notifications/initialized"})", f.reader);
  CHECK(note.http_status == 202 && note.body.empty());

  const auto ping = f.call(R"({"jsonrpc":"2.0","id":2,"method":"ping"})", f.reader, "2025-11-25");
  CHECK(ping.http_status == 200);
  auto ping_doc = parse(ping.body);
  CHECK(ping_doc["result"].is<JsonObjectConst>() && ping_doc["result"].size() == 0);

  auto list = parse(f.call(R"({"jsonrpc":"2.0","id":3,"method":"tools/list"})", f.reader).body);
  CHECK(list["result"]["tools"].size() == 1);
  CHECK(list["result"]["tools"][0]["name"] == "pb_list_places");
  CHECK(list["result"]["ttlMs"].isNull());

  auto list_w = parse(f.call(R"({"jsonrpc":"2.0","id":3,"method":"tools/list"})", f.writer).body);
  CHECK(list_w["result"]["tools"].size() == 2);

  auto unknown = parse(f.call(R"({"jsonrpc":"2.0","id":4,"method":"nope"})", f.reader).body);
  CHECK(unknown["error"]["code"] == kMethodNotFound);

  const auto bad_version =
      f.call(R"({"jsonrpc":"2.0","id":5,"method":"ping"})", f.reader, "1900-01-01");
  CHECK(bad_version.http_status == 400);
}

// The device completes the instructions with what it knows only when it runs (D-054):
// both ways of starting a session carry the text of the moment.
void test_server_instructions() {
  ServerFixture f;
  const std::string init_body =
      R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"t","version":"1"}}})";
  const std::string standing = ServerInfo{}.instructions;
  CHECK(!standing.empty() && f.server.info().instructions == standing);
  CHECK(parse(f.call(init_body, f.reader).body)["result"]["instructions"] == standing);
  CHECK(parse(f.call(modern("server/discover"), f.reader, "2026-07-28", "server/discover")
                  .body)["result"]["instructions"] == standing);

  const std::string completed = standing + " This server stops by itself after 15 minutes.";
  f.server.set_instructions(completed);
  CHECK(parse(f.call(init_body, f.reader).body)["result"]["instructions"] == completed);
  CHECK(parse(f.call(modern("server/discover"), f.reader, "2026-07-28", "server/discover")
                  .body)["result"]["instructions"] == completed);
  // Nothing else of the answer moved.
  CHECK(parse(f.call(init_body, f.reader).body)["result"]["serverInfo"]["version"] ==
        ServerInfo{}.version);
}

void test_server_modern() {
  ServerFixture f;
  const auto discover =
      f.call(modern("server/discover"), f.reader, "2026-07-28", "server/discover");
  CHECK(discover.http_status == 200);
  auto d = parse(discover.body);
  CHECK(d["result"]["resultType"] == "complete");
  CHECK(d["result"]["supportedVersions"][0] == "2026-07-28");
  CHECK(d["result"]["_meta"]["io.modelcontextprotocol/serverInfo"]["name"] == "pocket-brain");
  CHECK(d["result"]["ttlMs"].is<std::uint32_t>());

  auto list = parse(f.call(modern("tools/list"), f.reader, "2026-07-28", "tools/list").body);
  CHECK(list["result"]["tools"].size() == 1);
  CHECK(list["result"]["cacheScope"] == "private");

  // Header rules (-32020).
  auto missing = f.call(modern("tools/list"), f.reader, "", "tools/list");
  CHECK(missing.http_status == 400 && parse(missing.body)["error"]["code"] == kHeaderMismatch);
  auto wrong_method = f.call(modern("tools/list"), f.reader, "2026-07-28", "tools/call");
  CHECK(wrong_method.http_status == 400 &&
        parse(wrong_method.body)["error"]["code"] == kHeaderMismatch);
  const std::string call = modern("tools/call", R"("name":"pb_list_places","arguments":{})");
  auto no_name = f.call(call, f.reader, "2026-07-28", "tools/call");
  CHECK(no_name.http_status == 400 && parse(no_name.body)["error"]["code"] == kHeaderMismatch);

  // Version rules (-32022).
  auto unsupported =
      f.call(modern("tools/list", "", "2030-01-01"), f.reader, "2030-01-01", "tools/list");
  auto u = parse(unsupported.body);
  CHECK(unsupported.http_status == 400 && u["error"]["code"] == kUnsupportedProtocolVersion);
  CHECK(u["error"]["data"]["requested"] == "2030-01-01");
  CHECK(u["error"]["data"]["supported"][0] == "2026-07-28");

  // ping is not part of 2026-07-28.
  auto ping = f.call(modern("ping"), f.reader, "2026-07-28", "ping");
  CHECK(ping.http_status == 404 && parse(ping.body)["error"]["code"] == kMethodNotFound);

  // tools/call
  auto places = parse(f.call(call, f.reader, "2026-07-28", "tools/call", "pb_list_places").body);
  CHECK(places["result"]["isError"] == false);
  CHECK(places["result"]["structuredContent"]["places"].size() == 5);
  CHECK(places["result"]["content"][0]["type"] == "text");

  const std::string capture =
      modern("tools/call",
             R"("name":"pb_capture_note","arguments":{"text":"Buy milk","title":"Shopping"})");
  auto denied =
      parse(f.call(capture, f.reader, "2026-07-28", "tools/call", "pb_capture_note").body);
  CHECK(denied["result"]["isError"] == true);
  CHECK(f.sink.bodies.empty());
  auto written =
      parse(f.call(capture, f.writer, "2026-07-28", "tools/call", "pb_capture_note").body);
  CHECK(written["result"]["isError"] == false);
  CHECK(written["result"]["structuredContent"]["path"] == "Inbox/capture-test.md");
  CHECK(f.sink.bodies.size() == 1 && f.sink.bodies[0].find("Buy milk") != std::string::npos);
  CHECK(f.sink.bodies.size() == 1 &&
        f.sink.bodies[0].find("source: \"writer\"") != std::string::npos);

  const std::string empty_text =
      modern("tools/call", R"("name":"pb_capture_note","arguments":{"text":""})");
  auto empty =
      parse(f.call(empty_text, f.writer, "2026-07-28", "tools/call", "pb_capture_note").body);
  CHECK(empty["result"]["isError"] == true);

  const std::string unknown_tool = modern("tools/call", R"("name":"rm_rf","arguments":{})");
  auto unknown = parse(f.call(unknown_tool, f.writer, "2026-07-28", "tools/call", "rm_rf").body);
  CHECK(unknown["error"]["code"] == kInvalidParams);

  // Malformed input.
  CHECK(f.call("{", f.reader).http_status == 400);
  CHECK(parse(f.call("[]", f.reader).body)["error"]["code"] == kInvalidRequest);
  CHECK(f.call(R"({"jsonrpc":"1.0","id":1,"method":"ping"})", f.reader).http_status == 400);
}

// --- HTTP ---------------------------------------------------------------------

HttpRequest post_mcp(const std::string& body, const std::string& token) {
  HttpRequest r;
  r.method = "POST";
  r.path = "/mcp";
  r.headers = {{"content-type", "application/json"},
               {"accept", "application/json, text/event-stream"}};
  if (!token.empty()) {
    r.headers.emplace_back("authorization", "Bearer " + token);
  }
  r.body = body;
  return r;
}

void test_http() {
  CountingRandom random;
  FakeClock clock;
  TokenStore tokens(random, clock);
  PairingManager pairing(tokens, random, clock);
  MemorySink sink;
  McpServer server{ServerInfo{}};
  register_notebook_tools(server, sink);
  HttpService http(server, tokens, pairing, DeviceConfig{});
  const std::string ping = R"({"jsonrpc":"2.0","id":1,"method":"ping"})";

  auto unauthorized = http.handle(post_mcp(ping, ""));
  CHECK(unauthorized.status == 401);
  CHECK(unauthorized.header("WWW-Authenticate").find("Bearer") == 0);
  CHECK(unauthorized.body.find("/pair") != std::string::npos);
  CHECK(http.handle(post_mcp(ping, "pbt_invalid")).status == 401);

  HttpRequest get;
  get.method = "GET";
  get.path = "/mcp";
  auto not_allowed = http.handle(get);
  CHECK(not_allowed.status == 405 && not_allowed.header("Allow") == "POST");

  // Pairing over HTTP.
  const PairingStart start = pairing.start();
  HttpRequest pair;
  pair.method = "POST";
  pair.path = "/pair";
  pair.headers = {{"content-type", "application/json"}};
  pair.body = R"({"code":"WRONGWRO","client_name":"Claude Code","scopes":["read"]})";
  CHECK(http.handle(pair).status == 403);
  pair.body = R"({"code":")" + start.code + R"(","client_name":"Claude Code","scopes":["read"]})";
  auto accepted = http.handle(pair);
  CHECK(accepted.status == 202);
  const std::string poll_path = parse(accepted.body)["poll"].as<std::string>();
  HttpRequest poll;
  poll.method = "GET";
  poll.path = poll_path;
  CHECK(parse(http.handle(poll).body)["status"] == "pending");
  CHECK(pairing.approve(kScopeRead));
  auto approved = http.handle(poll);
  auto approved_doc = parse(approved.body);
  CHECK(approved.status == 200 && approved_doc["status"] == "approved");
  CHECK(approved.header("Cache-Control") == "no-store");
  const std::string token = approved_doc["token"].as<std::string>();
  CHECK(approved_doc["mcp_url"] ==
        "http://pocketbrain.local:8765/mcp");  // this test server has no TLS
  CHECK(http.handle(poll).status == 404);

  auto pong = http.handle(post_mcp(ping, token));
  CHECK(pong.status == 200 && parse(pong.body)["result"].is<JsonObjectConst>());

  auto wrong_type = post_mcp(ping, token);
  wrong_type.headers[0].second = "text/plain";
  CHECK(http.handle(wrong_type).status == 415);

  auto from_browser = post_mcp(ping, token);
  from_browser.headers.emplace_back("origin", "http://evil.example");
  CHECK(http.handle(from_browser).status == 403);

  HttpRequest well_known;
  well_known.method = "GET";
  well_known.path = "/.well-known/pocket-brain";
  auto discovery = parse(http.handle(well_known).body);
  CHECK(discovery["mcp_endpoint"] == "/mcp");
  CHECK(discovery["mcp_protocol_versions"][0] == "2026-07-28");

  CHECK(tokens.revoke(approved_doc["token_id"].as<std::string>()));
  CHECK(http.handle(post_mcp(ping, token)).status == 401);

  HttpRequest unknown;
  unknown.method = "GET";
  unknown.path = "/admin";
  CHECK(http.handle(unknown).status == 404);

  const MdnsService mdns = make_mdns_service(DeviceConfig{});
  CHECK(mdns.hostname == "pocketbrain" && mdns.service == "_pocketbrain" && mdns.port == 8765);
}

// --- Secure MCP Tunnel message layer (fixtures from openai/tunnel-client docs) --

void test_tunnel() {
  namespace t = pb::mcp::tunnel;
  CHECK(t::parse_response_timeout("15s") == 15'000U);
  CHECK(t::parse_response_timeout("250ms") == 250U);
  CHECK(t::parse_response_timeout("2m") == 120'000U);
  CHECK(t::parse_response_timeout("0s") == 0U);
  CHECK(t::parse_response_timeout("1500000us") == 1'500U);
  CHECK(!t::parse_response_timeout("").has_value());
  CHECK(!t::parse_response_timeout("5").has_value());
  CHECK(!t::parse_response_timeout("-1s").has_value());
  CHECK(!t::parse_response_timeout("1d").has_value());

  const std::string poll = R"({"commands":[
    {"request_id":"req_1","shard_token":"shard_A","command_type":"jsonrpc","channel":"main",
     "created_at":"2026-12-15T12:00:00Z","response_timeout":"30s",
     "headers":{"MCP-Protocol-Version":["2025-11-25"]},
     "jsonrpc":{"jsonrpc":"2.0","id":"rpc_1","method":"tools/list"},"future_field":1},
    {"request_id":"req_2","shard_token":"shard_B","created_at":"2026-12-15T12:00:01Z",
     "jsonrpc":{"jsonrpc":"2.0","method":"notifications/initialized"}},
    {"request_id":"req_3","shard_token":"shard_C","command_type":"session_termination",
     "created_at":"2026-12-15T12:00:02Z","headers":{"Mcp-Session-Id":["abc"]}},
    {"request_id":"req_4","shard_token":"shard_D","command_type":"teleport","created_at":"x"},
    {"request_id":"req_5","command_type":"jsonrpc","created_at":"x","jsonrpc":{}}
  ]})";
  const t::PollResult parsed = t::parse_poll_response(poll);
  CHECK(parsed.ok);
  CHECK(parsed.commands.size() == 4);  // req_5 has no shard token
  if (parsed.commands.size() != 4) {
    return;
  }
  CHECK(parsed.commands[0].type == t::CommandType::JsonRpc);
  CHECK(parsed.commands[0].response_timeout_ms == 30'000U);
  CHECK(parsed.commands[1].type == t::CommandType::JsonRpc);  // default discriminator
  CHECK(parsed.commands[1].channel == "main");
  CHECK(parsed.commands[2].type == t::CommandType::SessionTermination);
  CHECK(parsed.commands[3].type == t::CommandType::Unknown);
  CHECK(!t::parse_poll_response("nope").ok);
  CHECK(!t::parse_poll_response("{}").ok);

  ServerFixture f;
  const Principal tunnel{"tk_TUNNEL", "OpenAI tunnel", kScopeRead};
  const t::Response list = t::handle_command(f.server, tunnel, parsed.commands[0]);
  CHECK(list.send && list.shard_token == "shard_A");
  auto body = parse(list.body_json);
  CHECK(body["request_id"] == "req_1");
  CHECK(body["channel"] == "main");
  CHECK(body["resp_code"] == 200);
  CHECK(body["resp_type"] == "jsonrpc_response");
  CHECK(body["resp_json"]["id"] == "rpc_1");
  CHECK(body["resp_json"]["result"]["tools"].size() == 1);
  CHECK(body["resp_headers"]["Content-Type"][0] == "application/json");
  CHECK(body["shard_token"].isNull());  // the token travels in a header only

  auto ack = parse(t::handle_command(f.server, tunnel, parsed.commands[1]).body_json);
  CHECK(ack["resp_type"] == "notify_ack" && ack["resp_code"] == 202);
  CHECK(ack["resp_json"].isNull());

  auto end = parse(t::handle_command(f.server, tunnel, parsed.commands[2]).body_json);
  CHECK(end["resp_type"] == "session_termination_response" && end["resp_code"] == 204);

  CHECK(!t::handle_command(f.server, tunnel, parsed.commands[3]).send);

  // A stateless 2026-07-28 request without forwarded MCP headers still works.
  t::Command modern_call;
  modern_call.type = t::CommandType::JsonRpc;
  modern_call.request_id = "req_6";
  modern_call.shard_token = "shard_E";
  modern_call.jsonrpc_json = modern("tools/call", R"("name":"pb_list_places","arguments":{})");
  auto called = parse(t::handle_command(f.server, tunnel, modern_call).body_json);
  CHECK(called["resp_json"]["result"]["isError"] == false);

  const auto headers = t::control_plane_headers("sk-test-placeholder", "0.2.0");
  CHECK(headers.size() == 4 && headers[0].second == "Bearer sk-test-placeholder");
  CHECK(t::poll_path("tun_1", 25, 15000) == "/v1/tunnels/tun_1/poll?limit=25&timeout_ms=15000");
}

}  // namespace

void test_rate_limit() {
  FakeClock clock;
  AuthRateLimiter limiter(clock);
  for (std::uint32_t i = 0; i + 1 < AuthRateLimiter::kFreeFailures; ++i) {
    limiter.record_failure("10.0.0.9");
  }
  CHECK(limiter.retry_after_ms("10.0.0.9") == 0);
  limiter.record_failure("10.0.0.9");  // fifth failure: one second
  CHECK(limiter.retry_after_ms("10.0.0.9") == 1000);
  CHECK(limiter.retry_after_ms("10.0.0.8") == 0);  // other clients unaffected
  limiter.record_failure("10.0.0.9");
  CHECK(limiter.retry_after_ms("10.0.0.9") == 2000);  // doubles
  for (int i = 0; i < 40; ++i) {
    limiter.record_failure("10.0.0.9");
  }
  CHECK(limiter.retry_after_ms("10.0.0.9") == AuthRateLimiter::kMaxDelayMs);  // capped
  clock.now += AuthRateLimiter::kMaxDelayMs;
  CHECK(limiter.retry_after_ms("10.0.0.9") == 0);
  limiter.record_success("10.0.0.9");
  CHECK(limiter.tracked() == 0);
  for (int i = 0; i < 100; ++i) {
    limiter.record_failure("10.1.0." + std::to_string(i));
  }
  CHECK(limiter.tracked() == AuthRateLimiter::kMaxClients);  // bounded table

  // Through HttpService: bad tokens lead to 429 with Retry-After; others still served.
  CountingRandom random;
  TokenStore tokens(random, clock);
  PairingManager pairing(tokens, random, clock);
  MemorySink sink;
  McpServer server{ServerInfo{}};
  register_notebook_tools(server, sink);
  DeviceConfig config;
  config.tls_pin = "PIN=";
  HttpService http(server, tokens, pairing, config);
  AuthRateLimiter http_limiter(clock);
  http.set_rate_limiter(&http_limiter);
  const std::string ping = R"({"jsonrpc":"2.0","id":1,"method":"ping"})";
  HttpRequest bad = post_mcp(ping, "pbt_wrong");
  bad.client = "192.168.1.66";
  for (std::uint32_t i = 0; i < AuthRateLimiter::kFreeFailures; ++i) {
    CHECK(http.handle(bad).status == 401);
  }
  const HttpResponse blocked = http.handle(bad);
  CHECK(blocked.status == 429 && blocked.header("Retry-After") == "1");
  HttpRequest pair_attempt;
  pair_attempt.method = "POST";
  pair_attempt.path = "/pair";
  pair_attempt.client = bad.client;
  pair_attempt.headers.emplace_back("content-type", "application/json");
  pair_attempt.body = R"({"code":"AAAAAAAA","client_name":"x","scopes":["read"]})";
  CHECK(http.handle(pair_attempt).status == 429);  // pairing is limited too
  HttpRequest other = post_mcp(ping, "pbt_wrong");
  other.client = "192.168.1.67";
  CHECK(http.handle(other).status == 401);

  HttpRequest well_known;
  well_known.method = "GET";
  well_known.path = "/.well-known/pocket-brain";
  const std::string discovery = http.handle(well_known).body;
  CHECK(discovery.find("\"tls_pin\":\"sha256//PIN=\"") != std::string::npos);
  CHECK(discovery.find("\"scheme\":\"https\"") != std::string::npos);
}

int main() {
  test_sha256();
  test_encodings();
  test_tokens();
  test_pairing();
  test_server_legacy();
  test_server_instructions();
  test_server_modern();
  test_http();
  test_tunnel();
  test_rate_limit();
  std::printf("%d checks, %d failures\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
