// Pocket Brain MCP: small, portable cryptographic helpers.
// SPDX-License-Identifier: MIT
//
// SHA-256 (FIPS 180-4) is used to store token hashes instead of tokens, and a
// constant-time comparison avoids timing leaks when checking them. Randomness
// comes from the platform through RandomSource (esp_fill_random on the device,
// the OS CSPRNG on the host).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace pb::mcp {

using Sha256Digest = std::array<std::uint8_t, 32>;

class Sha256 {
 public:
  Sha256() noexcept;
  void update(const std::uint8_t* data, std::size_t size) noexcept;
  void update(std::string_view text) noexcept;
  Sha256Digest finish() noexcept;

  static Sha256Digest hash(std::string_view text) noexcept;

 private:
  void compress(const std::uint8_t* block) noexcept;

  std::array<std::uint32_t, 8> state_{};
  std::array<std::uint8_t, 64> buffer_{};
  std::size_t buffered_ = 0;
  std::uint64_t total_bytes_ = 0;
};

// Lowercase hexadecimal of a byte string.
std::string to_hex(const std::uint8_t* data, std::size_t size);
std::string to_hex(const Sha256Digest& digest);

// Comparison whose duration does not depend on where the inputs differ
// (it still depends on their lengths, which are public here).
bool constant_time_equal(std::string_view a, std::string_view b) noexcept;

// RFC 4648 base64url without padding.
std::string base64url_encode(const std::uint8_t* data, std::size_t size);
// RFC 4648 base32 without padding, uppercase (easy to read on an e-ink screen).
std::string base32_encode(const std::uint8_t* data, std::size_t size);

class RandomSource {
 public:
  virtual ~RandomSource() = default;
  // Fills `size` bytes with cryptographically secure random data.
  virtual void fill(std::uint8_t* out, std::size_t size) = 0;
};

class Clock {
 public:
  virtual ~Clock() = default;
  // Monotonic milliseconds; only differences are meaningful.
  [[nodiscard]] virtual std::uint64_t now_ms() const = 0;
};

}  // namespace pb::mcp
