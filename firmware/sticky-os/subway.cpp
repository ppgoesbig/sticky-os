// Fork (v1.16): see subway.h.
#include "subway.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "subway_stations.h"

static const int STATIONS = sizeof SUBWAY_STATIONS / sizeof SUBWAY_STATIONS[0];
static const int STOPS = sizeof SUBWAY_STOPS / sizeof SUBWAY_STOPS[0];

int subwayStationCount() { return STATIONS; }
const char *subwayStationName(int i) { return i >= 0 && i < STATIONS ? SUBWAY_STATIONS[i].name : ""; }
const char *subwayStationIds(int i) { return i >= 0 && i < STATIONS ? SUBWAY_STATIONS[i].ids : ""; }
const char *subwayStationRoutes(int i) { return i >= 0 && i < STATIONS ? SUBWAY_STATIONS[i].routes : ""; }

const char *subwayRouteLabel(const char *r) {
  if (!strcmp(r, "GS") || !strcmp(r, "FS") || !strcmp(r, "H")) return "S";
  if (!strcmp(r, "SI") || !strcmp(r, "SS")) return "SIR";
  return r;
}

// A stop id without its direction: "101N" -> "101" (into out, 8 bytes).
static void parentOf(const char *id, size_t len, char *out) {
  if (len > 7) len = 7;
  memcpy(out, id, len);
  out[len] = 0;
  if (len == 4 && (out[3] == 'N' || out[3] == 'S')) out[3] = 0;
}

const char *subwayStopName(const char *stopId) {
  char p[8];
  parentOf(stopId, strlen(stopId), p);
  int lo = 0, hi = STOPS - 1;  // the table is sorted by id
  while (lo <= hi) {
    int mid = (lo + hi) / 2, c = strcmp(SUBWAY_STOPS[mid].id, p);
    if (!c) return SUBWAY_STOPS[mid].name;
    if (c < 0) lo = mid + 1;
    else hi = mid - 1;
  }
  return "";
}

// An id among the space-separated ones.
static bool hasWord(const char *list, const char *w, size_t wl) {
  for (const char *p = list; *p;) {
    while (*p == ' ') p++;
    const char *e = p;
    while (*e && *e != ' ') e++;
    if ((size_t)(e - p) == wl && !strncmp(p, w, wl)) return true;
    p = e;
  }
  return false;
}

// Lower case letters and digits; anything else ends a word.
static bool wordStartsWith(const char *name, const char *w, size_t wl) {
  for (const char *p = name; *p;) {
    while (*p && !isalnum((unsigned char)*p)) p++;
    if (!*p) break;
    size_t k = 0;
    while (k < wl && p[k] && tolower((unsigned char)p[k]) == w[k]) k++;
    if (k == wl) return true;
    while (*p && isalnum((unsigned char)*p)) p++;
  }
  return false;
}

int subwaySearch(const char *query, int *out, int max) {
  char words[6][24];
  int nw = 0;
  for (const char *p = query; *p && nw < 6;) {
    while (*p && !isalnum((unsigned char)*p)) p++;
    size_t k = 0;
    while (*p && isalnum((unsigned char)*p)) {
      if (k < sizeof words[0] - 1) words[nw][k++] = tolower((unsigned char)*p);
      p++;
    }
    if (k) words[nw][k] = 0, nw++;
  }
  if (!nw || max <= 0) return 0;
  int n = 0;
  // A stop id, as typed ("l08", "127"): that station first.
  if (nw == 1) {
    char up[24];
    size_t l = strlen(words[0]);
    for (size_t i = 0; i <= l; i++) up[i] = toupper((unsigned char)words[0][i]);
    for (int i = 0; i < STATIONS && n < max; i++)
      if (hasWord(SUBWAY_STATIONS[i].ids, up, l)) out[n++] = i;
  }
  // Names: those that start with the first word, then the rest.
  for (int pass = 0; pass < 2; pass++)
    for (int i = 0; i < STATIONS && n < max; i++) {
      const char *name = SUBWAY_STATIONS[i].name;
      bool all = true;
      for (int w = 0; w < nw && all; w++) all = wordStartsWith(name, words[w], strlen(words[w]));
      if (!all) continue;
      bool first = !strncasecmp(name, words[0], strlen(words[0]));
      if (first != (pass == 0)) continue;
      bool dup = false;
      for (int k = 0; k < n; k++) dup |= out[k] == i;
      if (!dup) out[n++] = i;
    }
  return n;
}

int subwayStations(const char *setting, int *out, int max) {
  int n = 0;
  for (const char *p = setting; *p && n < max;) {
    const char *e = p;
    while (*e && *e != ';' && *e != '\n' && *e != ',') e++;
    char item[64];
    size_t l = e - p < (long)sizeof item - 1 ? e - p : sizeof item - 1;
    memcpy(item, p, l);
    item[l] = 0;
    int found;
    if (subwaySearch(item, &found, 1) == 1) {
      bool dup = false;
      for (int k = 0; k < n; k++) dup |= out[k] == found;
      if (!dup) out[n++] = found;
    }
    p = *e ? e + 1 : e;
  }
  return n;
}

static const char *feedOf(const char *route, size_t l) {
  static const struct { const char *routes, *feed; } F[] = {
      {"1 2 3 4 5 6 7 GS 6X 7X", "nyct%2Fgtfs"},      {"A C E H FS", "nyct%2Fgtfs-ace"}, {"B D F M FX", "nyct%2Fgtfs-bdfm"},
      {"G", "nyct%2Fgtfs-g"},                          {"J Z", "nyct%2Fgtfs-jz"},          {"N Q R W", "nyct%2Fgtfs-nqrw"},
      {"L", "nyct%2Fgtfs-l"},                          {"SI SS", "nyct%2Fgtfs-si"},
  };
  for (auto &f : F)
    if (hasWord(f.routes, route, l)) return f.feed;
  return nullptr;
}

int subwayFeeds(int station, const char **paths, int max) {
  int n = 0;
  const char *rs = subwayStationRoutes(station);
  for (const char *p = rs; *p;) {
    while (*p == ' ') p++;
    const char *e = p;
    while (*e && *e != ' ') e++;
    const char *f = e > p ? feedOf(p, e - p) : nullptr;
    bool dup = !f;
    for (int k = 0; k < n && !dup; k++) dup = !strcmp(paths[k], f);
    if (!dup && n < max) paths[n++] = f;
    p = e;
  }
  return n;
}

// ---------------------------------------------------------------- protobuf

namespace {

struct Reader {
  const uint8_t *p, *end;
  bool bad = false;
  bool more() const { return !bad && p < end; }
  uint64_t varint() {
    uint64_t v = 0;
    for (int s = 0; s < 64; s += 7) {
      if (p >= end) return bad = true, 0;
      uint8_t b = *p++;
      v |= (uint64_t)(b & 0x7f) << s;
      if (!(b & 0x80)) return v;
    }
    return bad = true, 0;
  }
  // A field's key: its number and wire type.
  bool key(uint32_t &field, int &wire) {
    uint64_t k = varint();
    field = (uint32_t)(k >> 3), wire = (int)(k & 7);
    return !bad;
  }
  // A length-delimited field's bytes.
  Reader sub() {
    uint64_t l = varint();
    Reader r{p, p};
    if (bad || l > (uint64_t)(end - p)) return bad = true, r;
    r.end = p + l;
    p += l;
    return r;
  }
  void skip(int wire) {
    switch (wire) {
      case 0: varint(); break;
      case 1: if (end - p < 8) bad = true; else p += 8; break;
      case 2: sub(); break;
      case 5: if (end - p < 4) bad = true; else p += 4; break;
      default: bad = true;
    }
  }
};

// StopTimeEvent: its time (field 2).
int64_t eventTime(Reader r) {
  uint32_t f;
  int w;
  int64_t t = 0;
  while (r.more() && r.key(f, w)) {
    if (f == 2 && w == 0) t = (int64_t)r.varint();
    else r.skip(w);
  }
  return t;
}

struct Match {
  int dir;
  int64_t at;
};

void keep(SubwayBoard &b, int dir, const SubwayArrival &a) {
  int &n = b.n[dir];
  SubwayArrival *list = b.arr[dir];
  int at = n;
  while (at > 0 && list[at - 1].at > a.at) at--;
  if (at >= SUBWAY_ARR_MAX) return;
  int last = n < SUBWAY_ARR_MAX ? n : SUBWAY_ARR_MAX - 1;
  for (int i = last; i > at; i--) list[i] = list[i - 1];
  list[at] = a;
  if (n < SUBWAY_ARR_MAX) n++;
}

// One TripUpdate: the train's route, its stops; the station's among them.
void tripUpdate(Reader r, int station, time_t now, SubwayBoard &b) {
  const char *ids = subwayStationIds(station);
  char route[4] = "";
  char lastStop[8] = "";
  Match m[4];
  int nm = 0;
  uint32_t f;
  int w;
  while (r.more() && r.key(f, w)) {
    if (f == 1 && w == 2) {  // TripDescriptor: route_id (5)
      Reader t = r.sub();
      uint32_t tf;
      int tw;
      while (t.more() && t.key(tf, tw)) {
        if (tf == 5 && tw == 2) {
          Reader s = t.sub();
          size_t l = s.end - s.p < 3 ? s.end - s.p : 3;
          memcpy(route, s.p, l);
          route[l] = 0;
        } else t.skip(tw);
      }
    } else if (f == 2 && w == 2) {  // StopTimeUpdate: stop_id (4), arrival (2), departure (3)
      Reader u = r.sub();
      uint32_t uf;
      int uw;
      int64_t arrive = 0, depart = 0;
      const uint8_t *id = nullptr;
      size_t idLen = 0;
      while (u.more() && u.key(uf, uw)) {
        if (uf == 4 && uw == 2) {
          Reader s = u.sub();
          id = s.p, idLen = s.end - s.p;
        } else if (uf == 2 && uw == 2) arrive = eventTime(u.sub());
        else if (uf == 3 && uw == 2) depart = eventTime(u.sub());
        else u.skip(uw);
      }
      if (!id || !idLen) continue;
      parentOf((const char *)id, idLen, lastStop);
      char dirCh = idLen == 4 ? (char)id[3] : 0;
      if ((dirCh == 'N' || dirCh == 'S') && hasWord(ids, lastStop, strlen(lastStop)) && nm < 4) {
        int64_t t = arrive ? arrive : depart;
        if (t >= (int64_t)now - 30) m[nm++] = {dirCh == 'N' ? 0 : 1, t};
      }
    } else r.skip(w);
  }
  if (r.bad || !nm || !route[0]) return;
  SubwayArrival a = {};
  bool x = route[1] == 'X' && route[2] == 0;
  memcpy(a.route, route, sizeof a.route);  // route: 3 letters at most, and its 0
  if (x) a.route[1] = 0;
  a.express = x;
  const char *dest = subwayStopName(lastStop);
  snprintf(a.dest, sizeof a.dest, "%s", dest);
  if (hasWord(ids, lastStop, strlen(lastStop))) return;  // it ends here: not a train to catch
  for (int i = 0; i < nm; i++) {
    a.at = (time_t)m[i].at;
    keep(b, m[i].dir, a);
  }
}

}  // namespace

bool subwayParseFeed(const uint8_t *buf, size_t n, int station, time_t now, SubwayBoard &b) {
  if (station < 0 || station >= STATIONS) return false;
  Reader r{buf, buf + n};
  uint32_t f;
  int w;
  bool header = false;
  while (r.more() && r.key(f, w)) {
    if (f == 1 && w == 2) header = true, r.sub();
    else if (f == 2 && w == 2) {  // FeedEntity: trip_update (3)
      Reader e = r.sub();
      uint32_t ef;
      int ew;
      while (e.more() && e.key(ef, ew)) {
        if (ef == 3 && ew == 2) tripUpdate(e.sub(), station, now, b);
        else e.skip(ew);
      }
    } else r.skip(w);
  }
  return header && !r.bad;
}

// ---------------------------------------------------------------- near a place (fork, v1.17)

int subwayNearest(double lat, double lon, int *out, int *metres, int max) {
  int n = 0;
  const double d = M_PI / 180, k = cos(lat * d);
  for (int i = 0; i < STATIONS; i++) {
    double x = (SUBWAY_STATIONS[i].lon / 1e5 - lon) * d * k, y = (SUBWAY_STATIONS[i].lat / 1e5 - lat) * d;
    int m = (int)lround(6371000 * sqrt(x * x + y * y));
    int j = n < max ? n++ : max;  // where it goes: at the end, or nowhere when farther than all kept
    while (j > 0 && metres[j - 1] > m) {
      if (j < max) out[j] = out[j - 1], metres[j] = metres[j - 1];
      j--;
    }
    if (j < max) out[j] = i, metres[j] = m;
  }
  return n;
}
