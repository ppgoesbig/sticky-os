#pragma once
#include <stddef.h>
#include <stdint.h>
typedef int esp_err_t;
#define ESP_OK 0
inline const char *esp_err_to_name(esp_err_t) { return "error"; }
enum esp_reset_reason_t { ESP_RST_POWERON = 1, ESP_RST_SW = 3, ESP_RST_PANIC, ESP_RST_INT_WDT, ESP_RST_TASK_WDT, ESP_RST_WDT, ESP_RST_DEEPSLEEP, ESP_RST_BROWNOUT };
extern esp_reset_reason_t resetReason;
inline esp_reset_reason_t esp_reset_reason() { return resetReason; }
