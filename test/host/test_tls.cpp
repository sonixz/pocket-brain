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
      // And the fingerprint is the one a browser shows: OpenSSL prints it with colons.
      std::string openssl_print =
          run(std::string("openssl x509 -in ") + path + " -noout -fingerprint -sha256");
      const std::size_t equals = openssl_print.find('=');
      CHECK(equals != std::string::npos);
      std::string openssl_hex;
      for (std::size_t i = equals == std::string::npos ? 0 : equals + 1; i < openssl_print.size();
           ++i) {
        if (openssl_print[i] != ':') {
          openssl_hex.push_back(openssl_print[i]);
        }
      }
      std::string fingerprint;
      CHECK(pb::tls::certificate_fingerprint(id.cert_pem, fingerprint, error));
      CHECK(openssl_hex == fingerprint);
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

// The bytes between the PEM's first and last lines, decoded from base64 by hand.
std::string pem_body(const std::string& pem) {
  static const std::string kAlphabet =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  const std::size_t begin = pem.find('\n', pem.find("-----BEGIN CERTIFICATE-----"));
  const std::size_t end = pem.find("-----END CERTIFICATE-----");
  if (begin == std::string::npos || end == std::string::npos || end < begin) {
    return {};
  }
  std::string out;
  unsigned buffer = 0;
  int bits = 0;
  for (std::size_t i = begin; i < end; ++i) {
    const std::size_t value = kAlphabet.find(pem[i]);
    if (value == std::string::npos) {
      continue;  // line ends and padding
    }
    buffer = (buffer << 6) | static_cast<unsigned>(value);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out.push_back(static_cast<char>((buffer >> bits) & 0xFFU));
    }
  }
  return out;
}

std::string upper(std::string text) {
  for (char& c : text) {
    if (c >= 'a' && c <= 'f') {
      c = static_cast<char>(c - 'a' + 'A');
    }
  }
  return text;
}

// The certificate's fingerprint for the reader's screen (D-041).
void test_fingerprint() {
  DeviceRandom random;
  pb::tls::IdentityOptions options;
  pb::tls::Identity id;
  pb::tls::Identity other;
  std::string error;
  CHECK(pb::tls::generate_identity(random, options, id, error));
  CHECK(pb::tls::generate_identity(random, options, other, error));

  std::string hex;
  CHECK(pb::tls::certificate_fingerprint(id.cert_pem, hex, error));
  CHECK(hex.size() == 64);
  CHECK(hex.find_first_not_of("0123456789ABCDEF") == std::string::npos);
  // It is the SHA-256 of the certificate's DER bytes, computed here another way: the PEM
  // body decoded by hand and hashed by pb_mcp's own SHA-256.
  const std::string der = pem_body(id.cert_pem);
  CHECK(!der.empty());
  CHECK(upper(pb::mcp::to_hex(pb::mcp::Sha256::hash(der))) == hex);
  // The same certificate gives the same text; another certificate gives another.
  std::string again;
  CHECK(pb::tls::certificate_fingerprint(id.cert_pem, again, error) && again == hex);
  std::string different;
  CHECK(pb::tls::certificate_fingerprint(other.cert_pem, different, error) && different != hex);
  // What is not a certificate gives nothing.
  std::string none = "left over";
  CHECK(!pb::tls::certificate_fingerprint("not a certificate", none, error) && none.empty());
  CHECK(!pb::tls::certificate_fingerprint(id.key_pem, none, error) && none.empty());

  // For the screen: groups of four, a number of groups to a line, nothing lost.
  const auto two = pb::tls::fingerprint_lines(hex, 8);
  CHECK(two.size() == 2 && two[0].size() == 39 && two[1].size() == 39);
  CHECK(two[0].substr(0, 9) == hex.substr(0, 4) + " " + hex.substr(4, 4));
  const auto four = pb::tls::fingerprint_lines(hex, 4);
  CHECK(four.size() == 4 && four[3].size() == 19);
  for (const auto& lines : {two, four, pb::tls::fingerprint_lines(hex, 0)}) {
    std::string joined;
    for (const std::string& line : lines) {
      for (const char c : line) {
        if (c != ' ') {
          joined.push_back(c);
        }
      }
    }
    CHECK(joined == hex);
  }
  CHECK(pb::tls::fingerprint_lines("", 8).empty());
  const auto odd = pb::tls::fingerprint_lines("ABCDEF", 8);
  CHECK(odd.size() == 1 && odd[0] == "ABCD EF");
}

}  // namespace

int main() {
  test_generate_and_load();
  test_pin_forms();
  test_fingerprint();
  std::printf("%d checks, %d failures\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
