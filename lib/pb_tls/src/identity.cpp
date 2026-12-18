// SPDX-License-Identifier: MIT
#include "pb/tls/identity.hpp"

#include <mbedtls/base64.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/ecp.h>
#include <mbedtls/error.h>
#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>
#include <mbedtls/x509_crt.h>

#include <array>
#include <cstring>
#include <memory>

namespace pb::tls {
namespace {

constexpr std::size_t kPemBytes = 2048;
constexpr std::size_t kDerBytes = 512;

int entropy_from(void* ctx, unsigned char* out, std::size_t size) {
  static_cast<pb::mcp::RandomSource*>(ctx)->fill(out, size);
  return 0;
}

std::string describe(const char* step, int code) {
  char text[96] = {0};
  mbedtls_strerror(code, text, sizeof text);
  return std::string(step) + ": " + text;
}

// RAII holders for the mbedTLS contexts used here.
struct Drbg {
  mbedtls_ctr_drbg_context ctx;
  Drbg() { mbedtls_ctr_drbg_init(&ctx); }
  ~Drbg() { mbedtls_ctr_drbg_free(&ctx); }
  Drbg(const Drbg&) = delete;
  Drbg& operator=(const Drbg&) = delete;
  int seed(pb::mcp::RandomSource& random) {
    static constexpr unsigned char kPersonal[] = "pocket-brain-identity";
    return mbedtls_ctr_drbg_seed(&ctx, entropy_from, &random, kPersonal, sizeof kPersonal - 1);
  }
};

struct Pk {
  mbedtls_pk_context ctx;
  Pk() { mbedtls_pk_init(&ctx); }
  ~Pk() { mbedtls_pk_free(&ctx); }
  Pk(const Pk&) = delete;
  Pk& operator=(const Pk&) = delete;
};

struct Crt {
  mbedtls_x509_crt ctx;
  Crt() { mbedtls_x509_crt_init(&ctx); }
  ~Crt() { mbedtls_x509_crt_free(&ctx); }
  Crt(const Crt&) = delete;
  Crt& operator=(const Crt&) = delete;
};

struct CrtWriter {
  mbedtls_x509write_cert ctx;
  CrtWriter() { mbedtls_x509write_crt_init(&ctx); }
  ~CrtWriter() { mbedtls_x509write_crt_free(&ctx); }
  CrtWriter(const CrtWriter&) = delete;
  CrtWriter& operator=(const CrtWriter&) = delete;
};

// mbedTLS parsers want a NUL-terminated PEM and its length including the NUL.
std::string with_nul(std::string_view pem) {
  std::string s(pem);
  s.push_back('\0');
  return s;
}

bool pin_of(mbedtls_pk_context& pk, std::string& pin, std::string& error) {
  std::array<unsigned char, kDerBytes> der{};
  const int length = mbedtls_pk_write_pubkey_der(&pk, der.data(), der.size());
  if (length <= 0) {
    error = describe("public key DER", length);
    return false;
  }
  // mbedtls writes DER at the end of the buffer.
  const unsigned char* start = der.data() + der.size() - static_cast<std::size_t>(length);
  std::array<unsigned char, 32> digest{};
  mbedtls_sha256(start, static_cast<std::size_t>(length), digest.data(), 0);
  std::array<unsigned char, 64> b64{};
  std::size_t written = 0;
  const int rc =
      mbedtls_base64_encode(b64.data(), b64.size(), &written, digest.data(), digest.size());
  if (rc != 0) {
    error = describe("base64", rc);
    return false;
  }
  pin.assign(reinterpret_cast<const char*>(b64.data()), written);
  return true;
}

}  // namespace

bool spki_pin(std::string_view cert_pem, std::string& pin, std::string& error) {
  Crt crt;
  const std::string pem = with_nul(cert_pem);
  const int rc = mbedtls_x509_crt_parse(
      &crt.ctx, reinterpret_cast<const unsigned char*>(pem.data()), pem.size());
  if (rc != 0) {
    error = describe("certificate", rc);
    return false;
  }
  return pin_of(crt.ctx.pk, pin, error);
}

bool generate_identity(pb::mcp::RandomSource& random, const IdentityOptions& options, Identity& out,
                       std::string& error) {
  Drbg drbg;
  int rc = drbg.seed(random);
  if (rc != 0) {
    error = describe("random generator", rc);
    return false;
  }
  Pk key;
  rc = mbedtls_pk_setup(&key.ctx, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY));
  if (rc == 0) {
    rc = mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(key.ctx),
                             mbedtls_ctr_drbg_random, &drbg.ctx);
  }
  if (rc != 0) {
    error = describe("P-256 key", rc);
    return false;
  }

  CrtWriter crt;
  mbedtls_x509write_crt_set_version(&crt.ctx, MBEDTLS_X509_CRT_VERSION_3);
  mbedtls_x509write_crt_set_md_alg(&crt.ctx, MBEDTLS_MD_SHA256);
  mbedtls_x509write_crt_set_subject_key(&crt.ctx, &key.ctx);
  mbedtls_x509write_crt_set_issuer_key(&crt.ctx, &key.ctx);
  const std::string name = "CN=" + options.common_name + ",O=Pocket Brain";
  std::array<unsigned char, 16> serial{};
  random.fill(serial.data(), serial.size());
  serial[0] &= 0x7F;  // positive INTEGER
  serial[0] |= 0x01;  // and never zero
  std::vector<mbedtls_x509_san_list> sans(options.dns_names.size());
  for (std::size_t i = 0; i < sans.size(); ++i) {
    std::memset(&sans[i], 0, sizeof sans[i]);
    sans[i].node.type = MBEDTLS_X509_SAN_DNS_NAME;
    sans[i].node.san.unstructured_name.p =
        reinterpret_cast<unsigned char*>(const_cast<char*>(options.dns_names[i].data()));
    sans[i].node.san.unstructured_name.len = options.dns_names[i].size();
    sans[i].next = i + 1 < sans.size() ? &sans[i + 1] : nullptr;
  }
  if ((rc = mbedtls_x509write_crt_set_subject_name(&crt.ctx, name.c_str())) != 0 ||
      (rc = mbedtls_x509write_crt_set_issuer_name(&crt.ctx, name.c_str())) != 0 ||
      (rc = mbedtls_x509write_crt_set_serial_raw(&crt.ctx, serial.data(), serial.size())) != 0 ||
      (rc = mbedtls_x509write_crt_set_validity(&crt.ctx, options.not_before.c_str(),
                                               options.not_after.c_str())) != 0 ||
      (rc = mbedtls_x509write_crt_set_basic_constraints(&crt.ctx, 0, -1)) != 0 ||
      (rc = mbedtls_x509write_crt_set_key_usage(&crt.ctx, MBEDTLS_X509_KU_DIGITAL_SIGNATURE)) !=
          0 ||
      (!sans.empty() &&
       (rc = mbedtls_x509write_crt_set_subject_alternative_name(&crt.ctx, sans.data())) != 0)) {
    error = describe("certificate fields", rc);
    return false;
  }

  std::array<unsigned char, kPemBytes> pem{};
  rc = mbedtls_x509write_crt_pem(&crt.ctx, pem.data(), pem.size(), mbedtls_ctr_drbg_random,
                                 &drbg.ctx);
  if (rc != 0) {
    error = describe("certificate PEM", rc);
    return false;
  }
  out.cert_pem = reinterpret_cast<const char*>(pem.data());
  pem.fill(0);
  rc = mbedtls_pk_write_key_pem(&key.ctx, pem.data(), pem.size());
  if (rc != 0) {
    error = describe("key PEM", rc);
    return false;
  }
  out.key_pem = reinterpret_cast<const char*>(pem.data());
  pem.fill(0);  // do not leave the key in a stack buffer
  return pin_of(key.ctx, out.pin, error);
}

bool load_identity(pb::mcp::RandomSource& random, std::string_view key_pem,
                   std::string_view cert_pem, Identity& out, std::string& error) {
  Drbg drbg;
  int rc = drbg.seed(random);
  if (rc != 0) {
    error = describe("random generator", rc);
    return false;
  }
  Pk key;
  const std::string key_text = with_nul(key_pem);
  rc = mbedtls_pk_parse_key(&key.ctx, reinterpret_cast<const unsigned char*>(key_text.data()),
                            key_text.size(), nullptr, 0, mbedtls_ctr_drbg_random, &drbg.ctx);
  if (rc != 0) {
    error = describe("private key", rc);
    return false;
  }
  Crt crt;
  const std::string cert_text = with_nul(cert_pem);
  rc = mbedtls_x509_crt_parse(&crt.ctx, reinterpret_cast<const unsigned char*>(cert_text.data()),
                              cert_text.size());
  if (rc != 0) {
    error = describe("certificate", rc);
    return false;
  }
  rc = mbedtls_pk_check_pair(&crt.ctx.pk, &key.ctx, mbedtls_ctr_drbg_random, &drbg.ctx);
  if (rc != 0) {
    error = "the private key does not match the certificate";
    return false;
  }
  out.key_pem = std::string(key_pem);
  out.cert_pem = std::string(cert_pem);
  return pin_of(crt.ctx.pk, out.pin, error);
}

bool certificate_fingerprint(std::string_view cert_pem, std::string& hex, std::string& error) {
  hex.clear();
  Crt crt;
  const std::string pem = with_nul(cert_pem);
  const int rc = mbedtls_x509_crt_parse(
      &crt.ctx, reinterpret_cast<const unsigned char*>(pem.data()), pem.size());
  if (rc != 0 || crt.ctx.raw.p == nullptr || crt.ctx.raw.len == 0) {
    error = describe("certificate", rc);
    return false;
  }
  std::array<unsigned char, 32> digest{};
  mbedtls_sha256(crt.ctx.raw.p, crt.ctx.raw.len, digest.data(), 0);
  static constexpr char kDigits[] = "0123456789ABCDEF";
  hex.reserve(digest.size() * 2);
  for (const unsigned char byte : digest) {
    hex.push_back(kDigits[byte >> 4]);
    hex.push_back(kDigits[byte & 0x0F]);
  }
  return true;
}

std::vector<std::string> fingerprint_lines(std::string_view hex, std::size_t groups_per_line) {
  constexpr std::size_t kGroup = 4;
  std::vector<std::string> lines;
  if (groups_per_line == 0) {
    groups_per_line = 1;
  }
  for (std::size_t at = 0, group = 0; at < hex.size(); at += kGroup, ++group) {
    if (group % groups_per_line == 0) {
      lines.emplace_back();
    } else {
      lines.back().push_back(' ');
    }
    lines.back().append(hex.substr(at, kGroup));
  }
  return lines;
}

std::string curl_pin(std::string_view pin) { return "sha256//" + std::string(pin); }

std::string pin_for_url(std::string_view pin) {
  std::string out;
  for (char c : pin) {
    if (c == '=') {
      break;
    }
    out.push_back(c == '+' ? '-' : (c == '/' ? '_' : c));
  }
  return out;
}

}  // namespace pb::tls
