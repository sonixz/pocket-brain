// Host unit tests for pb_tls: device identity and certificate pin.
// SPDX-License-Identifier: MIT
#include <mbedtls/oid.h>
#include <mbedtls/x509_crt.h>
#include <stdlib.h>
#include <unistd.h>

#include <array>
#include <cstdio>
#include <fstream>
#include <random>
#include <string>

#include "pb/tls/identity.hpp"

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

class DeviceRandom : public pb::mcp::RandomSource {
 public:
  void fill(std::uint8_t* out, std::size_t size) override {
    std::ifstream in("/dev/urandom", std::ios::binary);
    in.read(reinterpret_cast<char*>(out), static_cast<std::streamsize>(size));
  }
};

std::string run(const std::string& command) {
  std::string out;
  FILE* pipe = popen(command.c_str(), "r");
  if (pipe == nullptr) {
    return out;
  }
  std::array<char, 256> buffer{};
  while (std::fgets(buffer.data(), static_cast<int>(buffer.size()), pipe) != nullptr) {
    out += buffer.data();
  }
  pclose(pipe);
  while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) {
    out.pop_back();
  }
  return out;
}

void test_generate_and_load() {
  DeviceRandom random;
  pb::tls::IdentityOptions options;
  options.dns_names = {"pocketbrain.local", "localhost"};
  pb::tls::Identity id;
  std::string error;
  CHECK(pb::tls::generate_identity(random, options, id, error));
  CHECK(error.empty());
  CHECK(id.cert_pem.rfind("-----BEGIN CERTIFICATE-----", 0) == 0);
  // Split so the public-safety scan does not take the marker for a real key.
  CHECK(id.key_pem.rfind("-----BEGIN EC PRIVATE"
                         " KEY-----",
                         0) == 0);
  CHECK(id.pin.size() == 44 && id.pin.back() == '=');

  // The certificate parses, is self-signed for the right names and dates.
  mbedtls_x509_crt crt;
  mbedtls_x509_crt_init(&crt);
  const std::string pem = id.cert_pem + std::string(1, '\0');
  CHECK(mbedtls_x509_crt_parse(&crt, reinterpret_cast<const unsigned char*>(pem.data()),
                               pem.size()) == 0);
  CHECK(crt.version == 3);
  CHECK(crt.valid_from.year == 2026 && crt.valid_to.year == 2045);
  std::array<char, 256> subject{};
  mbedtls_x509_dn_gets(subject.data(), subject.size(), &crt.subject);
  CHECK(std::string(subject.data()) == "CN=pocketbrain.local, O=Pocket Brain");
  CHECK(mbedtls_x509_crt_check_extended_key_usage(&crt, MBEDTLS_OID_SERVER_AUTH,
                                                  MBEDTLS_OID_SIZE(MBEDTLS_OID_SERVER_AUTH)) == 0);
  uint32_t flags = 0;
  CHECK(mbedtls_x509_crt_verify(&crt, &crt, nullptr, "pocketbrain.local", &flags, nullptr,
                                nullptr) == 0);
  CHECK(mbedtls_x509_crt_verify(&crt, &crt, nullptr, "localhost", &flags, nullptr, nullptr) == 0);
  CHECK(mbedtls_x509_crt_verify(&crt, &crt, nullptr, "evil.example", &flags, nullptr, nullptr) !=
        0);
  mbedtls_x509_crt_free(&crt);

  // Reloading the stored identity gives the same pin.
  pb::tls::Identity loaded;
  CHECK(pb::tls::load_identity(random, id.key_pem, id.cert_pem, loaded, error));
  CHECK(loaded.pin == id.pin);
  std::string pin;
  CHECK(pb::tls::spki_pin(id.cert_pem, pin, error) && pin == id.pin);

  // A key from another identity is refused.
  pb::tls::Identity other;
  CHECK(pb::tls::generate_identity(random, options, other, error));
  CHECK(other.pin != id.pin);
  CHECK(!pb::tls::load_identity(random, other.key_pem, id.cert_pem, loaded, error));
  CHECK(error == "the private key does not match the certificate");
  CHECK(!pb::tls::load_identity(random, "garbage", id.cert_pem, loaded, error));
  CHECK(!pb::tls::spki_pin("not a certificate", pin, error));

  // The pin is the one OpenSSL computes (skipped when the openssl CLI is missing).
  if (!run("command -v openssl").empty()) {
    char path[] = "/tmp/pbtls-XXXXXX";
    const int fd = mkstemp(path);
    CHECK(fd >= 0);
    if (fd >= 0) {
      CHECK(write(fd, id.cert_pem.data(), id.cert_pem.size()) ==
            static_cast<ssize_t>(id.cert_pem.size()));
      close(fd);
      const std::string openssl_pin = run(std::string("openssl x509 -in ") + path +
                                          " -pubkey -noout | openssl pkey -pubin -outform der | "
                                          "openssl dgst -sha256 -binary | base64");
      CHECK(openssl_pin == id.pin);
      unlink(path);
    }
  } else {
    std::puts("note: openssl CLI not found, OpenSSL pin comparison skipped");
  }
}

void test_pin_forms() {
  CHECK(pb::tls::curl_pin("abc=") == "sha256//abc=");
  CHECK(pb::tls::pin_for_url("a+b/c==") == "a-b_c");
}

}  // namespace

int main() {
  test_generate_and_load();
  test_pin_forms();
  std::printf("%d checks, %d failures\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
