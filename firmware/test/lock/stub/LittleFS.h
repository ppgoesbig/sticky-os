#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <memory>
#include <set>
extern std::map<std::string, std::string> flash;  // path -> bytes
extern size_t flashSize;
class File {
  std::string path;
  size_t at = 0;
  bool ok = false, dir = false;
  std::vector<std::string> names;
 public:
  File() {}
  File(const std::string &p, bool isDir) : path(p), ok(true), dir(isDir) {
    if (dir)
      for (auto &e : flash)
        if (e.first.rfind(p + "/", 0) == 0) names.push_back(e.first);
  }
  operator bool() const { return ok; }
  bool isDirectory() { return dir; }
  const char *name() { return path.c_str(); }
  size_t size() { return flash[path].size(); }
  size_t read(uint8_t *b, size_t n) {
    std::string part = flash[path].substr(at, n);
    memcpy(b, part.data(), part.size());
    at += part.size();
    return part.size();
  }
  size_t write(const uint8_t *b, size_t n) {
    size_t used = 0;
    for (auto &e : flash) used += e.second.size();
    if (used + n > flashSize) return 0;
    aWrite();
    flash[path].append((const char *)b, n);
    return n;
  }
  File openNextFile() { return at < names.size() ? File(names[at++], false) : File(); }
  void close() { ok = false; }
};
struct FsStub {
  bool begin(bool) { return true; }
  bool exists(const String &p) {
    for (auto &e : flash)
      if (e.first == p.s || e.first.rfind(p.s + "/", 0) == 0) return true;
    return false;
  }
  File open(const String &p, const char *mode = "r") {
    if (*mode == 'w') aWrite(), flash[p.s] = "";
    if (*mode == 'a') flash[p.s];
    if (flash.count(p.s)) return File(p.s, false);
    return exists(p) ? File(p.s, true) : File();
  }
  bool remove(const String &p) { aWrite(); return flash.erase(p.s); }
  bool rename(const String &a, const String &b) {
    if (!flash.count(a.s)) return false;
    aWrite();
    flash[b.s] = flash[a.s], flash.erase(a.s);
    return true;
  }
  size_t totalBytes() { return flashSize; }
  size_t usedBytes() { size_t n = 0; for (auto &e : flash) n += e.second.size(); return n; }
};
extern FsStub LittleFS;
