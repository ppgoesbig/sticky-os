#pragma once
// Fork (v1.16): just enough of Arduino for Adafruit GFX and fork_draw.h on a computer (firmware/test/mock).
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <stdio.h>
#include <algorithm>
#include <string>

#define PROGMEM
#define pgm_read_byte(a) (*(const uint8_t *)(a))
#define pgm_read_word(a) (*(const uint16_t *)(a))
#define pgm_read_dword(a) (*(const uint32_t *)(a))
#define pgm_read_pointer(a) (*(void *const *)(a))
#ifndef PI
#define PI 3.14159265358979f
#endif
typedef bool boolean;
inline float radians(float d){return d*PI/180;}
inline float degrees(float r){return r*180/PI;}
using std::min; using std::max;
template <class T, class L, class H> T constrain(T v, L lo, H hi) { return v < lo ? lo : v > hi ? hi : v; }
class __FlashStringHelper;
class String : public std::string { public: using std::string::string; String(const std::string &s) : std::string(s) {} String(){} const char *c_str() const { return std::string::c_str(); } unsigned length() const { return size(); } };
#include "Print.h"
