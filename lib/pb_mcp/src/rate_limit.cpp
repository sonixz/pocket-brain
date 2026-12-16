// SPDX-License-Identifier: MIT
#include "pb/mcp/rate_limit.hpp"

#include <algorithm>

namespace pb::mcp {

AuthRateLimiter::Entry* AuthRateLimiter::find(std::string_view client) {
  for (Entry& e : entries_) {
    if (e.client == client) {
      return &e;
    }
  }
  return nullptr;
}

const AuthRateLimiter::Entry* AuthRateLimiter::find(std::string_view client) const {
  for (const Entry& e : entries_) {
    if (e.client == client) {
      return &e;
    }
  }
  return nullptr;
}

std::uint64_t AuthRateLimiter::retry_after_ms(std::string_view client) const {
  const Entry* e = find(client);
  const std::uint64_t now = clock_.now_ms();
  if (e == nullptr || e->blocked_until_ms <= now) {
    return 0;
  }
  return e->blocked_until_ms - now;
}

void AuthRateLimiter::record_failure(std::string_view client) {
  const std::uint64_t now = clock_.now_ms();
  // Drop entries that have been quiet for a long time.
  entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
                                [now](const Entry& e) { return now - e.last_ms > kForgetAfterMs; }),
                 entries_.end());
  Entry* e = find(client);
  if (e == nullptr) {
    if (entries_.size() >= kMaxClients) {
      entries_.erase(
          std::min_element(entries_.begin(), entries_.end(),
                           [](const Entry& a, const Entry& b) { return a.last_ms < b.last_ms; }));
    }
    entries_.push_back(Entry{std::string(client), 0, now, 0});
    e = &entries_.back();
  }
  ++e->failures;
  e->last_ms = now;
  if (e->failures >= kFreeFailures) {
    const std::uint32_t steps = std::min<std::uint32_t>(e->failures - kFreeFailures, 16);
    const std::uint64_t delay = std::min<std::uint64_t>(kBaseDelayMs << steps, kMaxDelayMs);
    e->blocked_until_ms = now + delay;
  }
}

void AuthRateLimiter::record_success(std::string_view client) {
  entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
                                [client](const Entry& e) { return e.client == client; }),
                 entries_.end());
}

}  // namespace pb::mcp
