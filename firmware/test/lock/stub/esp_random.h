#pragma once
#include <stdlib.h>
#include <stdint.h>
inline void esp_fill_random(void *p, size_t n) { for (size_t i = 0; i < n; i++) ((uint8_t *)p)[i] = rand(); }
