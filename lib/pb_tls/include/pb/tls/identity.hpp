// Pocket Brain TLS: the device's own identity (key + self-signed certificate).
// SPDX-License-Identifier: MIT
//
// Each device makes one EC P-256 key and a self-signed certificate the first
// time it runs, and keeps them. Agents trust exactly that device by pinning the
// SHA-256 of its public key (SPKI), which the device shows in the pairing QR
// code. No certificate authority is involved. Built on mbedTLS 3.6, the same
// library ESP-IDF ships, so host tests exercise the device code path.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "pb/mcp/crypto.hpp"

namespace pb::tls {

struct Identity {
  std::string key_pem;   // private key: never logged, never sent
  std::string cert_pem;  // self-signed certificate, public
  std::string pin;       // base64 SHA-256 of the SubjectPublicKeyInfo (curl: "sha256//" + pin)
};

struct IdentityOptions {
  std::string common_name = "pocketbrain.local";
  std::vector<std::string> dns_names = {"pocketbrain.local"};
  // Fixed validity: the device has no trusted clock, and pinning replaces date checks.
  std::string not_before = "20260101000000";
  std::string not_after = "20451231235959";
};

// Generates a fresh identity. Returns false and sets `error` on failure.
bool generate_identity(pb::mcp::RandomSource& random, const IdentityOptions& options, Identity& out,
                       std::string& error);

// Checks that `key_pem` and `cert_pem` belong together and recomputes the pin.
bool load_identity(pb::mcp::RandomSource& random, std::string_view key_pem,
                   std::string_view cert_pem, Identity& out, std::string& error);

// Base64 SHA-256 of the certificate's SubjectPublicKeyInfo.
bool spki_pin(std::string_view cert_pem, std::string& pin, std::string& error);

// "sha256//<pin>" as curl --pinnedpubkey expects it.
std::string curl_pin(std::string_view pin);

// The pin in URL-safe base64 without padding, for the pairing QR payload.
std::string pin_for_url(std::string_view pin);

}  // namespace pb::tls
