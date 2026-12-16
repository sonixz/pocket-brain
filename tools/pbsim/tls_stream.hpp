// pbsim: TLS server side over a connected socket, with mbedTLS.
// SPDX-License-Identifier: MIT
#pragma once

#include <sys/types.h>

#include <cstddef>
#include <memory>
#include <string>

#include "pb/mcp/crypto.hpp"
#include "pb/tls/identity.hpp"

namespace pbsim {

// Shared server configuration: the device identity and a random generator.
class TlsServer {
 public:
  TlsServer();
  ~TlsServer();
  TlsServer(const TlsServer&) = delete;
  TlsServer& operator=(const TlsServer&) = delete;

  bool init(pb::mcp::RandomSource& random, const pb::tls::Identity& identity, std::string& error);

  struct Impl;
  Impl* impl() { return impl_.get(); }

 private:
  std::unique_ptr<Impl> impl_;
};

// One accepted connection. Handshake first; then read and write plaintext.
class TlsStream {
 public:
  TlsStream(TlsServer& server, int fd);
  ~TlsStream();
  TlsStream(const TlsStream&) = delete;
  TlsStream& operator=(const TlsStream&) = delete;

  bool handshake(std::string& error);
  ssize_t read(char* buffer, std::size_t size);  // <= 0 on end or error
  bool write_all(const std::string& data);
  void close_notify();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace pbsim
