// Ubuntu's libmbedtls-dev is 2.28; the board's is 3.x. The few calls that differ, as 3.x has them.
#pragma once
#include <mbedtls/version.h>
#if MBEDTLS_VERSION_MAJOR < 3
#include <mbedtls/gcm.h>
#include <mbedtls/sha256.h>
#include <string.h>
static int t_gcm_mode;
static unsigned char t_gcm_iv[12];
static inline int t_gcm_starts(mbedtls_gcm_context *, int mode, const unsigned char *iv, size_t n) {
  t_gcm_mode = mode;
  return n == 12 ? (memcpy(t_gcm_iv, iv, 12), 0) : -1;
}
static inline int t_gcm_update_ad(mbedtls_gcm_context *g, const unsigned char *ad, size_t n) {
  return mbedtls_gcm_starts(g, t_gcm_mode, t_gcm_iv, 12, ad, n);
}
static inline int t_gcm_update(mbedtls_gcm_context *g, const unsigned char *in, size_t n, unsigned char *out, size_t, size_t *made) {
  *made = n;
  return mbedtls_gcm_update(g, n, in, out);
}
static inline int t_gcm_finish(mbedtls_gcm_context *g, unsigned char *, size_t, size_t *made, unsigned char *tag, size_t n) {
  *made = 0;
  return mbedtls_gcm_finish(g, tag, n);
}
#define mbedtls_gcm_starts t_gcm_starts
#define mbedtls_gcm_update_ad t_gcm_update_ad
#define mbedtls_gcm_update t_gcm_update
#define mbedtls_gcm_finish t_gcm_finish
#define mbedtls_sha256 mbedtls_sha256_ret
#endif
