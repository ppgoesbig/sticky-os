// The Subway app's data (subway.cpp) on a computer: ./run.sh
#include <stdio.h>
#include <string.h>
#include <string>
#include "subway.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

// A small protobuf writer, to build feeds as MTA's look.
struct Pb {
  std::string b;
  void varint(uint64_t v) { do { uint8_t c = v & 0x7f; v >>= 7; b += (char)(c | (v ? 0x80 : 0)); } while (v); }
  void key(int f, int w) { varint((uint64_t)f << 3 | w); }
  void str(int f, const std::string &s) { key(f, 2); varint(s.size()); b += s; }
  void num(int f, uint64_t v) { key(f, 0); varint(v); }
  void msg(int f, const Pb &m) { str(f, m.b); }
};

static Pb stop(const char *id, int64_t arrive, int64_t depart) {
  Pb u, a, d;
  if (arrive) { a.num(2, arrive); u.msg(2, a); }
  if (depart) { d.num(2, depart); u.msg(3, d); }
  u.str(4, id);
  u.num(1001, 0);  // an extension field the parser skips (NYCT's is a message; a varint here)
  return u;
}

static Pb trip(const char *route, std::initializer_list<Pb> stops) {
  Pb td, tu, e;
  td.str(1, std::string("trip-") + route);
  td.str(3, "20261206");
  td.str(5, route);
  tu.msg(1, td);
  for (const Pb &s : stops) tu.msg(2, s);
  tu.num(4, 1765000000);
  e.str(1, "1");
  e.msg(3, tu);
  return e;
}

int main() {
  // Stations and search.
  int ts[8];
  int n = subwaySearch("times sq", ts, 8);
  CHECK(n >= 1);
  CHECK(!strcmp(subwayStationName(ts[0]), "Times Sq-42 St"));
  CHECK(strstr(subwayStationIds(ts[0]), "127") && strstr(subwayStationIds(ts[0]), "R16"));
  n = subwaySearch("bedford", ts, 8);
  CHECK(n >= 1 && !strcmp(subwayStationName(ts[0]), "Bedford Av"));
  n = subwaySearch("L08", ts, 8);
  CHECK(n >= 1 && !strcmp(subwayStationName(ts[0]), "Bedford Av"));
  n = subwaySearch("42 times", ts, 8);
  CHECK(n >= 1 && !strcmp(subwayStationName(ts[0]), "Times Sq-42 St"));
  CHECK(subwaySearch("nowhere at all", ts, 8) == 0);
  CHECK(!strcmp(subwayStopName("101N"), "Van Cortlandt Park-242 St"));
  CHECK(!strcmp(subwayStopName("101"), "Van Cortlandt Park-242 St"));
  CHECK(!strcmp(subwayStopName("ZZZ"), ""));
  CHECK(!strcmp(subwayRouteLabel("GS"), "S") && !strcmp(subwayRouteLabel("SI"), "SIR") && !strcmp(subwayRouteLabel("A"), "A"));

  int st[2];
  CHECK(subwayStations("Bedford Av; times sq\n", st, 2) == 2);
  int times = st[1];
  CHECK(!strcmp(subwayStationName(times), "Times Sq-42 St"));
  CHECK(subwayStations("", st, 2) == 0);

  const char *feeds[8];
  n = subwayFeeds(times, feeds, 8);
  CHECK(n == 3);  // 1 2 3 7 and the shuttle, A C E, N Q R W
  bool ace = false;
  for (int i = 0; i < n; i++) ace |= !strcmp(feeds[i], "nyct%2Fgtfs-ace");
  CHECK(ace);

  // A feed: a 1 train uptown through Times Sq (127N), a 2 downtown (127S) ending
  // further on, a 7X express, one ending at Times Sq (not shown), and a stale one.
  time_t now = 1765000000;
  Pb feed, header;
  header.str(1, "2.0");
  header.num(3, now);
  feed.msg(1, header);
  feed.msg(2, trip("1", {stop("128N", now + 60, now + 90), stop("127N", now + 240, now + 270), stop("101N", now + 2400, 0)}));
  feed.msg(2, trip("2", {stop("127S", 0, now + 120), stop("137S", now + 600, 0), stop("247S", now + 3000, 0)}));
  feed.msg(2, trip("7X", {stop("725S", now + 400, 0), stop("726S", now + 500, 0)}));
  feed.msg(2, trip("GS", {stop("901S", now + 100, 0), stop("902S", now + 200, 0)}));   // ends here
  feed.msg(2, trip("3", {stop("127N", now - 300, 0), stop("301N", now + 900, 0)}));    // gone
  SubwayBoard b = {};
  b.station = times;
  CHECK(subwayParseFeed((const uint8_t *)feed.b.data(), feed.b.size(), times, now, b));
  CHECK(b.n[0] == 1);
  CHECK(!strcmp(b.arr[0][0].route, "1") && b.arr[0][0].at == now + 240 && !strcmp(b.arr[0][0].dest, "Van Cortlandt Park-242 St"));
  CHECK(b.n[1] == 2);
  CHECK(!strcmp(b.arr[1][0].route, "2") && b.arr[1][0].at == now + 120);  // no arrival: its departure
  CHECK(!strcmp(b.arr[1][1].route, "7") && b.arr[1][1].express && b.arr[1][1].at == now + 400);
  CHECK(!strcmp(b.arr[1][1].dest, subwayStopName("726")));

  // Soonest kept: more than SUBWAY_ARR_MAX, in any order.
  SubwayBoard many = {};
  Pb big;
  big.msg(1, header);
  for (int i = 20; i > 0; i--) big.msg(2, trip("A", {stop("A27S", now + i * 60, 0), stop("A55S", now + 5000, 0)}));
  CHECK(subwayParseFeed((const uint8_t *)big.b.data(), big.b.size(), times, now, many));
  CHECK(many.n[1] == SUBWAY_ARR_MAX);
  for (int i = 0; i < SUBWAY_ARR_MAX; i++) CHECK(many.arr[1][i].at == now + (i + 1) * 60);

  // Not a feed: truncated, or no header.
  SubwayBoard junk = {};
  CHECK(!subwayParseFeed((const uint8_t *)feed.b.data(), feed.b.size() - 3, times, now, junk));
  CHECK(!subwayParseFeed((const uint8_t *)"<html>", 6, times, now, junk));

  printf(fails ? "subway: %d failed\n" : "subway: all passed\n", fails);
  return fails ? 1 : 0;
}
