#pragma once
#include <string.h>
#include "esp_system.h"
enum esp_efuse_block_t { EFUSE_BLK_KEY0 = 4, EFUSE_BLK_KEY4 = 8, EFUSE_BLK_KEY_MAX = 10 };
enum esp_efuse_purpose_t { ESP_EFUSE_KEY_PURPOSE_USER = 0, ESP_EFUSE_KEY_PURPOSE_HMAC_UP = 8 };
struct KeyBlock { uint8_t key[32]; int purpose; bool used, hidden; };
extern KeyBlock blocks[10];
extern int burns;
inline bool esp_efuse_key_block_unused(esp_efuse_block_t b) { return !blocks[b].used; }
inline int esp_efuse_get_key_purpose(esp_efuse_block_t b) { return blocks[b].purpose; }
inline bool esp_efuse_get_key_dis_read(esp_efuse_block_t b) { return blocks[b].hidden; }
inline esp_err_t esp_efuse_batch_write_begin() { return ESP_OK; }
inline esp_err_t esp_efuse_batch_write_commit() { return burns++, ESP_OK; }
inline esp_err_t esp_efuse_batch_write_cancel() { return ESP_OK; }
inline esp_err_t esp_efuse_write_key(esp_efuse_block_t b, esp_efuse_purpose_t p, const void *k, size_t n) {
  memcpy(blocks[b].key, k, n), blocks[b].purpose = p, blocks[b].used = true;
  return ESP_OK;
}
inline esp_err_t esp_efuse_set_key_dis_read(esp_efuse_block_t b) { return blocks[b].hidden = true, ESP_OK; }
