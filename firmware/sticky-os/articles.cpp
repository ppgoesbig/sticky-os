// Fork: Articles from a GitHub folder (articles.h). The parsing is plain
// C++ (firmware/test/articles checks it on a computer); the requests are
// the board's.
#include "articles.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ebook.h"

static bool startsWith(const std::string &s, const char *p) { return s.compare(0, strlen(p), p) == 0; }

static std::vector<std::string> splitPath(const std::string &s) {
  std::vector<std::string> parts;
  size_t i = 0;
  while (i <= s.size()) {
    size_t j = s.find('/', i);
    if (j == std::string::npos) j = s.size();
    if (j > i) parts.push_back(s.substr(i, j - i));
    i = j + 1;
  }
  return parts;
}

static bool plainPart(const std::string &p) {
  if (p.empty() || p == "." || p == "..") return false;
  for (char c : p)
    if ((unsigned char)c <= ' ' || c == '?' || c == '#' || c == '\\' || c == '"') return false;
  return true;
}

bool articlesSourceParse(const char *setting, ArticleSource &out) {
  out = ArticleSource();
  std::string s = setting ? setting : "";
  while (s.size() && (unsigned char)s.back() <= ' ') s.pop_back();
  while (s.size() && (unsigned char)s[0] <= ' ') s.erase(0, 1);
  bool url = false;
  for (const char *p : {"https://github.com/", "http://github.com/", "https://www.github.com/", "github.com/"})
    if (startsWith(s, p)) s.erase(0, strlen(p)), url = true;
  size_t q = s.find_first_of("?#");
  if (q != std::string::npos) s.erase(q);
  std::vector<std::string> parts = splitPath(s);
  if (parts.size() < 2) return false;
  for (const std::string &p : parts)
    if (!plainPart(p)) return false;
  out.owner = parts[0];
  out.repo = parts[1];
  if (out.repo.size() > 4 && out.repo.compare(out.repo.size() - 4, 4, ".git") == 0) out.repo.resize(out.repo.size() - 4);
  size_t rest = 2;
  if (url && parts.size() >= 4 && (parts[2] == "tree" || parts[2] == "blob")) out.ref = parts[3], rest = 4;
  for (size_t i = rest; i < parts.size(); i++) out.path += (out.path.empty() ? "" : "/") + parts[i];
  return true;
}

bool articlesSafeName(const char *name) {
  size_t n = strlen(name);
  if (!n || n > 120 || name[0] == '.') return false;
  for (size_t i = 0; i < n; i++) {
    unsigned char c = name[i];
    if (c < 0x20 || c == 0x7F || strchr("/\\:*?\"<>|", c)) return false;
  }
  return name[n - 1] != ' ';
}

// ---- the listing: just enough JSON for GitHub's array of entries

// The string value of "key" in [p, end) (the first one), unescaped; false if none.
static bool jsonStr(const char *p, const char *end, const char *key, std::string &out) {
  char k[24];
  snprintf(k, sizeof k, "\"%s\"", key);
  size_t kl = strlen(k);
  for (const char *at = p; at + kl <= end; at++) {
    at = (const char *)memmem(at, end - at, k, kl);
    if (!at) return false;
    const char *v = at + kl;
    while (v < end && (*v == ' ' || *v == '\n' || *v == '\r' || *v == '\t')) v++;
    if (v >= end || *v != ':') continue;  // a value that happens to be the key's name
    v++;
    while (v < end && (*v == ' ' || *v == '\n' || *v == '\r' || *v == '\t')) v++;
    if (v >= end) return false;
    out.clear();
    if (*v != '"') {  // a number, true, null: as written
      while (v < end && *v != ',' && *v != '}' && *v != ']' && *v != ' ' && *v != '\n') out += *v++;
      return true;
    }
    for (v++; v < end && *v != '"'; v++) {
      if (*v != '\\') {
        out += *v;
        continue;
      }
      if (++v >= end) return false;
      char c = *v;
      if (c == 'n') out += '\n';
      else if (c == 't') out += '\t';
      else if (c == 'u' && v + 4 < end) {
        unsigned cp = (unsigned)strtoul(std::string(v + 1, 4).c_str(), nullptr, 16);
        v += 4;
        if (cp < 0x80) out += (char)cp;
        else if (cp < 0x800) out += (char)(0xC0 | cp >> 6), out += (char)(0x80 | (cp & 0x3F));
        else out += (char)(0xE0 | cp >> 12), out += (char)(0x80 | (cp >> 6 & 0x3F)), out += (char)(0x80 | (cp & 0x3F));
      } else out += c;  // \" \\ \/
    }
    return v < end;
  }
  return false;
}

bool articlesParseListing(const char *json, size_t n, std::vector<ArticleRemote> &out) {
  out.clear();
  const char *p = json, *end = json + n;
  while (p < end && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++;
  if (p >= end || *p != '[') return false;  // an object: a file, or GitHub's error
  // Each entry starts at its "name"; it runs to the next one.
  static const char KEY[] = "\"name\"";
  const char *at = (const char *)memmem(p, end - p, KEY, sizeof KEY - 1);
  while (at && (int)out.size() < ARTICLE_MAX_FILES) {
    const char *next = (const char *)memmem(at + 1, end - at - 1, KEY, sizeof KEY - 1);
    const char *stop = next ? next : end;
    ArticleRemote f;
    std::string type, size;
    if (jsonStr(at, stop, "name", f.name) && jsonStr(at, stop, "sha", f.sha) && jsonStr(at, stop, "type", type) && type == "file" &&
        articlesSafeName(f.name.c_str()) && bookFormatOfName(f.name.c_str()) != BF_UNKNOWN) {
      if (jsonStr(at, stop, "size", size)) f.size = (uint32_t)strtoul(size.c_str(), nullptr, 10);
      out.push_back(f);
    }
    at = next;
  }
  return true;
}

// ---- the addresses

static std::string urlEnc(const std::string &s, bool keepSlash) {
  std::string o;
  char h[4];
  for (unsigned char c : s) {
    if (isalnum(c) || strchr("-_.~", c) || (keepSlash && c == '/')) o += (char)c;
    else snprintf(h, sizeof h, "%%%02X", c), o += h;
  }
  return o;
}

static std::string contentsUrl(const ArticleSource &s, const std::string &path) {
  std::string u = "https://api.github.com/repos/" + urlEnc(s.owner, false) + "/" + urlEnc(s.repo, false) + "/contents";
  if (path.size()) u += "/" + urlEnc(path, true);
  if (s.ref.size()) u += "?ref=" + urlEnc(s.ref, false);
  return u;
}

std::string articlesListUrl(const ArticleSource &s) { return contentsUrl(s, s.path); }
std::string articlesFileUrl(const ArticleSource &s, const std::string &name) {
  return contentsUrl(s, s.path.empty() ? name : s.path + "/" + name);
}

// ---------------------------------------------------------------- on the board

#ifdef ARDUINO
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

#include "config.h"
#include "esp_heap_caps.h"
#include "net.h"
#include "ota.h"

// Bytes into a PSRAM buffer of `max`; a longer body is refused.
class ArtSink : public Stream {
 public:
  uint8_t *buf = nullptr;
  size_t len = 0, max;
  bool over = false;
  explicit ArtSink(size_t m) : max(m) { buf = (uint8_t *)heap_caps_malloc(m + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
  ~ArtSink() { free(buf); }
  size_t write(const uint8_t *b, size_t n) override {
    if (!buf || len + n > max) return over = true, 0;
    memcpy(buf + len, b, n);
    len += n;
    return n;
  }
  size_t write(uint8_t c) override { return write(&c, 1); }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
};

// One GET to GitHub's API into `sink`: the HTTP status, or a negative error.
// One TLS session, closed before it returns.
static int artGet(const std::string &url, bool raw, ArtSink &sink) {
  NetTls use;
  WiFiClientSecure tls;
  netTrust(tls, false);  // the public CAs
  tls.setTimeout(15000);
  HTTPClient http;
  http.setReuse(false);
  http.setTimeout(15000);
  http.setConnectTimeout(NET_CONNECT_MS);
  http.setUserAgent(String("sticky-os/") + updVersion());
  if (!http.begin(tls, url.c_str())) return -101;
  http.addHeader("Accept", raw ? "application/vnd.github.raw+json" : "application/vnd.github+json");
  http.addHeader("X-GitHub-Api-Version", "2022-11-28");
  String token = cfg::str("articles.token");
  token.trim();
  if (token.length()) http.addHeader("Authorization", "Bearer " + token);
  int code = http.GET();
  if (code == 200) {
    int size = http.getSize();
    if (size > (int)sink.max) code = NET_ERR_BAD_BODY;
    else if (http.writeToStream(&sink) < 0 || sink.over) code = NET_ERR_BAD_BODY;
  }
  http.end();
  return code;
}

static String artFail(int code) {
  if (code == 404) return "GitHub: folder or file not found (or private: needs articles.token)";
  if (code == 401) return "GitHub refused the token (articles.token)";
  if (code == 403 || code == 429) return "GitHub says wait: too many requests this hour";
  if (code == NET_ERR_BAD_BODY) return "The reply was too big or broken";
  return netFailText("GitHub", code, "token");
}

bool articlesList(const ArticleSource &s, std::vector<ArticleRemote> &out, String &why) {
  ArtSink sink(ARTICLE_LIST_MAX);
  if (!sink.buf) return why = "Out of memory", false;
  int code = artGet(articlesListUrl(s), false, sink);
  if (code != 200) return why = artFail(code), false;
  if (!articlesParseListing((const char *)sink.buf, sink.len, out)) return why = "That address is a file, not a folder", false;
  return true;
}

bool articlesDownload(const ArticleSource &s, const ArticleRemote &f, uint8_t **buf, size_t *len, String &why) {
  *buf = nullptr, *len = 0;
  ArtSink sink(f.size ? f.size + 1024 : ARTICLE_MAX_BYTES);
  if (!sink.buf) return why = "Out of memory", false;
  int code = artGet(articlesFileUrl(s, f.name), true, sink);
  if (code != 200) return why = artFail(code), false;
  *buf = sink.buf, *len = sink.len;
  sink.buf = nullptr;  // the caller's now
  return true;
}
#endif
