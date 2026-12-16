// SPDX-License-Identifier: MIT
#include "pb/mcp/pairing.hpp"

#include <array>
#include <string>
#include <utility>

namespace pb::mcp {

PairingStart PairingManager::start() {
  if (issued_) {
    tokens_.revoke(issued_->record.id);  // a token nobody collected never stays valid
  }
  reset();
  std::array<std::uint8_t, 5> code_bytes{};
  random_.fill(code_bytes.data(), code_bytes.size());
  code_ = base32_encode(code_bytes.data(), code_bytes.size());
  state_ = State::WaitingForAgent;
  deadline_ms_ = clock_.now_ms() + kPairingWindowMs;
  return PairingStart{code_, deadline_ms_};
}

void PairingManager::cancel() {
  if (issued_) {
    tokens_.revoke(issued_->record.id);
  }
  reset();
}

void PairingManager::reset() {
  state_ = State::Idle;
  code_.clear();
  request_id_.clear();
  client_name_.clear();
  requested_scopes_ = kScopeNone;
  issued_.reset();
  deadline_ms_ = 0;
  attempts_ = 0;
}

void PairingManager::expire_if_needed() {
  if (state_ != State::Idle && clock_.now_ms() >= deadline_ms_) {
    cancel();
  }
}

bool PairingManager::active() const {
  return state_ != State::Idle && clock_.now_ms() < deadline_ms_;
}

std::optional<PendingApproval> PairingManager::pending() const {
  if (state_ != State::WaitingForOwner || clock_.now_ms() >= deadline_ms_) {
    return std::nullopt;
  }
  return PendingApproval{client_name_, requested_scopes_};
}

bool PairingManager::approve(std::uint8_t granted_scopes) {
  expire_if_needed();
  if (state_ != State::WaitingForOwner || granted_scopes == kScopeNone ||
      (granted_scopes & ~requested_scopes_) != 0) {
    return false;
  }
  issued_ = tokens_.issue(client_name_, granted_scopes);
  if (!issued_) {
    reset();
    return false;
  }
  state_ = State::Approved;
  deadline_ms_ = clock_.now_ms() + kTokenPickupWindowMs;
  return true;
}

bool PairingManager::deny() {
  expire_if_needed();
  if (state_ != State::WaitingForOwner) {
    return false;
  }
  state_ = State::Denied;
  deadline_ms_ = clock_.now_ms() + kTokenPickupWindowMs;  // lets the agent learn the answer
  return true;
}

PairingRequestResult PairingManager::request(std::string_view code, std::string_view client_name,
                                             std::uint8_t requested_scopes) {
  PairingRequestResult result;
  const bool was_active = state_ != State::Idle;
  expire_if_needed();
  if (state_ == State::Idle) {
    result.error = was_active ? PairingRequestError::Expired : PairingRequestError::NoSession;
    return result;
  }
  if (state_ != State::WaitingForAgent) {
    result.error = PairingRequestError::AlreadyRequested;
    return result;
  }
  if (!constant_time_equal(code, code_)) {
    if (++attempts_ >= kMaxPairingAttempts) {
      reset();
    }
    result.error = PairingRequestError::WrongCode;
    return result;
  }
  const std::string name = sanitize_client_name(client_name);
  if (name.empty()) {
    result.error = PairingRequestError::BadName;
    return result;
  }
  if (requested_scopes == kScopeNone || (requested_scopes & ~(kScopeRead | kScopeWrite)) != 0) {
    result.error = PairingRequestError::BadScopes;
    return result;
  }
  std::array<std::uint8_t, 10> id_bytes{};
  random_.fill(id_bytes.data(), id_bytes.size());
  request_id_ = "pr_" + base32_encode(id_bytes.data(), id_bytes.size());
  client_name_ = name;
  requested_scopes_ = requested_scopes;
  state_ = State::WaitingForOwner;
  result.request_id = request_id_;
  return result;
}

PairingPoll PairingManager::poll(std::string_view request_id) {
  PairingPoll result;
  const bool known = !request_id_.empty() && constant_time_equal(request_id, request_id_);
  if (!known) {
    return result;  // Unknown
  }
  if (clock_.now_ms() >= deadline_ms_) {
    cancel();
    result.status = PairingStatus::Expired;
    return result;
  }
  switch (state_) {
    case State::WaitingForOwner:
      result.status = PairingStatus::Pending;
      break;
    case State::Approved:
      result.status = PairingStatus::Approved;
      result.token = std::move(issued_);
      issued_.reset();
      reset();  // the token is delivered once; later polls are Unknown
      break;
    case State::Denied:
      result.status = PairingStatus::Denied;
      reset();
      break;
    case State::Idle:
    case State::WaitingForAgent:
      break;
  }
  return result;
}

std::string_view describe(PairingRequestError error) noexcept {
  switch (error) {
    case PairingRequestError::None:
      return "ok";
    case PairingRequestError::NoSession:
      return "pairing is not open: choose Pair agent on the device first";
    case PairingRequestError::Expired:
      return "the pairing code expired: start pairing again on the device";
    case PairingRequestError::WrongCode:
      return "wrong pairing code";
    case PairingRequestError::AlreadyRequested:
      return "this pairing code was already used";
    case PairingRequestError::BadName:
      return "client_name is missing or not printable";
    case PairingRequestError::BadScopes:
      return "scopes must be a list of \"read\" and/or \"write\"";
  }
  return "unknown error";
}

std::string pairing_qr_payload(std::string_view host, std::uint16_t port, std::string_view code,
                               std::string_view pin) {
  std::string out = "pocketbrain://pair?host=";
  out += host;
  out += "&port=";
  out += std::to_string(port);
  out += "&code=";
  out += code;
  if (!pin.empty()) {
    out += "&pin=";
    out += pin;
  }
  return out;
}

}  // namespace pb::mcp
