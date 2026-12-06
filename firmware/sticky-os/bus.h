// Fork (v1.17): NYC buses for the Transit app (subwayapp.ino), from MTA Bus
// Time: the stops near a place (its OneBusAway API) and the buses due at a
// stop (its SIRI API). Both need a free key (bus.key). Plain C++, no Arduino,
// so firmware/test/subway checks it on a computer; net.cpp fetches.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <time.h>

static const int BUS_MAX_STOPS = 2;  // the stops the app shows, one at a time
static const int BUS_ARR_MAX = 8;    // buses kept for a stop, soonest first
static const int BUS_NEAR_MAX = 8;   // stops kept near a place, nearest first

struct BusArrival {
  char route[10];   // "M15", "M15-SBS", "Bx12"
  char dest[40];    // the headsign: "SOUTH FERRY via 2 AV"
  time_t at;        // the prediction; 0 when there's none (at the terminal): see away
  char away[20];    // MTA's "2 stops away", "approaching", "at stop", "1.4 miles away"
};

struct BusBoard {
  bool ok;
  char code[12];    // the stop's code ("308214"), which this is for
  char name[40];    // its name, when the reply has it
  int n;
  BusArrival arr[BUS_ARR_MAX];
  time_t at;        // when it was fetched
};

struct BusStop {
  char code[12];    // "308214"
  char name[40];    // "5 AV/UNION ST"
  char dir[4];      // which way the buses go from it: "N", "SW"; "" not known
  char routes[40];  // "B63 B103"
  int32_t lat, lon; // 1e-5 degrees
  int metres;       // from the place asked about
};

// Metres between two places, in degrees (near enough for a city).
double geoMetres(double lat1, double lon1, double lat2, double lon2);

// ISO 8601 ("2015-06-04T10:46:08.361-04:00", "...Z") as a time; 0 when it isn't one.
time_t isoTime(const char *s, size_t n);

// A stops-for-location reply (OneBusAway JSON, version 1 or 2): the stops in
// it nearest (lat, lon) first, at most `max`. -1 when it isn't one; the
// reply's error text, when it has one, into `why` (at most whyCap bytes).
int busParseStops(const char *json, size_t n, double lat, double lon, BusStop *out, int max, char *why, size_t whyCap);

// A SIRI stop-monitoring reply (JSON): its buses into `b` (b.n, b.arr, b.name;
// soonest first, those without a time after). False when it isn't one, or
// it's an error (the error's text into `why`).
bool busParseArrivals(const char *json, size_t n, BusBoard &b, char *why, size_t whyCap);

// The bus.stops setting, "308214 N 5 AV/UNION ST; 401906 SW ...": each stop's
// code, direction ("-" none) and name. How many (at most max).
int busStopsSetting(const char *setting, BusStop *out, int max);
// One stop as that setting writes it, into out.
void busStopEntry(const BusStop &s, char *out, size_t cap);

// The Transit app's places (subwayapp.ino), here for the sketch's prototypes.
struct TransitPlace {
  bool bus;
  int index;     // among the stations, or the stops
  int station;   // a station: the table's
  BusStop stop;  // a stop: from the setting
};
