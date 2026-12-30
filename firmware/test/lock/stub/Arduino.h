// The board, as far as boardlock.cpp and config.cpp need it, on a computer:
// flash, the settings store, RTC memory, the chip's clock and its secret are
// variables the test can look into, turn back and break.
#pragma once
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

using std::max;
using std::min;
#define constrain(x, a, b) ((x) < (a) ? (a) : (x) > (b) ? (b) : (x))
#define RTC_NOINIT_ATTR
#define RTC_DATA_ATTR

class String {
 public:
  std::string s;
  String(const char *c = "") : s(c ? c : "") {}
  String(const std::string &o) : s(o) {}
  explicit String(char c) : s(1, c) {}
  explicit String(int n) : s(std::to_string(n)) {}
  explicit String(unsigned n) : s(std::to_string(n)) {}
  explicit String(long n) : s(std::to_string(n)) {}
  explicit String(unsigned long n) : s(std::to_string(n)) {}
  explicit String(float f, int d = 2) { char b[40]; snprintf(b, sizeof b, "%.*f", d, f); s = b; }
  explicit String(double f, int d = 2) { char b[40]; snprintf(b, sizeof b, "%.*f", d, f); s = b; }
  unsigned length() const { return s.size(); }
  const char *c_str() const { return s.c_str(); }
  bool reserve(size_t n) { return s.reserve(n), true; }
  bool concat(const char *p, unsigned n) { return s.append(p, n), true; }
  char operator[](size_t i) const { return i < s.size() ? s[i] : 0; }
  char &operator[](size_t i) { return s[i]; }
  String &operator+=(const String &o) { return s += o.s, *this; }
  String &operator+=(const char *o) { return s += o, *this; }
  String &operator+=(char o) { return s += o, *this; }
  bool operator==(const String &o) const { return s == o.s; }
  bool operator!=(const String &o) const { return s != o.s; }
  bool operator<(const String &o) const { return s < o.s; }
  bool startsWith(const String &o) const { return s.rfind(o.s, 0) == 0; }
  bool endsWith(const String &o) const { return s.size() >= o.s.size() && !s.compare(s.size() - o.s.size(), o.s.size(), o.s); }
  int indexOf(const String &o, int from = 0) const { size_t i = s.find(o.s, from); return i == s.npos ? -1 : (int)i; }
  int indexOf(char c, int from = 0) const { size_t i = s.find(c, from); return i == s.npos ? -1 : (int)i; }
  int lastIndexOf(char c) const { size_t i = s.rfind(c); return i == s.npos ? -1 : (int)i; }
  String substring(int a, int b = 1 << 30) const { return a >= (int)s.size() ? String() : String(s.substr(a, b - a)); }
  long toInt() const { return atol(s.c_str()); }
  double toDouble() const { return atof(s.c_str()); }
  float toFloat() const { return atof(s.c_str()); }
  void trim() {
    while (s.size() && isspace((unsigned char)s.back())) s.pop_back();
    while (s.size() && isspace((unsigned char)s[0])) s.erase(0, 1);
  }
  void toLowerCase() { for (char &c : s) c = tolower(c); }
  void remove(unsigned i, unsigned n = 1u << 30) { if (i < s.size()) s.erase(i, n); }
  void replace(const String &a, const String &b) { for (size_t i = 0; (i = s.find(a.s, i)) != s.npos; i += b.s.size()) s.replace(i, a.s.size(), b.s); }
};
inline String operator+(const String &a, const String &b) { return String(a.s + b.s); }
inline String operator+(const String &a, const char *b) { return String(a.s + b); }
inline String operator+(const char *a, const String &b) { return String(a + b.s); }
inline String operator+(const String &a, char b) { return String(a.s + b); }

extern uint64_t clockUs;  // the chip's clock
extern uint32_t cpuUs;    // micros()
inline uint32_t micros() { return cpuUs; }
inline uint32_t millis() { return clockUs / 1000; }
struct SerialStub {
  void printf(const char *, ...) {}
  void println(const char * = "") {}
};
extern SerialStub Serial;

// FreeRTOS: one task here
typedef void *SemaphoreHandle_t;
#define portMAX_DELAY 0
inline SemaphoreHandle_t xSemaphoreCreateMutex() { return nullptr; }
inline void xSemaphoreTake(SemaphoreHandle_t, int) {}
inline void xSemaphoreGive(SemaphoreHandle_t) {}
