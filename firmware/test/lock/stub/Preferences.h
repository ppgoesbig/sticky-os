#pragma once
#include <Arduino.h>
typedef std::map<std::string, std::map<std::string, std::string>> Nvs;
extern Nvs nvs;
extern int writesLeft;  // < 0: no limit; at 0 the power is cut (CutOff)
struct CutOff {};
inline void aWrite() {
  if (writesLeft == 0) throw CutOff();
  if (writesLeft > 0) writesLeft--;
}
class Preferences {
  std::string ns;
  std::map<std::string, std::string> &m() { return nvs[ns]; }
  size_t put(const char *k, const void *p, size_t n) {
    size_t total = 0;
    for (auto &e : nvs[ns]) total += e.first.size() ? 1 : 0;
    if (ns == "lockfill" && total > 500) return 0;  // full
    aWrite();
    m()[k] = std::string((const char *)p, n);
    return n;
  }
  size_t get(const char *k, void *p, size_t n) {
    auto &v = m()[k];
    if (v.size() > n) return 0;
    memcpy(p, v.data(), v.size());
    return v.size();
  }
 public:
  bool begin(const char *n, bool readOnly) { ns = n; return !readOnly || nvs.count(n); }
  void end() {}
  bool isKey(const char *k) { return nvs.count(ns) && m().count(k); }
  bool clear() { aWrite(); m().clear(); return true; }
  bool remove(const char *k) { aWrite(); return m().erase(k); }
  size_t freeEntries() { return 500; }
  size_t putBytes(const char *k, const void *p, size_t n) { return put(k, p, n); }
  size_t putString(const char *k, const String &v) { return put(k, v.c_str(), v.length()); }
  size_t putUChar(const char *k, uint8_t v) { return put(k, &v, 1); }
  size_t putBool(const char *k, bool v) { return put(k, &v, 1); }
  size_t putInt(const char *k, int32_t v) { return put(k, &v, 4); }
  size_t putUInt(const char *k, uint32_t v) { return put(k, &v, 4); }
  size_t putFloat(const char *k, float v) { return put(k, &v, 4); }
  size_t getBytesLength(const char *k) { return isKey(k) ? m()[k].size() : 0; }
  size_t getBytes(const char *k, void *p, size_t n) { return isKey(k) ? get(k, p, n) : 0; }
  String getString(const char *k, const String &d = "") { return isKey(k) ? String(m()[k]) : d; }
  size_t getStringLength(const char *k) { return isKey(k) ? m()[k].size() + 1 : 0; }
  size_t getString(const char *k, char *b, size_t n) { size_t got = get(k, b, n - 1); return b[got] = 0, got + 1; }
  template <typename T> T one(const char *k, T d) { if (isKey(k)) get(k, &d, sizeof d); return d; }
  uint8_t getUChar(const char *k, uint8_t d = 0) { return one(k, d); }
  bool getBool(const char *k, bool d = false) { return one(k, d); }
  int32_t getInt(const char *k, int32_t d = 0) { return one(k, d); }
  uint32_t getUInt(const char *k, uint32_t d = 0) { return one(k, d); }
  float getFloat(const char *k, float d = 0) { return one(k, d); }
};
