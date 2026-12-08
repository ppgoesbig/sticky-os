// Fork (v1.16): the Subway app's data, in place of the Bus app. NYC subway
// arrivals from MTA's GTFS-realtime feeds (public, no key), for one or two
// stations. Plain C++, no Arduino, so firmware/test/subway checks it on a
// computer; net.cpp fetches, subwayapp.ino draws.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <time.h>

static const int SUBWAY_MAX_STATIONS = 2;  // the stations the app shows, one at a time
static const int SUBWAY_ARR_MAX = 8;       // arrivals kept each way, soonest first
static const int SUBWAY_FEEDS_MAX = 8;     // MTA splits the lines over eight feeds

struct SubwayArrival {
  char route[4];   // "A", "7", "GS", "SI": the feed's route id, express variants as their line
  bool express;    // 6X, 7X, FX: the diamond
  char dest[40];   // the train's last stop: "Inwood-207 St"
  time_t at;       // when it's due at the station
};

struct SubwayBoard {
  bool ok;
  int station;                                // index into the station table; -1 none
  int n[2];                                   // arrivals each way: 0 northbound (N), 1 southbound (S)
  SubwayArrival arr[2][SUBWAY_ARR_MAX];
  time_t at;                                  // when it was fetched
};

// The station table (subway_stations.h): complexes as riders pick them.
int subwayStationCount();
const char *subwayStationName(int i);
const char *subwayStationIds(int i);     // "127 725 902 A27 R16"
const char *subwayStationRoutes(int i);  // "1 2 3 7 A C E N Q R W GS"

// What a route id shows on its bullet: "GS", "FS" and "H" are "S"; "SI" is "SIR".
const char *subwayRouteLabel(const char *route);

// A station's name from a stop id ("101N", "101"); "" when it isn't one.
const char *subwayStopName(const char *stopId);

// Stations whose names have every word of `query` (any order, the start of
// a word, any case: "times 42", "bedford"), best first; or the station with
// that stop id ("L08"). How many went into `out`.
int subwaySearch(const char *query, int *out, int max);

// The subway.stations setting: up to `max` stations, separated by ';' or a
// new line, each a stop id or a name (the first match). How many.
int subwayStations(const char *setting, int *out, int max);

// The feeds a station's lines are in, as paths after
// https://api-endpoint.mta.info/Dataservice/mtagtfsfeeds/ ("nyct%2Fgtfs-ace").
int subwayFeeds(int station, const char **paths, int max);

// One GTFS-realtime feed (a protobuf FeedMessage): the station's arrivals in
// it are added to `b` (each way the soonest SUBWAY_ARR_MAX, none due before
// now - 30 s). False when `buf` isn't a feed.
bool subwayParseFeed(const uint8_t *buf, size_t n, int station, time_t now, SubwayBoard &b);

// Fork (v1.17): the stations nearest a place (degrees), nearest first, with
// how far each is in metres (straight line). How many went into `out`.
int subwayNearest(double lat, double lon, int *out, int *metres, int max);
