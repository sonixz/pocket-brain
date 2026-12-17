// SPDX-License-Identifier: MIT
#include "pb/mcp/tokens.hpp"

#include <ArduinoJson.h>

#include <algorithm>
#include <array>
#include <utility>

namespace pb::mcp {
namespace {

bool is_hex64(std::string_view text) {
  if (text.size() != 64) {
    return false;
  }
  return std::all_of(text.begin(), text.end(),
                     [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

}  // namespace

std::string scopes_to_string(std::uint8_t scopes) {
  std::string out;
  if ((scopes & kScopeRead) != 0) {
    out += "read";
  }
  if ((scopes & kScopeWrite) != 0) {
    out += out.empty() ? "write" : " write";
  }
  if ((scopes & kScopeHabits) != 0) {
    out += out.empty() ? "habits" : " habits";
  }
  return out.empty() ? "none" : out;
}

std::optional<std::uint8_t> scopes_from_words(const std::vector<std::string_view>& words) {
  std::uint8_t scopes = kScopeNone;
  for (std::string_view word : words) {
    if (word == "read") {
      scopes = static_cast<std::uint8_t>(scopes | kScopeRead);
    } else if (word == "write") {
      scopes = static_cast<std::uint8_t>(scopes | kScopeWrite);
    } else if (word == "habits") {
      scopes = static_cast<std::uint8_t>(scopes | kScopeHabits);
    } else {
      return std::nullopt;
    }
  }
  return scopes;
}

std::string sanitize_client_name(std::string_view name) {
  std::string out;
  for (char c : name) {
    if (c >= 0x20 && c < 0x7F && out.size() < kMaxClientNameBytes) {
      out.push_back(c);
    }
  }
  const auto first = out.find_first_not_of(' ');
  if (first == std::string::npos) {
    return {};
  }
  const auto last = out.find_last_not_of(' ');
  return out.substr(first, last - first + 1);
}

std::optional<IssuedToken> TokenStore::issue(std::string_view client_name, std::uint8_t scopes) {
  const std::string name = sanitize_client_name(client_name);
  if (name.empty() || records_.size() >= kMaxTokens || scopes == kScopeNone) {
    return std::nullopt;
  }
  std::array<std::uint8_t, 32> secret{};
  random_.fill(secret.data(), secret.size());
  std::array<std::uint8_t, 5> id_bytes{};
  random_.fill(id_bytes.data(), id_bytes.size());

  IssuedToken issued;
  issued.token = std::string(kTokenPrefix) + base64url_encode(secret.data(), secret.size());
  issued.record.id = "tk_" + base32_encode(id_bytes.data(), id_bytes.size());
  issued.record.client_name = name;
  issued.record.scopes = scopes;
  issued.record.hash_hex = to_hex(Sha256::hash(issued.token));
  issued.record.created_ms = clock_.now_ms();
  records_.push_back(issued.record);
  secret.fill(0);
  return issued;
}

std::optional<Principal> TokenStore::authenticate(std::string_view bearer_token) {
  if (bearer_token.size() <= kTokenPrefix.size() ||
      bearer_token.substr(0, kTokenPrefix.size()) != kTokenPrefix) {
    return std::nullopt;
  }
  const std::string hash = to_hex(Sha256::hash(bearer_token));
  TokenRecord* match = nullptr;
  for (TokenRecord& record : records_) {
    // Compare against every record so the time does not reveal the position.
    if (constant_time_equal(record.hash_hex, hash)) {
      match = &record;
    }
  }
  if (match == nullptr) {
    return std::nullopt;
  }
  match->last_used_ms = clock_.now_ms();
  return Principal{match->id, match->client_name, match->scopes};
}

bool TokenStore::revoke(std::string_view token_id) {
  const auto it = std::find_if(records_.begin(), records_.end(),
                               [&](const TokenRecord& r) { return r.id == token_id; });
  if (it == records_.end()) {
    return false;
  }
  records_.erase(it);
  return true;
}

std::string TokenStore::to_json() const {
  JsonDocument doc;
  doc["version"] = 1;
  JsonArray tokens = doc["tokens"].to<JsonArray>();
  for (const TokenRecord& record : records_) {
    JsonObject item = tokens.add<JsonObject>();
    item["id"] = record.id;
    item["client_name"] = record.client_name;
    item["scopes"] = record.scopes;
    item["sha256"] = record.hash_hex;
    item["created_ms"] = record.created_ms;
    item["last_used_ms"] = record.last_used_ms;
  }
  std::string out;
  serializeJson(doc, out);
  return out;
}

bool TokenStore::from_json(std::string_view json) {
  records_.clear();
  JsonDocument doc;
  if (deserializeJson(doc, json.data(), json.size()) != DeserializationError::Ok) {
    return false;
  }
  if (doc["version"].as<int>() != 1 || !doc["tokens"].is<JsonArrayConst>()) {
    return false;
  }
  std::vector<TokenRecord> loaded;
  for (JsonObjectConst item : doc["tokens"].as<JsonArrayConst>()) {
    TokenRecord record;
    record.id = item["id"].as<std::string>();
    record.client_name = sanitize_client_name(item["client_name"].as<std::string>());
    record.scopes = item["scopes"].as<std::uint8_t>();
    record.hash_hex = item["sha256"].as<std::string>();
    record.created_ms = item["created_ms"].as<std::uint64_t>();
    record.last_used_ms = item["last_used_ms"].as<std::uint64_t>();
    const bool valid = record.id.rfind("tk_", 0) == 0 && !record.client_name.empty() &&
                       is_hex64(record.hash_hex) && record.scopes != kScopeNone &&
                       (record.scopes & ~kAllScopes) == 0;
    if (!valid || loaded.size() >= kMaxTokens) {
      return false;
    }
    loaded.push_back(std::move(record));
  }
  records_ = std::move(loaded);
  return true;
}

}  // namespace pb::mcp
