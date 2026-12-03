// Fork: Articles sent as links (articles.h). The text work is plain C++
// (firmware/test/ebook/articles_test.cpp checks it on a computer); the
// requests are the board's.
#include "articles.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>

static bool startsWithNoCase(const std::string &s, const char *p) { return s.size() >= strlen(p) && !strncasecmp(s.c_str(), p, strlen(p)); }

bool articlesLinkOk(const char *link, std::string &out) {
  std::string s = link ? link : "";
  while (s.size() && (unsigned char)s.back() <= ' ') s.pop_back();
  while (s.size() && (unsigned char)s[0] <= ' ') s.erase(0, 1);
  out.clear();
  if (s.size() > 1000) return false;
  size_t start = startsWithNoCase(s, "https://") ? 8 : startsWithNoCase(s, "http://") ? 7 : 0;
  if (!start) return false;
  size_t hostEnd = s.find_first_of("/?#", start);
  if (hostEnd == std::string::npos) hostEnd = s.size();
  if (hostEnd - start < 3 || s.find('.', start) >= hostEnd) return false;  // a host with a dot in it
  for (unsigned char c : s)
    if (c <= ' ' || c == 0x7F) return false;
  out = s;
  return true;
}

std::string articlesReaderUrl(const std::string &link) { return "https://r.jina.ai/" + link; }

std::string articlesReplyTitle(const char *text, size_t n) {
  size_t i = 0;
  for (int line = 0; line < 6 && i < n; line++) {
    const char *nl = (const char *)memchr(text + i, '\n', n - i);
    size_t e = nl ? nl - text : n;
    std::string l(text + i, e - i);
    while (l.size() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
    if (l.compare(0, 7, "Title: ") == 0) return l.substr(7);
    i = e + 1;
  }
  return "";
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

// Characters the card can't take become spaces; runs of spaces one; at most `max` bytes, cut on a character.
static std::string cleanName(const std::string &s, size_t max) {
  std::string o;
  for (unsigned char c : s) {
    bool bad = c < 0x20 || c == 0x7F || strchr("/\\:*?\"<>|", c);
    char put = bad ? ' ' : (char)c;
    if (put == ' ' && (o.empty() || o.back() == ' ')) continue;
    o += put;
  }
  while (o.size() && (o[0] == '.' || o[0] == ' ')) o.erase(0, 1);
  if (o.size() > max) {
    size_t cut = max;
    while (cut && ((unsigned char)o[cut] & 0xC0) == 0x80) cut--;  // not in the middle of a character
    o.resize(cut);
  }
  while (o.size() && (o.back() == ' ' || o.back() == '.')) o.pop_back();
  return o;
}

std::string articlesFileName(const std::string &title, const std::string &link, const char *ext) {
  std::string base = cleanName(title, 80);
  if (base.empty()) {
    std::string s = link;
    size_t at = s.find("://");
    if (at != std::string::npos) s.erase(0, at + 3);
    size_t q = s.find_first_of("?#");
    if (q != std::string::npos) s.erase(q);
    while (s.size() && s.back() == '/') s.pop_back();
    if (s.compare(0, 4, "www.") == 0) s.erase(0, 4);
    for (char &c : s)
      if (c == '/') c = ' ';
    base = cleanName(s, 80);
  }
  if (base.empty()) base = "Article";
  return base + ext;
}

// ---------------------------------------------------------------- on the board

#ifdef ARDUINO
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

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

// One GET, following up to 4 redirects, into `sink`: the HTTP status, or a
// negative error. One TLS session at a time, each closed before the next.
static int artGet(std::string url, bool reader, ArtSink &sink) {
  for (int hop = 0; hop < 5; hop++) {
    bool https = url.compare(0, 8, "https://") == 0;
    NetTls *use = https ? new NetTls() : nullptr;
    WiFiClientSecure tls;
    WiFiClient plain;
    if (https) {
      netTrust(tls, false);  // the public CAs
      tls.setTimeout(20000);
    }
    HTTPClient http;
    http.setReuse(false);
    http.setTimeout(30000);  // Jina reads the page first: give it time
    http.setConnectTimeout(NET_CONNECT_MS);
    http.setUserAgent(String("Mozilla/5.0 (compatible; sticky-os/") + updVersion() + ")");
    bool begun = https ? http.begin(tls, url.c_str()) : http.begin(plain, url.c_str());
    if (!begun) {
      delete use;
      return -101;
    }
    if (reader) {
      http.addHeader("X-Retain-Images", "none");  // pictures can't show: leave them out
      http.addHeader("Accept", "text/plain");
    }
    const char *keys[] = {"Location"};
    http.collectHeaders(keys, 1);
    int code = http.GET();
    if (code >= 301 && code <= 308 && code != 304 && http.header("Location").length()) {
      String to = http.header("Location");
      http.end();
      delete use;
      if (to.startsWith("/")) {
        size_t s = url.find('/', url.find("://") + 3);
        url = (s == std::string::npos ? url : url.substr(0, s)) + to.c_str();
      } else url = to.c_str();
      continue;
    }
    if (code == 200) {
      int size = http.getSize();
      if (size > (int)sink.max) code = NET_ERR_BAD_BODY;
      else if (http.writeToStream(&sink) < 0 || sink.over || !sink.len) code = NET_ERR_BAD_BODY;
    }
    http.end();
    delete use;
    return code;
  }
  return -104;
}

bool articlesFetchLink(const std::string &link, uint8_t **buf, size_t *len, std::string &name, String &why) {
  *buf = nullptr, *len = 0;
  {  // Jina Reader: the article as Markdown
    ArtSink sink(ARTICLE_MAX_BYTES);
    if (!sink.buf) return why = "Out of memory", false;
    int code = artGet(articlesReaderUrl(link), true, sink);
    Serial.printf("articles: reader answered %d, %u bytes\n", code, (unsigned)sink.len);
    if (code == 200 && sink.len > 200) {
      name = articlesFileName(articlesReplyTitle((const char *)sink.buf, sink.len), link, ".md");
      *buf = sink.buf, *len = sink.len;
      sink.buf = nullptr;  // the caller's now
      return true;
    }
  }
  // The page itself, as HTML: Books keeps its text (with the site's menus).
  ArtSink sink(ARTICLE_MAX_BYTES);
  if (!sink.buf) return why = "Out of memory", false;
  int code = artGet(link, false, sink);
  Serial.printf("articles: the page itself answered %d, %u bytes\n", code, (unsigned)sink.len);
  if (code != 200) {
    why = code == NET_ERR_BAD_BODY ? String("The page is too big (over 2 MB)") : netFailText("the site", code);
    return false;
  }
  // Its <title>, for the name.
  std::string title;
  const char *b = (const char *)sink.buf;
  size_t n = std::min<size_t>(sink.len, 16384);
  for (size_t i = 0; i + 7 < n; i++)
    if (!strncasecmp(b + i, "<title", 6)) {
      const char *gt = (const char *)memchr(b + i, '>', n - i);
      const char *end = gt ? (const char *)memmem(gt, n - (gt - b), "</", 2) : nullptr;
      if (gt && end) title.assign(gt + 1, end - gt - 1);
      break;
    }
  name = articlesFileName(title, link, ".html");
  *buf = sink.buf, *len = sink.len;
  sink.buf = nullptr;
  return true;
}
#endif
