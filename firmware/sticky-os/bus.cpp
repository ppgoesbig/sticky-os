// Fork (v1.17): see bus.h.
#include "bus.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---------------------------------------------------------------- a small JSON walker
//
// Calls `visit` with every string, number, true, false and null in the text,
// and the path to it (object keys and array indexes). Nothing is copied:
// keys and values point into the text, strings still escaped.

namespace {

struct Seg {
  const char *key;  // an object's member; null for an array's item
  int klen;
  int idx;          // an array's item; -1 for an object's member
};

struct Walk;
typedef void (*Visit)(Walk &w, const char *v, int vlen, bool str);

struct Walk {
  const char *p, *end;
  Seg path[20];
  int depth;
  bool bad;
  Visit visit;
  void *ctx;
  bool is(int i, const char *key) const {
    return i >= 0 && i < depth && path[i].key && (int)strlen(key) == path[i].klen && !memcmp(path[i].key, key, path[i].klen);
  }
};

void ws(Walk &w) {
  while (w.p < w.end && (*w.p == ' ' || *w.p == '\n' || *w.p == '\r' || *w.p == '\t')) w.p++;
}

// After the opening quote: to the closing one (w.p after it). The length, or -1.
int rawString(Walk &w, const char **start) {
  *start = w.p;
  while (w.p < w.end && *w.p != '"') w.p += *w.p == '\\' ? 2 : 1;
  if (w.p >= w.end) return w.bad = true, -1;
  int n = w.p - *start;
  w.p++;
  return n;
}

void push(Walk &w, const char *key, int klen, int idx) {
  if (w.depth < (int)(sizeof w.path / sizeof w.path[0])) w.path[w.depth] = {key, klen, idx};
  w.depth++;
}

void value(Walk &w) {
  ws(w);
  if (w.bad || w.p >= w.end) return void(w.bad = true);
  if (w.depth >= (int)(sizeof w.path / sizeof w.path[0])) return void(w.bad = true);
  char c = *w.p;
  if (c == '{') {
    w.p++;
    for (;;) {
      ws(w);
      if (w.p < w.end && *w.p == '}') return void(w.p++);
      if (w.p >= w.end || *w.p != '"') return void(w.bad = true);
      w.p++;
      const char *k;
      int kl = rawString(w, &k);
      ws(w);
      if (kl < 0 || w.p >= w.end || *w.p != ':') return void(w.bad = true);
      w.p++;
      push(w, k, kl, -1);
      value(w);
      w.depth--;
      if (w.bad) return;
      ws(w);
      if (w.p < w.end && *w.p == ',') w.p++;
      else if (w.p < w.end && *w.p == '}') return void(w.p++);
      else return void(w.bad = true);
    }
  }
  if (c == '[') {
    w.p++;
    for (int i = 0;; i++) {
      ws(w);
      if (w.p < w.end && *w.p == ']') return void(w.p++);
      push(w, nullptr, 0, i);
      value(w);
      w.depth--;
      if (w.bad) return;
      ws(w);
      if (w.p < w.end && *w.p == ',') w.p++;
      else if (w.p < w.end && *w.p == ']') return void(w.p++);
      else return void(w.bad = true);
    }
  }
  if (c == '"') {
    w.p++;
    const char *s;
    int n = rawString(w, &s);
    if (n >= 0) w.visit(w, s, n, true);
    return;
  }
  const char *s = w.p;
  while (w.p < w.end && *w.p != ',' && *w.p != '}' && *w.p != ']' && !isspace((unsigned char)*w.p)) w.p++;
  if (w.p == s) return void(w.bad = true);
  w.visit(w, s, w.p - s, false);
}

bool walk(const char *json, size_t n, Visit visit, void *ctx) {
  Walk w = {};
  w.p = json, w.end = json + n, w.visit = visit, w.ctx = ctx;
  value(w);
  return !w.bad;
}

// An escaped string into out, as UTF-8, at most cap - 1 bytes (whole characters).
void unescape(const char *s, int n, char *out, size_t cap) {
  size_t o = 0;
  auto put = [&](const char *b, size_t k) {
    if (o + k < cap) memcpy(out + o, b, k), o += k;
    else o = cap;  // full: nothing more, not half a character
  };
  for (int i = 0; i < n && o < cap;) {
    char c = s[i++];
    if (c != '\\' || i >= n) {
      put(&c, 1);
      continue;
    }
    char e = s[i++];
    if (e == 'u' && i + 4 <= n) {
      char hex[5] = {s[i], s[i + 1], s[i + 2], s[i + 3], 0};
      unsigned u = strtoul(hex, nullptr, 16);
      i += 4;
      char b[3];
      if (u < 0x80) b[0] = u ? (char)u : '?', put(b, 1);
      else if (u < 0x800) b[0] = 0xC0 | (u >> 6), b[1] = 0x80 | (u & 0x3F), put(b, 2);
      else b[0] = 0xE0 | (u >> 12), b[1] = 0x80 | ((u >> 6) & 0x3F), b[2] = 0x80 | (u & 0x3F), put(b, 3);
      continue;
    }
    char r = e == 'n' ? ' ' : e == 't' ? ' ' : e == 'r' ? ' ' : e;  // \" \\ \/ as themselves
    put(&r, 1);
  }
  if (cap) out[o < cap ? o : cap - 1] = 0;
}

}  // namespace

// ---------------------------------------------------------------- places

double geoMetres(double lat1, double lon1, double lat2, double lon2) {
  const double r = 6371000, d = M_PI / 180;
  double x = (lon2 - lon1) * d * cos((lat1 + lat2) / 2 * d), y = (lat2 - lat1) * d;
  return r * sqrt(x * x + y * y);
}

static long daysFromCivil(int y, unsigned m, unsigned d) {  // days since 1970-01-01 (Howard Hinnant's)
  y -= m <= 2;
  long era = (y >= 0 ? y : y - 399) / 400;
  unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (long)doe - 719468;
}

time_t isoTime(const char *s, size_t n) {
  char b[40];
  if (n < 19 || n >= sizeof b) return 0;
  memcpy(b, s, n);
  b[n] = 0;
  int Y, M, D, h, m, sec;
  if (sscanf(b, "%4d-%2d-%2dT%2d:%2d:%2d", &Y, &M, &D, &h, &m, &sec) != 6) return 0;
  if (M < 1 || M > 12 || D < 1 || D > 31) return 0;
  const char *z = b + 19;
  if (*z == '.')
    for (z++; isdigit((unsigned char)*z); z++) {
    }
  long off = 0;
  if (*z == '+' || *z == '-') {
    int oh = 0, om = 0;
    if (sscanf(z + 1, "%2d:%2d", &oh, &om) < 1) return 0;
    off = (oh * 60L + om) * 60 * (*z == '-' ? -1 : 1);
  } else if (*z != 'Z' && *z) return 0;
  return (time_t)(daysFromCivil(Y, M, D) * 86400L + h * 3600L + m * 60L + sec - off);
}

// ---------------------------------------------------------------- stops near a place

namespace {

const int NEAR_TMP = 64;

struct StopsCtx {
  BusStop tmp[NEAR_TMP];
  int n = 0, cur = -1;
  long code = 200;
  char text[60] = "";
};

void appendRoute(BusStop &s, const char *v, int n) {
  char r[16];
  unescape(v, n, r, sizeof r);
  const char *u = strrchr(r, '_');  // "MTA NYCT_M15+": the route id after the agency
  const char *name = u ? u + 1 : r;
  char shown[16];
  size_t k = strlen(name);
  if (k && name[k - 1] == '+') snprintf(shown, sizeof shown, "%.*s-SBS", (int)(k - 1), name);  // Select Bus Service
  else snprintf(shown, sizeof shown, "%s", name);
  for (const char *p = s.routes; (p = strstr(p, shown));) {  // already there
    size_t l = strlen(shown);
    if ((p == s.routes || p[-1] == ' ') && (p[l] == ' ' || !p[l])) return;
    p += l;
  }
  size_t have = strlen(s.routes);
  if (have + (have ? 1 : 0) + strlen(shown) >= sizeof s.routes) return;
  if (have) strcat(s.routes, " ");
  strcat(s.routes, shown);
}

void stopsVisit(Walk &w, const char *v, int n, bool str) {
  StopsCtx &c = *(StopsCtx *)w.ctx;
  if (w.depth == 1 && w.is(0, "code") && !str) c.code = atol(v);
  if (w.depth == 1 && w.is(0, "text") && str) unescape(v, n, c.text, sizeof c.text);
  if (w.depth < 4 || !w.is(0, "data") || !(w.is(1, "stops") || w.is(1, "list")) || w.path[2].idx < 0) return;
  if (w.path[2].idx != c.cur) {
    if (c.n >= NEAR_TMP) return;
    c.cur = w.path[2].idx;
    c.tmp[c.n++] = {};
  }
  if (c.cur != w.path[2].idx) return;
  BusStop &s = c.tmp[c.n - 1];
  char b[48];
  if (w.depth == 4) {
    if (w.is(3, "code") && n) unescape(v, n, s.code, sizeof s.code);
    else if (w.is(3, "id") && !s.code[0]) {  // "MTA_308214": the code after the agency
      unescape(v, n, b, sizeof b);
      const char *u = strchr(b, '_');
      snprintf(s.code, sizeof s.code, "%.11s", u ? u + 1 : b);
    } else if (w.is(3, "name")) unescape(v, n, s.name, sizeof s.name);
    else if (w.is(3, "direction")) unescape(v, n, s.dir, sizeof s.dir);
    else if (w.is(3, "lat")) s.lat = (int32_t)lround(atof(v) * 1e5);
    else if (w.is(3, "lon")) s.lon = (int32_t)lround(atof(v) * 1e5);
  } else if (w.depth == 5 && w.is(3, "routeIds") && str) appendRoute(s, v, n);
  else if (w.depth == 6 && w.is(3, "routes") && w.is(5, "shortName") && str) appendRoute(s, v, n);
}

}  // namespace

int busParseStops(const char *json, size_t n, double lat, double lon, BusStop *out, int max, char *why, size_t whyCap) {
  if (why && whyCap) why[0] = 0;
  StopsCtx *c = new StopsCtx();
  size_t at = 0;
  while (at < n && isspace((unsigned char)json[at])) at++;
  bool ok = at < n && json[at] == '{' && walk(json, n, stopsVisit, c);
  if (!ok || c->code != 200) {
    if (why && whyCap && c->text[0]) snprintf(why, whyCap, "%s", c->text);
    delete c;
    return -1;
  }
  int k = 0;
  for (int i = 0; i < c->n; i++) {
    BusStop &s = c->tmp[i];
    if (!s.code[0] || (!s.lat && !s.lon)) continue;
    s.metres = (int)lround(geoMetres(lat, lon, s.lat / 1e5, s.lon / 1e5));
    c->tmp[k++] = s;
  }
  // Nearest first (insertion: a few dozen at most).
  for (int i = 1; i < k; i++)
    for (int j = i; j > 0 && c->tmp[j].metres < c->tmp[j - 1].metres; j--) {
      BusStop t = c->tmp[j];
      c->tmp[j] = c->tmp[j - 1], c->tmp[j - 1] = t;
    }
  int m = k < max ? k : max;
  for (int i = 0; i < m; i++) out[i] = c->tmp[i];
  delete c;
  return m;
}

// ---------------------------------------------------------------- buses due at a stop

namespace {

const int ARR_TMP = 32;

struct ArrCtx {
  BusArrival tmp[ARR_TMP];
  int n = 0, cur = -1;
  bool siri = false, error = false;
  char why[80] = "";
  char name[40] = "";
};

// The level of "MonitoredStopVisit" in the path, followed by an item; -1.
int visitLevel(const Walk &w) {
  for (int i = 0; i + 1 < w.depth; i++)
    if (w.is(i, "MonitoredStopVisit") && w.path[i + 1].idx >= 0) return i;
  return -1;
}

// A field that's a string, or (SIRI 2) an array of them: the first.
bool firstString(const Walk &w, int level, bool str) { return str && (w.depth == level + 1 || (w.depth == level + 2 && w.path[level + 1].idx == 0)); }

void arrVisit(Walk &w, const char *v, int n, bool str) {
  ArrCtx &c = *(ArrCtx *)w.ctx;
  if (w.is(0, "Siri")) c.siri = true;
  for (int i = 0; i + 1 < w.depth; i++)
    if (w.is(i, "ErrorCondition")) {
      c.error = true;
      if (str && w.is(w.depth - 1, "Description") && !c.why[0]) unescape(v, n, c.why, sizeof c.why);
      if (str && (w.depth >= 2 && w.is(w.depth - 2, "Description")) && !c.why[0]) unescape(v, n, c.why, sizeof c.why);
      return;
    }
  int L = visitLevel(w);
  if (L < 0 || w.depth < L + 4 || !w.is(L + 2, "MonitoredVehicleJourney")) return;
  int idx = w.path[L + 1].idx;
  if (idx != c.cur) {
    if (c.n >= ARR_TMP) return;
    c.cur = idx;
    c.tmp[c.n++] = {};
  }
  if (idx != c.cur) return;
  BusArrival &a = c.tmp[c.n - 1];
  int f = L + 3;  // the journey's field
  if (w.is(f, "PublishedLineName") && firstString(w, f, str) && !a.route[0]) unescape(v, n, a.route, sizeof a.route);
  else if (w.is(f, "DestinationName") && firstString(w, f, str) && !a.dest[0]) unescape(v, n, a.dest, sizeof a.dest);
  else if (w.is(f, "MonitoredCall") && w.depth > f + 1) {
    int g = f + 1;
    if (w.is(g, "ExpectedArrivalTime") && str) a.at = isoTime(v, n);
    else if (w.is(g, "ExpectedDepartureTime") && str && !a.at) a.at = isoTime(v, n);
    else if (w.is(g, "StopPointName") && firstString(w, g, str) && !c.name[0]) unescape(v, n, c.name, sizeof c.name);
    else if (w.is(g, "Extensions") && w.is(g + 1, "Distances") && w.is(g + 2, "PresentableDistance") && str)
      unescape(v, n, a.away, sizeof a.away);
    else if (w.is(g, "ArrivalProximityText") && firstString(w, g, str))  // SIRI 2's name for it
      unescape(v, n, a.away, sizeof a.away);
  }
}

}  // namespace

bool busParseArrivals(const char *json, size_t n, BusBoard &b, char *why, size_t whyCap) {
  if (why && whyCap) why[0] = 0;
  ArrCtx *c = new ArrCtx();
  bool ok = walk(json, n, arrVisit, c) && c->siri;
  if (!ok || (c->error && !c->n)) {
    if (why && whyCap && c->why[0]) snprintf(why, whyCap, "%s", c->why);
    delete c;
    return false;
  }
  // Those with a time, soonest first; then those without, as they came.
  BusArrival *t = c->tmp;
  int k = c->n;
  for (int i = 1; i < k; i++)
    for (int j = i; j > 0; j--) {
      bool aTimed = t[j].at != 0, bTimed = t[j - 1].at != 0;
      bool before = aTimed && (!bTimed || t[j].at < t[j - 1].at);
      if (!before) break;
      BusArrival x = t[j];
      t[j] = t[j - 1], t[j - 1] = x;
    }
  b.n = k < BUS_ARR_MAX ? k : BUS_ARR_MAX;
  for (int i = 0; i < b.n; i++) b.arr[i] = t[i];
  if (c->name[0]) snprintf(b.name, sizeof b.name, "%s", c->name);
  delete c;
  return true;
}

// ---------------------------------------------------------------- the setting

int busStopsSetting(const char *setting, BusStop *out, int max) {
  int k = 0;
  for (const char *p = setting; *p && k < max;) {
    const char *e = p;
    while (*e && *e != ';' && *e != '\n') e++;
    const char *a = p, *z = e;
    while (a < z && isspace((unsigned char)*a)) a++;
    while (z > a && isspace((unsigned char)z[-1])) z--;
    p = *e ? e + 1 : e;
    if (a == z) continue;
    BusStop s = {};
    const char *q = a;
    while (q < z && !isspace((unsigned char)*q)) q++;
    snprintf(s.code, sizeof s.code, "%.*s", (int)(q - a), a);
    if (!strncmp(s.code, "MTA_", 4)) memmove(s.code, s.code + 4, strlen(s.code + 4) + 1);
    while (q < z && isspace((unsigned char)*q)) q++;
    const char *d = q;
    while (q < z && !isspace((unsigned char)*q)) q++;
    if (q > d) snprintf(s.dir, sizeof s.dir, "%.*s", (int)(q - d), d);
    if (!strcmp(s.dir, "-")) s.dir[0] = 0;
    while (q < z && isspace((unsigned char)*q)) q++;
    snprintf(s.name, sizeof s.name, "%.*s", (int)(z - q), q);
    bool digits = s.code[0];
    for (const char *c = s.code; *c; c++) digits &= isdigit((unsigned char)*c) != 0;
    if (digits) out[k++] = s;
  }
  return k;
}

void busStopEntry(const BusStop &s, char *out, size_t cap) {
  char name[sizeof s.name];
  snprintf(name, sizeof name, "%s", s.name);
  for (char *c = name; *c; c++)
    if (*c == ';' || *c == '\n') *c = ',';
  snprintf(out, cap, "%s %s %s", s.code, s.dir[0] ? s.dir : "-", name);
}
