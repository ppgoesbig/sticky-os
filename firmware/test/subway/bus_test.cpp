// The Transit app's buses (bus.cpp) and nearby stations (subway.cpp), on this computer: ./run.sh
#include <stdio.h>
#include <string.h>

#include "bus.h"
#include "subway.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

// OneBusAway's stops-for-location, version 1 (as MTA Bus Time answers), trimmed.
static const char *STOPS_V1 = R"({"code":200,"currentTime":1733500000000,"data":{"limitExceeded":false,"stops":[
 {"code":"401906","direction":"S","id":"MTA_401906","lat":40.7563,"locationType":0,"lon":-73.9862,"name":"7 AV/W 44 ST",
  "routes":[{"agency":{"id":"MTA NYCT","name":"MTA New York City Transit"},"id":"MTA NYCT_M7","shortName":"M7"},
            {"agency":{"id":"MTA NYCT"},"id":"MTA NYCT_M20","shortName":"M20"}],"wheelchairBoarding":"UNKNOWN"},
 {"code":"404040","direction":"E","id":"MTA_404040","lat":40.7555,"lon":-73.9874,"name":"W 42 ST/7 AV & B'WAY",
  "routes":[{"id":"MTA NYCT_M42","shortName":"M42"},{"id":"MTA NYCT_M42","shortName":"M42"}]},
 {"code":"999999","direction":"N","id":"MTA_999999","lat":40.80,"lon":-73.95,"name":"FAR AWAY","routes":[]}
],"outOfRange":false},"text":"OK","version":1})";

// Version 2: a list, with route ids.
static const char *STOPS_V2 = R"({"code":200,"data":{"list":[{"code":"308214","direction":"SW","id":"MTA_308214","lat":40.6773,"lon":-73.9832,
 "name":"5 AV/UNION ST","routeIds":["MTA NYCT_B63","MTA NYCT_B103+"]}],"references":{"routes":[{"id":"MTA NYCT_B63"}]}},"version":2})";

static const char *STOPS_BAD_KEY = R"({"code":401,"currentTime":1,"text":"permission denied","version":1})";

// SIRI stop monitoring, version 1 (strings), trimmed.
static const char *SIRI_V1 = R"({"Siri":{"ServiceDelivery":{"ResponseTimestamp":"2024-12-06T10:40:00.000-05:00",
 "StopMonitoringDelivery":[{"MonitoredStopVisit":[
  {"MonitoredVehicleJourney":{"LineRef":"MTA NYCT_M7","DirectionRef":"1","PublishedLineName":"M7","DestinationName":"CHELSEA 14 ST via 6 AV",
    "MonitoredCall":{"ExpectedArrivalTime":"2024-12-06T10:52:00.000-05:00","StopPointName":"7 AV/W 44 ST",
     "Extensions":{"Distances":{"PresentableDistance":"6 stops away","StopsFromCall":6}}}},"RecordedAtTime":"x"},
  {"MonitoredVehicleJourney":{"PublishedLineName":"M20","DestinationName":"SOUTH FERRY",
    "MonitoredCall":{"ExpectedArrivalTime":"2024-12-06T15:43:30Z","Extensions":{"Distances":{"PresentableDistance":"approaching"}}}}},
  {"MonitoredVehicleJourney":{"PublishedLineName":"M7","DestinationName":"CHELSEA 14 ST via 6 AV","ProgressStatus":"layover",
    "MonitoredCall":{"Extensions":{"Distances":{"PresentableDistance":"at terminal"}}}}}
 ],"ResponseTimestamp":"2024-12-06T10:40:00.000-05:00"}]}}})";

// Version 2: names are arrays.
static const char *SIRI_V2 = R"({"Siri":{"ServiceDelivery":{"StopMonitoringDelivery":[{"MonitoredStopVisit":[
  {"MonitoredVehicleJourney":{"PublishedLineName":["B63"],"DestinationName":["BAY RIDGE SHORE RD via 5 AV"],
    "MonitoredCall":{"ExpectedArrivalTime":"2024-12-06T10:45:00.000-05:00","ArrivalProximityText":"1 stop away","NumberOfStopsAway":1,
    "StopPointName":["5 AV/UNION ST"]}}}]}]}}})";

static const char *SIRI_ERROR = R"({"Siri":{"ServiceDelivery":{"StopMonitoringDelivery":[{"ErrorCondition":{"OtherError":{"ErrorText":"x"},
 "Description":"API key is not authorized."}}]}}})";

int main() {
  // Times: offsets, Z, no fraction.
  CHECK(isoTime("1970-01-01T00:00:00Z", 20) == 0);
  CHECK(isoTime("2024-12-06T10:52:00.000-05:00", 29) == 1733500320);
  CHECK(isoTime("2024-12-06T15:52:00Z", 20) == 1733500320);
  CHECK(isoTime("2024-12-06T15:52:00", 19) == 1733500320);
  CHECK(isoTime("yesterday", 9) == 0);

  // Places.
  double m = geoMetres(40.7557, -73.9876, 40.7484, -73.9857);  // Times Sq to the Empire State: about 830 m
  CHECK(m > 780 && m < 880);

  int near[5], metres[5];
  int n = subwayNearest(40.7557, -73.9876, near, metres, 5);
  CHECK(n == 5);
  CHECK(!strcmp(subwayStationName(near[0]), "Times Sq-42 St") && metres[0] < 150);
  for (int i = 1; i < n; i++) CHECK(metres[i] >= metres[i - 1]);
  n = subwayNearest(40.7178, -73.9576, near, metres, 3);  // Williamsburg
  CHECK(n == 3 && !strcmp(subwayStationName(near[0]), "Bedford Av"));

  // Stops near a place.
  BusStop s[8];
  char why[80];
  n = busParseStops(STOPS_V1, strlen(STOPS_V1), 40.7557, -73.9876, s, 8, why, sizeof why);
  CHECK(n == 3);
  CHECK(!strcmp(s[0].code, "404040") && !strcmp(s[0].dir, "E") && !strcmp(s[0].routes, "M42"));
  CHECK(!strcmp(s[0].name, "W 42 ST/7 AV & B'WAY"));
  CHECK(!strcmp(s[1].code, "401906") && !strcmp(s[1].routes, "M7 M20") && !strcmp(s[1].name, "7 AV/W 44 ST"));
  CHECK(s[0].metres < s[1].metres && !strcmp(s[2].code, "999999"));
  CHECK(busParseStops(STOPS_V1, strlen(STOPS_V1), 40.7557, -73.9876, s, 1, why, sizeof why) == 1 && !strcmp(s[0].code, "404040"));
  n = busParseStops(STOPS_V2, strlen(STOPS_V2), 40.6773, -73.9832, s, 8, why, sizeof why);
  CHECK(n == 1 && !strcmp(s[0].code, "308214") && !strcmp(s[0].routes, "B63 B103-SBS") && s[0].metres == 0);
  CHECK(busParseStops(STOPS_BAD_KEY, strlen(STOPS_BAD_KEY), 0, 0, s, 8, why, sizeof why) == -1 && !strcmp(why, "permission denied"));
  CHECK(busParseStops("<html>", 6, 0, 0, s, 8, why, sizeof why) == -1);
  CHECK(busParseStops(STOPS_V1, 100, 0, 0, s, 8, why, sizeof why) == -1);  // cut short

  // Buses at a stop.
  BusBoard b = {};
  CHECK(busParseArrivals(SIRI_V1, strlen(SIRI_V1), b, why, sizeof why));
  CHECK(b.n == 3 && !strcmp(b.name, "7 AV/W 44 ST"));
  CHECK(!strcmp(b.arr[0].route, "M20") && b.arr[0].at == 1733499810 && !strcmp(b.arr[0].away, "approaching"));
  CHECK(!strcmp(b.arr[1].route, "M7") && b.arr[1].at == 1733500320 && !strcmp(b.arr[1].dest, "CHELSEA 14 ST via 6 AV"));
  CHECK(b.arr[2].at == 0 && !strcmp(b.arr[2].away, "at terminal"));
  BusBoard b2 = {};
  CHECK(busParseArrivals(SIRI_V2, strlen(SIRI_V2), b2, why, sizeof why));
  CHECK(b2.n == 1 && !strcmp(b2.arr[0].route, "B63") && !strcmp(b2.arr[0].dest, "BAY RIDGE SHORE RD via 5 AV") && !strcmp(b2.name, "5 AV/UNION ST"));
  CHECK(!strcmp(b2.arr[0].away, "1 stop away"));
  BusBoard b3 = {};
  CHECK(!busParseArrivals(SIRI_ERROR, strlen(SIRI_ERROR), b3, why, sizeof why) && !strcmp(why, "API key is not authorized."));
  CHECK(!busParseArrivals("{\"code\":200}", 12, b3, why, sizeof why));
  const char *empty = R"({"Siri":{"ServiceDelivery":{"StopMonitoringDelivery":[{"ResponseTimestamp":"x"}]}}})";
  CHECK(busParseArrivals(empty, strlen(empty), b3, why, sizeof why) && b3.n == 0);

  // The setting, both ways.
  BusStop st[2];
  CHECK(busStopsSetting("401906 S 7 AV/W 44 ST; 308214 - 5 AV/UNION ST\n123 N extra", st, 2) == 2);
  CHECK(!strcmp(st[0].code, "401906") && !strcmp(st[0].dir, "S") && !strcmp(st[0].name, "7 AV/W 44 ST"));
  CHECK(!strcmp(st[1].code, "308214") && !st[1].dir[0] && !strcmp(st[1].name, "5 AV/UNION ST"));
  CHECK(busStopsSetting(" MTA_308214 ", st, 2) == 1 && !strcmp(st[0].code, "308214") && !st[0].name[0]);
  CHECK(busStopsSetting("Times Square", st, 2) == 0);
  char e[80];
  BusStop w = {};
  strcpy(w.code, "404040"), strcpy(w.name, "A; B");
  busStopEntry(w, e, sizeof e);
  CHECK(!strcmp(e, "404040 - A, B"));
  CHECK(busStopsSetting(e, st, 2) == 1 && !strcmp(st[0].name, "A, B"));

  printf(fails ? "bus: %d failed\n" : "bus: all passed\n", fails);
  return fails ? 1 : 0;
}
