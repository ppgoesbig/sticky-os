#pragma once
#include <stdint.h>
extern uint64_t clockUs;
inline uint64_t esp_rtc_get_time_us() { return clockUs; }
