#pragma once
#include <mbedtls/md.h>
#include "esp_efuse.h"
enum hmac_key_id_t { HMAC_KEY0 };
extern uint32_t cpuUs;
inline esp_err_t esp_hmac_calculate(hmac_key_id_t k, const void *in, size_t n, uint8_t *out) {
  cpuUs += 180;  // a turn's time, near enough: about 5000 turns a PIN, so the tests stay quick
  return mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), blocks[EFUSE_BLK_KEY0 + k].key, 32, (const unsigned char *)in, n, out);
}
