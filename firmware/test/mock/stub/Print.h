#pragma once
#include <stddef.h>
#include <stdint.h>
class Print { public: virtual size_t write(uint8_t) = 0; virtual size_t write(const uint8_t *b, size_t n) { size_t k=0; while (n--) k += write(*b++); return k; }
  size_t print(const char *s) { return write((const uint8_t *)s, strlen(s)); } size_t write(const char *s) { return print(s); } virtual ~Print() {} };
