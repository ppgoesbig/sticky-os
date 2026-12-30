#include "sealbox.h"

#include <mbedtls/md.h>
#include <mbedtls/sha256.h>
#include <string.h>

namespace sealbox {

static const char MAGIC[4] = {'S', 'B', 'X', '1'};

void wipe(void *p, size_t n) {
  volatile uint8_t *b = (volatile uint8_t *)p;
  while (n--) *b++ = 0;
}

bool Sealer::begin(const uint8_t key[KEY], const char *name, RandomFn rnd, uint8_t head[HEAD]) {
  memcpy(head, MAGIC, 4);
  rnd(head + 4, 12);
  return mbedtls_gcm_setkey(&g_, MBEDTLS_CIPHER_ID_AES, key, KEY * 8) == 0 &&
         mbedtls_gcm_starts(&g_, MBEDTLS_GCM_ENCRYPT, head + 4, 12) == 0 &&
         mbedtls_gcm_update_ad(&g_, (const uint8_t *)name, strlen(name)) == 0;
}

bool Sealer::update(const uint8_t *in, uint8_t *out, size_t n) {
  size_t made = 0;
  if (!n) return true;
  return mbedtls_gcm_update(&g_, in, n, out, n, &made) == 0 && made == n;
}

bool Sealer::finish(uint8_t tag[TAG]) {
  size_t made = 0;
  uint8_t rest[16];
  return mbedtls_gcm_finish(&g_, rest, sizeof rest, &made, tag, TAG) == 0 && made == 0;
}

bool looksSealed(const uint8_t *box, size_t n) { return n >= OVER && !memcmp(box, MAGIC, 4); }

bool seal(const uint8_t key[KEY], const char *name, RandomFn rnd, const uint8_t *in, size_t n, std::vector<uint8_t> &box) {
  box.assign(n + OVER, 0);
  Sealer s;
  return s.begin(key, name, rnd, box.data()) && s.update(in, box.data() + HEAD, n) && s.finish(box.data() + HEAD + n);
}

bool openInPlace(const uint8_t key[KEY], const char *name, uint8_t *box, size_t n, size_t &plain) {
  plain = 0;
  if (!looksSealed(box, n)) return false;
  mbedtls_gcm_context g;
  mbedtls_gcm_init(&g);
  size_t len = n - OVER;
  bool ok = mbedtls_gcm_setkey(&g, MBEDTLS_CIPHER_ID_AES, key, KEY * 8) == 0 &&
            mbedtls_gcm_auth_decrypt(&g, len, box + 4, 12, (const uint8_t *)name, strlen(name), box + HEAD + len, TAG, box + HEAD,
                                     box + HEAD) == 0;
  mbedtls_gcm_free(&g);
  if (ok) plain = len;
  return ok;
}

bool pinKey(ChipFn chip, const char *pin, const uint8_t salt[16], uint32_t rounds, uint8_t out[KEY]) {
  uint8_t turn[36];
  mbedtls_sha256_context c;
  mbedtls_sha256_init(&c);
  mbedtls_sha256_starts(&c, 0);
  mbedtls_sha256_update(&c, (const uint8_t *)"sticky-pin-1", 12);
  mbedtls_sha256_update(&c, salt, 16);
  mbedtls_sha256_update(&c, (const uint8_t *)pin, strlen(pin));
  mbedtls_sha256_finish(&c, turn);
  mbedtls_sha256_free(&c);
  bool ok = rounds > 0;
  for (uint32_t i = 0; ok && i < rounds; i++) {
    memcpy(turn + 32, &i, 4);
    ok = chip(turn, sizeof turn, out);
    memcpy(turn, out, 32);
  }
  wipe(turn, sizeof turn);
  if (!ok) wipe(out, KEY);
  return ok;
}

void trustId(const uint8_t key[KEY], const char *ssid, const char *pass, uint8_t out[8]) {
  // The name's length first: "ab" + "c" isn't "a" + "bc".
  uint8_t msg[1 + 32 + 64 + 6], mac[32];
  size_t sl = strnlen(ssid, 32), pl = strnlen(pass, 64), n = 0;
  memcpy(msg, "trust:", 6), n = 6;
  msg[n++] = sl;
  memcpy(msg + n, ssid, sl), n += sl;
  memcpy(msg + n, pass, pl), n += pl;
  mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), key, KEY, msg, n, mac);
  memcpy(out, mac, 8);
  wipe(msg, sizeof msg);
}

}  // namespace sealbox
