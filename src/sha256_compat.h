// SHA-256 and HMAC on both mbedTLS lines: 3.x (IDF 5) and 4.x (IDF 6), which
// only has the PSA API.
#ifndef SHA256_COMPAT_H
#define SHA256_COMPAT_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <mbedtls/version.h>

#if MBEDTLS_VERSION_MAJOR >= 4
#include <psa/crypto.h>

// Hash of a followed by b; out is zeroed on failure.
inline bool sha256Of(const uint8_t* a, size_t na, const uint8_t* b, size_t nb, uint8_t out[32]) {
  psa_hash_operation_t op = PSA_HASH_OPERATION_INIT;
  size_t n = 0;
  const bool ok = psa_crypto_init() == PSA_SUCCESS && psa_hash_setup(&op, PSA_ALG_SHA_256) == PSA_SUCCESS &&
                  psa_hash_update(&op, a, na) == PSA_SUCCESS && psa_hash_update(&op, b, nb) == PSA_SUCCESS &&
                  psa_hash_finish(&op, out, 32, &n) == PSA_SUCCESS && n == 32;
  if (!ok) {
    psa_hash_abort(&op);
    memset(out, 0, 32);
  }
  return ok;
}

inline bool hmacSha256(const uint8_t* key, size_t nk, const uint8_t* msg, size_t n, uint8_t out[32]) {
  if (psa_crypto_init() != PSA_SUCCESS) return false;
  psa_key_attributes_t at = PSA_KEY_ATTRIBUTES_INIT;
  psa_set_key_usage_flags(&at, PSA_KEY_USAGE_SIGN_MESSAGE);
  psa_set_key_algorithm(&at, PSA_ALG_HMAC(PSA_ALG_SHA_256));
  psa_set_key_type(&at, PSA_KEY_TYPE_HMAC);
  psa_key_id_t id = 0;
  if (psa_import_key(&at, key, nk, &id) != PSA_SUCCESS) return false;
  size_t len = 0;
  const psa_status_t st = psa_mac_compute(id, PSA_ALG_HMAC(PSA_ALG_SHA_256), msg, n, out, 32, &len);
  psa_destroy_key(id);
  return st == PSA_SUCCESS && len == 32;
}

// A hash fed in pieces. finish() is false when any step failed.
class Sha256Stream {
 public:
  Sha256Stream() { m_ok = psa_crypto_init() == PSA_SUCCESS && psa_hash_setup(&m_op, PSA_ALG_SHA_256) == PSA_SUCCESS; }
  ~Sha256Stream() { psa_hash_abort(&m_op); }
  Sha256Stream(const Sha256Stream&) = delete;
  Sha256Stream& operator=(const Sha256Stream&) = delete;
  void update(const uint8_t* p, size_t n) { m_ok = m_ok && psa_hash_update(&m_op, p, n) == PSA_SUCCESS; }
  bool finish(uint8_t out[32]) {
    size_t n = 0;
    return m_ok && psa_hash_finish(&m_op, out, 32, &n) == PSA_SUCCESS && n == 32;
  }

 private:
  psa_hash_operation_t m_op = PSA_HASH_OPERATION_INIT;
  bool m_ok = false;
};

#else
#include <mbedtls/md.h>
#include <mbedtls/sha256.h>

inline bool sha256Of(const uint8_t* a, size_t na, const uint8_t* b, size_t nb, uint8_t out[32]) {
  mbedtls_sha256_context c;
  mbedtls_sha256_init(&c);
  mbedtls_sha256_starts(&c, 0);
  mbedtls_sha256_update(&c, a, na);
  mbedtls_sha256_update(&c, b, nb);
  mbedtls_sha256_finish(&c, out);
  mbedtls_sha256_free(&c);
  return true;
}

inline bool hmacSha256(const uint8_t* key, size_t nk, const uint8_t* msg, size_t n, uint8_t out[32]) {
  return mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), key, nk, msg, n, out) == 0;
}

class Sha256Stream {
 public:
  Sha256Stream() {
    mbedtls_sha256_init(&m_ctx);
    m_ok = mbedtls_sha256_starts(&m_ctx, 0) == 0;
  }
  ~Sha256Stream() { mbedtls_sha256_free(&m_ctx); }
  Sha256Stream(const Sha256Stream&) = delete;
  Sha256Stream& operator=(const Sha256Stream&) = delete;
  void update(const uint8_t* p, size_t n) { m_ok = m_ok && mbedtls_sha256_update(&m_ctx, p, n) == 0; }
  bool finish(uint8_t out[32]) { return m_ok && mbedtls_sha256_finish(&m_ctx, out) == 0; }

 private:
  mbedtls_sha256_context m_ctx;
  bool m_ok = false;
};
#endif

#endif  // SHA256_COMPAT_H
