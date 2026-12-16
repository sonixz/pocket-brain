// SPDX-License-Identifier: MIT
#include "tls_stream.hpp"

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/error.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/pk.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <psa/crypto.h>
#include <sys/socket.h>

#include <cerrno>

namespace pbsim {
namespace {

int entropy_from(void* ctx, unsigned char* out, std::size_t size) {
  static_cast<pb::mcp::RandomSource*>(ctx)->fill(out, size);
  return 0;
}

int send_cb(void* ctx, const unsigned char* data, std::size_t size) {
  const ssize_t n = ::send(*static_cast<int*>(ctx), data, size, MSG_NOSIGNAL);
  if (n < 0) {
    return (errno == EAGAIN || errno == EWOULDBLOCK) ? MBEDTLS_ERR_SSL_TIMEOUT
                                                     : MBEDTLS_ERR_NET_SEND_FAILED;
  }
  return static_cast<int>(n);
}

int recv_cb(void* ctx, unsigned char* data, std::size_t size) {
  const ssize_t n = ::recv(*static_cast<int*>(ctx), data, size, 0);
  if (n < 0) {
    // The socket has a receive timeout: a silent client ends the connection.
    return (errno == EAGAIN || errno == EWOULDBLOCK) ? MBEDTLS_ERR_SSL_TIMEOUT
                                                     : MBEDTLS_ERR_NET_RECV_FAILED;
  }
  if (n == 0) {
    return MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY;
  }
  return static_cast<int>(n);
}

std::string describe(int code) {
  char text[96] = {0};
  mbedtls_strerror(code, text, sizeof text);
  return text;
}

}  // namespace

struct TlsServer::Impl {
  mbedtls_ctr_drbg_context drbg;
  mbedtls_ssl_config conf;
  mbedtls_x509_crt cert;
  mbedtls_pk_context key;
  Impl() {
    mbedtls_ctr_drbg_init(&drbg);
    mbedtls_ssl_config_init(&conf);
    mbedtls_x509_crt_init(&cert);
    mbedtls_pk_init(&key);
  }
  ~Impl() {
    mbedtls_pk_free(&key);
    mbedtls_x509_crt_free(&cert);
    mbedtls_ssl_config_free(&conf);
    mbedtls_ctr_drbg_free(&drbg);
  }
};

TlsServer::TlsServer() : impl_(new Impl) {}
TlsServer::~TlsServer() = default;

bool TlsServer::init(pb::mcp::RandomSource& random, const pb::tls::Identity& identity,
                     std::string& error) {
  if (psa_crypto_init() != PSA_SUCCESS) {
    error = "PSA crypto init failed";
    return false;
  }
  static constexpr unsigned char kPersonal[] = "pbsim-tls";
  int rc =
      mbedtls_ctr_drbg_seed(&impl_->drbg, entropy_from, &random, kPersonal, sizeof kPersonal - 1);
  const std::string cert = identity.cert_pem + std::string(1, '\0');
  const std::string key = identity.key_pem + std::string(1, '\0');
  if (rc == 0) {
    rc = mbedtls_x509_crt_parse(&impl_->cert, reinterpret_cast<const unsigned char*>(cert.data()),
                                cert.size());
  }
  if (rc == 0) {
    rc = mbedtls_pk_parse_key(&impl_->key, reinterpret_cast<const unsigned char*>(key.data()),
                              key.size(), nullptr, 0, mbedtls_ctr_drbg_random, &impl_->drbg);
  }
  if (rc == 0) {
    rc = mbedtls_ssl_config_defaults(&impl_->conf, MBEDTLS_SSL_IS_SERVER,
                                     MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
  }
  if (rc == 0) {
    mbedtls_ssl_conf_rng(&impl_->conf, mbedtls_ctr_drbg_random, &impl_->drbg);
    mbedtls_ssl_conf_min_tls_version(&impl_->conf, MBEDTLS_SSL_VERSION_TLS1_2);
    rc = mbedtls_ssl_conf_own_cert(&impl_->conf, &impl_->cert, &impl_->key);
  }
  if (rc != 0) {
    error = describe(rc);
    return false;
  }
  return true;
}

struct TlsStream::Impl {
  int fd;
  mbedtls_ssl_context ssl;
  explicit Impl(int socket) : fd(socket) { mbedtls_ssl_init(&ssl); }
  ~Impl() { mbedtls_ssl_free(&ssl); }
};

TlsStream::TlsStream(TlsServer& server, int fd) : impl_(new Impl(fd)) {
  mbedtls_ssl_setup(&impl_->ssl, &server.impl()->conf);
  mbedtls_ssl_set_bio(&impl_->ssl, &impl_->fd, send_cb, recv_cb, nullptr);
}

TlsStream::~TlsStream() = default;

bool TlsStream::handshake(std::string& error) {
  int rc = 0;
  while ((rc = mbedtls_ssl_handshake(&impl_->ssl)) != 0) {
    if (rc != MBEDTLS_ERR_SSL_WANT_READ && rc != MBEDTLS_ERR_SSL_WANT_WRITE) {
      error = describe(rc);
      return false;
    }
  }
  return true;
}

ssize_t TlsStream::read(char* buffer, std::size_t size) {
  for (;;) {
    const int n = mbedtls_ssl_read(&impl_->ssl, reinterpret_cast<unsigned char*>(buffer), size);
    // TLS 1.3 may deliver a session ticket message before application data.
    if (n == MBEDTLS_ERR_SSL_WANT_READ || n == MBEDTLS_ERR_SSL_WANT_WRITE ||
        n == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) {
      continue;
    }
    return n;
  }
}

bool TlsStream::write_all(const std::string& data) {
  std::size_t sent = 0;
  while (sent < data.size()) {
    const int n =
        mbedtls_ssl_write(&impl_->ssl, reinterpret_cast<const unsigned char*>(data.data()) + sent,
                          data.size() - sent);
    if (n == MBEDTLS_ERR_SSL_WANT_READ || n == MBEDTLS_ERR_SSL_WANT_WRITE) {
      continue;
    }
    if (n <= 0) {
      return false;
    }
    sent += static_cast<std::size_t>(n);
  }
  return true;
}

void TlsStream::close_notify() { mbedtls_ssl_close_notify(&impl_->ssl); }

}  // namespace pbsim
