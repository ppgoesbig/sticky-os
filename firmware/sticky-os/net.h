// WiFi, the clock, and the things fetched from the network. Every address,
// login and place comes from the settings (config.h); nothing here is
// compiled in.
#pragma once
#include <Arduino.h>
#include <WiFiClientSecure.h>
#include <vector>

#include "subway.h"
#include "bus.h"

struct Weather {
  bool ok;
  float temp, wind;       // now: degrees C, km/h
  int humidity, code;     // now: percent, WMO weather code
  int days;               // forecast days filled in below, today first
  int dayCode[5];
  float dayMax[5], dayMin[5];
  long dayDate[5];        // the forecast's own dates, 20261113: matched to the calendar by date, not by place
  time_t at;              // when it was fetched
};

// One day's hourly forecast (Weather -> tap a day), fetched on demand and
// kept for the session. Kept in PSRAM by the app (about 230 bytes a day).
struct HourlyDay {
  long date;              // 20261114; 0: empty
  int hours;              // filled in below, from 00:00 local time (24; 23 or 25 on a clock change)
  int16_t temp10[25];     // tenths of a degree C
  int8_t rainPct[25];     // precipitation probability, percent; -1: not given
  uint16_t rain10[25];    // precipitation, tenths of a mm
  uint16_t wind10[25];    // tenths of km/h
  uint8_t code[25];       // WMO weather code
  time_t at;              // when it was fetched
};

// The forecast's entry for the local date of `day`; -1 when it has none
// (the forecast is older than that day, or doesn't reach it).
int weatherDayIndex(const Weather &w, time_t day);
long localDate(time_t t);  // 20261113

struct ClaudeUsage {
  bool ok;
  int weekPct, fablePct;          // the week, all models and Fable only; -1: not published
  long weekReset, fableReset;     // unix seconds, 0: not published
  long ageSeconds;                // how old the numbers were when they were published
  time_t at;
};

// Early in setup(), before the network task: loads what both tasks read
// (your CA, where the weather is for) so nothing is set up lazily twice.
void netBegin();

// Joins the first saved network that answers; false if none. The radio's
// lock is taken per network, so the setup protocol gets in between.
// inRange: set true when some saved network answered at all (it is in
// range, even if it refused), false when none was found.
bool netConnect(bool *inRange = nullptr);
bool netUp();
int netBars();            // 0 (no link) to 4
int rssiBars(int rssi);   // the same for a signal strength in dBm
bool timeKnown();
void netApplyTimezone();  // device.timezone, for the clock and localtime()
String netTimezone();     // the POSIX TZ in use (device.timezone, or the weather's); network task only

// What each app needs set up (the settings), for its "set this up" screen.
bool weatherConfigured();   // weather.locate, or weather.lat and weather.lon, or (fork) weather.place
bool claudeConfigured();    // mqtt.host and claude.topic
bool telemetryConfigured(); // telemetry.enabled and mqtt.host
bool subwayConfigured();    // fork (v1.16): subway.stations names a station

bool weatherLocate();          // finds the town: (fork) the typed one first, else from the internet address; false if it can't
bool weatherKnowsWhere();      // coordinates known: set, or found
const char *weatherPlace();    // the town the forecast is for ("" if none)
// False, with a short plain reason for the screen in `error`, if they failed.
bool fetchWeather(Weather &w, String &error);
bool fetchClaude(ClaudeUsage &c, String &error);
bool fetchHourly(long date, HourlyDay &out, String &error);
// Fork (v1.16): a subway station's arrivals (subway.h), from each MTA
// GTFS-realtime feed its lines are in. b.station says which; b is filled in.
bool fetchSubway(SubwayBoard &b, String &error);

// Fork (v1.17): where the board is, for the Transit app's "near you". First
// from the WiFi networks it sees (beaconDB, a free open database: a street or
// two), else weather.lat / weather.lon when they're set, else the internet
// address (a part of town at best). how: "wifi", "set", "address".
struct NetPlace {
  double lat, lon;
  int metres;       // how sure, about
  const char *how;
};
bool netLocate(NetPlace &p, String &error);
// Fork: the time zone where the board is: from the WiFi networks it sees, else
// from its internet address (never from weather.lat / weather.lon, which stay
// home when the board travels).
struct NetZone {
  char name[48];     // "America/Chicago"
  int32_t offset;    // seconds east of UTC, now
  bool sure;         // false: only the address, and it's a phone network's or a VPN's, which can be in another region
  const char *how;   // "wifi", "address"
};
bool netAccessPoint(uint8_t mac[6]);  // the one the board is on; false (and zeros) off WiFi
bool netFindZone(NetZone &z, String &error);
bool busConfigured();  // bus.key
// MTA Bus Time (bus.h): the stops near a place, nearest first (n in, how many out).
bool fetchBusStops(double lat, double lon, BusStop *out, int &n, String &error);
// The buses due at the stop b.code.
bool fetchBus(BusBoard &b, String &error);

// Every network wait is bounded: TLS handshakes 8 s, connects 5 s.
static const int NET_HANDSHAKE_S = 8;
static const int NET_CONNECT_MS = 5000;

// An HTTP status (or a negative HTTPClient error) in plain words for the
// screen, in the board's language: "Can't reach InfluxDB.", "InfluxDB
// rejected the token.", ... `who` is the service as it reads mid-sentence
// (T(S_N_SVC_WEATHER): "the weather service", or a name: "InfluxDB"); a
// sentence that starts with it gets its first letter up. `secret` is what it
// checks: "key", "token" or "login" (these three words, untranslated).
String netFailText(const char *who, int code, const char *secret = "key");
String capFirst(const String &s);  // the first letter in upper case: "the relay ..." -> "The relay ..."
static const int NET_ERR_BAD_BODY = -200;  // for netFailText: the reply came broken, or too long

// Reads an HTTP reply's body, `max` bytes at most (a reply that's longer
// is refused, not cut): false when it's too long or the read failed.
class HTTPClient;
bool netReadBody(HTTPClient &http, String &out, size_t max);

// Fork: call from a stream's write() while HTTPClient's writeToStream() runs.
// Its loop only yields with delay(0), which never lets core 0's idle task in;
// a big, fast reply (a calendar feed, an update) kept the network task busy
// past the task watchdog's 5 s and the board restarted, over and over. This
// sleeps one tick once 100 ms have gone by without one.
void netBreathe();

// Fork (v1.17.1): the CPU at full speed while the network works. v1.16 runs the
// CPU at 80 MHz when nobody's using the board; a TLS handshake's key exchange
// (software elliptic-curve maths that never yields) then took the network task
// past the task watchdog's 5 s on core 0, and the board restarted every 30
// minutes, at the weather's refresh. A NetTls holds one of these, and the
// network task holds one around each round of fetches (a calendar's expansion
// runs after its TLS session has closed).
struct NetFast {
  NetFast();
  ~NetFast();
};
int netFastHeld();                // NetFasts held now: fork_power.ino keeps the CPU at 240 MHz while any is
bool netCpuMhz(int mhz);          // the CPU's speed, set from either task (one at a time); true when it is that now

// TLS sessions open now, for telemetry: each costs 40-50 KB of internal
// RAM. Hold a NetTls while one is open.
struct NetTls {
  NetTls();
  ~NetTls();
  struct NetFast fast;  // fork (v1.17.1): full speed for the handshake
};
int netTlsPeak();                 // the most open at once since the last call (then reset)

int netTlsOpen();  // fork (v1.16): TLS sessions open now (fork_power.ino keeps WiFi's light power save while any is)
uint32_t netTlsLowestBlock();     // the smallest largest-free-internal-block seen as one opened (then reset)

// TLS for a connection: `own` servers (the broker, the relay, InfluxDB) are
// checked against your own CA when mqtt.ca is set; everything else, and
// your own servers without it, against ESP-IDF's public CA bundle.
void netTrust(WiFiClientSecure &tls, bool own);

// For the Settings and About screens.
String netName();     // the network's name, "" when not connected
String netAddress();  // this board's IP address
int netSignal();      // dBm
String netMac();
extern bool netDemo;   // screenshots: show made-up network names, addresses and town
bool netReconnect();  // drops the link and joins again

// Settings -> WiFi, run on the network task. A scan: the networks in range,
// strongest first, one entry per name. A join: that network now, for
// `timeoutMs` at most; false and the reason in `why` if it didn't work (the
// board is then off WiFi until the next netConnect()).
struct NetSeen {
  String ssid;
  int rssi;
  bool secure;
};
bool netScan(std::vector<NetSeen> &out, String &why);
bool netSeesAny(const std::vector<String> &ssids);  // a scan: is one of these in range?
bool netJoin(const String &ssid, const String &pass, String &why, uint32_t timeoutMs = 15000);

// The radio, for the setup protocol's scan and test join (provcore.h): the
// network task keeps off WiFi while it's held.
bool netLockWifi(uint32_t waitMs = 30000);
void netUnlockWifi();

// Telemetry, per the device framework's MQTT contract: bare numbers
// retained on sensor/<id>/<metric>, and the identity record on device/<id>/info.
struct Metric { const char *name; String value; };
String deviceId();  // the last four bytes of the MAC address, in hex
bool publishTelemetry(const Metric *metrics, int count, const String &info, String &why);  // info "": not sent
