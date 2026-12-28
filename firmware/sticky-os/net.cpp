#include "net.h"

#include <HTTPClient.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <algorithm>

#include "config.h"
#include "glyphs.h"
#include "i18n.h"
#include "esp_heap_caps.h"
#include "esp_mac.h"
#include "esp_sntp.h"
#include "letsencrypt_ca.h"
#include "ota.h"
#include "settings.h"

// ESP-IDF's bundle of public root CAs, in the core's mbedtls library.
extern const uint8_t caBundleStart[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t caBundleEnd[] asm("_binary_x509_crt_bundle_end");

bool netUp() { return WiFi.status() == WL_CONNECTED; }

int rssiBars(int rssi) { return rssi > -55 ? 4 : rssi > -67 ? 3 : rssi > -78 ? 2 : 1; }

int netBars() { return netUp() ? rssiBars(WiFi.RSSI()) : 0; }

bool timeKnown() { return time(nullptr) > 1700000000; }

// Without device.timezone the clock follows the weather's place: open-meteo
// answers (timezone=auto) with that place's offset from UTC, and it's fetched
// every 30 minutes, so a change to or from summer time shows within the hour.
// Fork: with device.timezone_auto on, zoneNetTick() (fork_timezone.ino) soon
// sets device.timezone from where the board is, and this is only until then.
// Written and read on the network task only (and in setup, before it starts).
static char autoTz[24];

static const char *timezoneNow() {
  static String tz;  // setenv copies it, but configTzTime keeps the pointer
  tz = cfg::isSet("device.timezone") || !autoTz[0] ? cfg::str("device.timezone") : String(autoTz);
  return tz.c_str();
}

// The same choice as timezoneNow(), without touching the string the clock keeps a pointer to.
String netTimezone() { return cfg::isSet("device.timezone") || !autoTz[0] ? cfg::str("device.timezone") : String(autoTz); }

void netApplyTimezone() {  // fork: from the loop too (Settings), so not through timezoneNow()'s string
  setenv("TZ", netTimezone().c_str(), 1);  // setenv copies it
  tzset();
}

// "utc_offset_seconds":7200 and "timezone_abbreviation":"EET" -> "<EET>-2:00"
// (POSIX counts the other way round). Only when no zone is set.
static void autoTimezone(const String &body) {
  if (cfg::isSet("device.timezone")) return;
  int at = body.indexOf("\"utc_offset_seconds\":");
  if (at < 0) return;
  long off = atol(body.c_str() + at + 21);
  if (off < -14 * 3600 || off > 14 * 3600) return;
  String abbr;
  int a = body.indexOf("\"timezone_abbreviation\":\"");
  if (a >= 0) {
    a += 25;
    abbr = body.substring(a, body.indexOf('"', a));
  }
  bool plain = abbr.length() >= 3 && abbr.length() <= 6;
  for (char c : abbr) plain = plain && (isalnum((unsigned char)c) || c == '+' || c == '-');
  if (!plain) abbr = "LOC";
  long m = labs(off) / 60;
  char tz[24];
  snprintf(tz, sizeof tz, "<%s>%c%ld:%02ld", abbr.c_str(), off > 0 ? '-' : '+', m / 60, m % 60);
  if (!strcmp(tz, autoTz)) return;
  strlcpy(autoTz, tz, sizeof autoTz);
  Serial.printf("time: no time zone set, so the weather's: %s\n", autoTz);
  netApplyTimezone();
}

bool weatherConfigured() {  // fork: a typed town alone is enough (weatherLocate finds it)
  return cfg::flag("weather.locate") || (cfg::isSet("weather.lat") && cfg::isSet("weather.lon")) || cfg::str("weather.place").length();
}
bool claudeConfigured() { return cfg::str("mqtt.host").length() && cfg::str("claude.topic").length(); }
bool subwayConfigured() {
  int st[SUBWAY_MAX_STATIONS];
  return subwayStations(cfg::str("subway.stations").c_str(), st, SUBWAY_MAX_STATIONS) > 0;
}
bool telemetryConfigured() { return cfg::flag("telemetry.enabled") && cfg::str("mqtt.host").length(); }

// ---------------------------------------------------------------- TLS

static String ownCa;  // setCACert keeps the pointer: loaded once in netBegin(), kept as long as the board runs

void netTrust(WiFiClientSecure &tls, bool own) {
  if (own && ownCa.length()) tls.setCACert(ownCa.c_str());
  else tls.setCACertBundle(caBundleStart, caBundleEnd - caBundleStart);
  tls.setHandshakeTimeout(NET_HANDSHAKE_S);  // the core's default is 120 s
}

static volatile int fastHeld;
static SemaphoreHandle_t cpuLock;
static portMUX_TYPE fastMux = portMUX_INITIALIZER_UNLOCKED;

bool netCpuMhz(int mhz) {
  if (!cpuLock) {  // the first call: setup()'s loop task, before the network task starts
    portENTER_CRITICAL(&fastMux);
    static StaticSemaphore_t buf;
    if (!cpuLock) cpuLock = xSemaphoreCreateMutexStatic(&buf);
    portEXIT_CRITICAL(&fastMux);
  }
  xSemaphoreTake(cpuLock, portMAX_DELAY);
  bool ok = (int)getCpuFrequencyMhz() == mhz || setCpuFrequencyMhz(mhz);
  xSemaphoreGive(cpuLock);
  return ok;
}

NetFast::NetFast() {
  portENTER_CRITICAL(&fastMux);
  fastHeld = fastHeld + 1;
  portEXIT_CRITICAL(&fastMux);
  if (getCpuFrequencyMhz() < 240 && netCpuMhz(240)) Serial.println("power: CPU 240 MHz for the network");
}
NetFast::~NetFast() {
  portENTER_CRITICAL(&fastMux);
  fastHeld = fastHeld - 1;
  portEXIT_CRITICAL(&fastMux);
}
int netFastHeld() { return fastHeld; }

static volatile int tlsOpen, tlsPeak;
static volatile uint32_t tlsLowest = UINT32_MAX;
static portMUX_TYPE tlsMux = portMUX_INITIALIZER_UNLOCKED;

NetTls::NetTls() {
  uint32_t block = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
  portENTER_CRITICAL(&tlsMux);
  tlsOpen = tlsOpen + 1;
  if (tlsOpen > tlsPeak) tlsPeak = tlsOpen;
  if (block < tlsLowest) tlsLowest = block;
  portEXIT_CRITICAL(&tlsMux);
}
NetTls::~NetTls() {
  portENTER_CRITICAL(&tlsMux);
  tlsOpen = tlsOpen - 1;
  portEXIT_CRITICAL(&tlsMux);
}
int netTlsOpen() { return tlsOpen; }

int netTlsPeak() {
  portENTER_CRITICAL(&tlsMux);
  int p = tlsPeak;
  tlsPeak = tlsOpen;
  portEXIT_CRITICAL(&tlsMux);
  return p;
}
uint32_t netTlsLowestBlock() {
  portENTER_CRITICAL(&tlsMux);
  uint32_t b = tlsLowest;
  tlsLowest = UINT32_MAX;
  portEXIT_CRITICAL(&tlsMux);
  return b == UINT32_MAX ? heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) : b;
}

// ---------------------------------------------------------------- errors, bodies

String capFirst(const String &s) {
  int i = 0;
  uint32_t cp = utf8Next(s.c_str(), i);
  if (!cp) return s;
  String out;
  utf8Append(out, cpUpper(cp, i18nLang() == L_TR));
  return out + (s.c_str() + i);
}

String netFailText(const char *who, int code, const char *secret) {
  switch (code) {
    case HTTPC_ERROR_CONNECTION_REFUSED: return capFirst(TF(S_N_FAIL_REACH, who));
    case HTTPC_ERROR_READ_TIMEOUT: return capFirst(TF(S_N_FAIL_SLOW, who));
    case HTTPC_ERROR_CONNECTION_LOST:
    case HTTPC_ERROR_NOT_CONNECTED: return capFirst(TF(S_N_FAIL_BROKE, who));
    case NET_ERR_BAD_BODY: return capFirst(TF(S_N_FAIL_BODY, who));
    case 401:
    case 403: {
      StrId id = secret && !strcmp(secret, "token") ? S_N_FAIL_TOKEN : secret && !strcmp(secret, "login") ? S_N_FAIL_LOGIN : S_N_FAIL_KEY;
      return capFirst(TF(id, who));
    }
    case 404: return capFirst(TF(S_N_FAIL_404, who));
    case 429: return capFirst(TF(S_N_FAIL_QUOTA, who));
  }
  if (code < 0) return capFirst(TF(S_N_FAIL_REACH, who));
  if (code >= 500) return capFirst(TF(S_N_FAIL_DOWN, who, code));
  return capFirst(TF(S_N_FAIL_CODE, who, code));
}

// A Stream that keeps what's written to it, up to a cap: HTTPClient's
// writeToStream() decodes chunked replies into it and stops at the cap.
class CapSink : public Stream {
 public:
  CapSink(String &out, size_t max) : out(out), max(max) {}
  size_t write(uint8_t b) override { return write(&b, 1); }
  size_t write(const uint8_t *b, size_t n) override {
    if (out.length() + n > max) return over = true, 0;
    netBreathe();
    out.concat((const char *)b, n);
    return n;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  String &out;
  size_t max;
  bool over = false;
};

void netBreathe() {
  static uint32_t lastRest;
  uint32_t now = millis();
  if (now - lastRest < 100) return;
  vTaskDelay(1);  // a tick for the idle task (and the task watchdog it feeds)
  lastRest = millis();
}

bool netReadBody(HTTPClient &http, String &out, size_t max) {
  out = "";
  int size = http.getSize();
  if (size > (int)max) {
    Serial.printf("net: a reply of %d bytes, more than the %u expected: refused\n", size, (unsigned)max);
    return false;
  }
  if (size > 0) out.reserve(size);
  CapSink sink(out, max);
  int n = http.writeToStream(&sink);
  if (sink.over) Serial.printf("net: a reply longer than %u bytes: refused\n", (unsigned)max);
  return n >= 0 && !sink.over;
}

// ---------------------------------------------------------------- WiFi

static SemaphoreHandle_t wifiMutex;
static volatile uint8_t lastReason;
static char target[33];  // the network being joined: a disconnect from another one isn't its answer

static void onWifiEvent(arduino_event_id_t event, arduino_event_info_t info) {
  if (event != ARDUINO_EVENT_WIFI_STA_DISCONNECTED) return;
  const wifi_event_sta_disconnected_t &d = info.wifi_sta_disconnected;
  // Leaving the network it was on can be reported under the new name: not an answer either.
  if (d.reason == WIFI_REASON_ASSOC_LEAVE || d.reason == WIFI_REASON_STA_LEAVING) return;
  if (d.ssid_len == strlen(target) && !memcmp(d.ssid, target, d.ssid_len)) lastReason = d.reason;
}

static void beginJoin(const String &ssid, const String &pass) {
  strlcpy(target, ssid.c_str(), sizeof target);
  lastReason = 0;
  WiFi.begin(ssid.c_str(), pass.c_str());
}

static void wifiInit() {
  if (wifiMutex) return;
  wifiMutex = xSemaphoreCreateMutex();
  WiFi.onEvent(onWifiEvent);
  WiFi.persistent(false);  // the networks live in the settings, not in the WiFi driver's own flash
}

bool netLockWifi(uint32_t waitMs) {
  wifiInit();
  return xSemaphoreTake(wifiMutex, pdMS_TO_TICKS(waitMs)) == pdTRUE;
}

void netUnlockWifi() { xSemaphoreGive(wifiMutex); }

// Waits for the link. Not cut short by a refusal: the driver tries again by
// itself, and a first refusal is often only that (the router busy); after
// the wait, lastReason says why it never worked.
static bool waitJoined(uint32_t timeoutMs) {
  uint32_t start = millis();
  while (!netUp() && millis() - start < timeoutMs) delay(50);
  return netUp();
}

// The time servers, as addresses. SNTP given names looks them up itself, and
// when that lookup is still in flight as this task makes its own (the first
// weather or calendar fetch after joining), lwIP finishes SNTP's on this task:
// SNTP then sends from outside lwIP's core lock and the board resets
// ("udp_new_ip_type: Required to lock TCPIP core"). Looked up here, before SNTP
// starts, SNTP never uses DNS. lwIP keeps the pointers, hence the static strings.
static void startClock() {
  static char servers[2][46];
  static const char *const NAMES[2] = {"pool.ntp.org", "time.cloudflare.com"};
  esp_sntp_stop();  // a lookup of the last connection's SNTP can't be pending either
  for (int i = 0; i < 2; i++) {
    IPAddress ip;
    if (WiFi.hostByName(NAMES[i], ip) == 1) strlcpy(servers[i], ip.toString().c_str(), sizeof servers[i]);
    else strlcpy(servers[i], NAMES[i], sizeof servers[i]);  // no DNS now: SNTP tries the name itself
  }
  configTzTime(timezoneNow(), servers[0], servers[1]);
}

static void joined() {
  Serial.printf("wifi: connected, %s, %d dBm\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
  startClock();
  cfg::confirm();  // settings that get the board online stay (config.h, the trial)
}

// "Not found" answers: the network isn't in range (or not with a security it can use).
static bool notFound(uint8_t r) {
  return r == WIFI_REASON_NO_AP_FOUND || r == WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY ||
         r == WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD || r == WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD;
}

// Each saved network in turn, the radio's lock held for one try at a time
// (10 s at most) so the setup protocol's scan and test get in between.
static bool connectEach(bool *inRange) {
  std::vector<WifiCred> nets = cfg::wifiNetworks();
  bool seen = false;
  for (const WifiCred &n : nets) {
    if (!netLockWifi(5000)) break;  // the setup app is using the radio: the next round
    if (netUp()) {
      netUnlockWifi();
      if (inRange) *inRange = true;
      return true;
    }
    WiFi.mode(WIFI_STA);
    Serial.printf("wifi: trying %s\n", n.ssid.c_str());
    beginJoin(n.ssid, n.pass);
    bool ok = waitJoined(10000);
    if (ok) joined();
    else {
      if (lastReason && !notFound(lastReason)) seen = true;
      WiFi.disconnect();
    }
    netUnlockWifi();
    if (ok) {
      if (inRange) *inRange = true;
      for (int i = 0; i < 50 && !timeKnown(); i++) delay(100);  // NTP, outside the lock
      return true;
    }
    delay(100);
  }
  if (inRange) *inRange = seen;
  Serial.printf("wifi: no saved network answered%s\n", seen ? " (one is in range)" : "");
  return false;
}

bool netConnect(bool *inRange) {
  if (netUp()) return true;
  if (cfg::wifiNetworks().empty()) return false;
  return connectEach(inRange);
}

bool netReconnect() {
  if (!netLockWifi()) return false;
  WiFi.disconnect();
  netUnlockWifi();
  delay(200);
  return connectEach(nullptr);
}

static String reasonText(uint8_t r) {
  switch (r) {
    case WIFI_REASON_NO_AP_FOUND: return T(S_N_WIFI_NOT_IN_RANGE);
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_MIC_FAILURE: return T(S_N_WIFI_WRONG_PASSWORD);
    case WIFI_REASON_ASSOC_FAIL: return T(S_N_WIFI_REFUSED);
    case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
    case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD: return T(S_N_WIFI_SECURITY);
    case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD:
    case WIFI_REASON_BEACON_TIMEOUT: return T(S_N_WIFI_WEAK);
    case WIFI_REASON_AUTH_EXPIRE:
    case WIFI_REASON_ASSOC_EXPIRE:
    case WIFI_REASON_ASSOC_TOOMANY:
    case WIFI_REASON_CONNECTION_FAIL:
    case WIFI_REASON_AP_TSF_RESET: return T(S_N_WIFI_NOT_LET_IN);
    case 0: return T(S_N_WIFI_NO_ANSWER);
    default: return TF(S_N_WIFI_TURNED_AWAY, (int)r);
  }
}

bool netScan(std::vector<NetSeen> &out, String &why) {
  out.clear();
  if (!netLockWifi(5000)) return why = T(S_N_WIFI_BUSY), false;
  if (!(WiFi.getMode() & WIFI_STA)) WiFi.mode(WIFI_STA);
  int n = -2;
  for (int attempt = 0; attempt < 3 && n < 0; attempt++) {
    if (attempt) delay(700);
    WiFi.scanDelete();
    n = WiFi.scanNetworks(false, false);
  }
  Serial.printf("wifi: scan, %d networks\n", n);
  for (int i = 0; i < n; i++) {
    String ssid = WiFi.SSID(i);
    if (!ssid.length()) continue;  // hidden
    bool dup = false;
    for (NetSeen &o : out)
      if (o.ssid == ssid) {
        o.rssi = max(o.rssi, (int)WiFi.RSSI(i));
        dup = true;
      }
    if (!dup) out.push_back({ssid, (int)WiFi.RSSI(i), WiFi.encryptionType(i) != WIFI_AUTH_OPEN});
  }
  WiFi.scanDelete();
  netUnlockWifi();
  std::sort(out.begin(), out.end(), [](const NetSeen &a, const NetSeen &b) { return a.rssi > b.rssi; });
  if (out.size() > 20) out.resize(20);
  if (n < 0) return why = T(S_N_WIFI_SCAN_FAILED), false;
  return true;
}

bool netSeesAny(const std::vector<String> &ssids) {
  std::vector<NetSeen> seen;
  String why;
  if (ssids.empty() || !netScan(seen, why)) return false;
  for (const NetSeen &n : seen)
    for (const String &s : ssids)
      if (n.ssid == s) return true;
  return false;
}

bool netJoin(const String &ssid, const String &pass, String &why, uint32_t timeoutMs) {
  if (!netLockWifi(5000)) return why = T(S_N_WIFI_BUSY), false;
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(100);
  beginJoin(ssid, pass);
  bool ok = waitJoined(timeoutMs);
  if (ok) joined();
  else {
    why = reasonText(lastReason);
    WiFi.disconnect();
  }
  netUnlockWifi();
  Serial.printf("wifi: join %s: %s\n", ssid.c_str(), ok ? "ok" : why.c_str());
  return ok;
}

// ---------------------------------------------------------------- weather

// The number after `"key":` at or after `from`; NAN when it isn't there.
static float numberAfter(const String &json, const char *key, int from) {
  String k = String("\"") + key + "\":";
  int at = json.indexOf(k, from);
  if (at < 0) return NAN;
  at += k.length();
  while (at < (int)json.length() && json[at] == ' ') at++;
  char c = at < (int)json.length() ? json[at] : 0;
  if (!(isdigit((unsigned char)c) || c == '-' || c == '.')) return NAN;  // null, a string, the end
  return atof(json.c_str() + at);
}

// Up to `max` numbers of the array after `"key":[` at or after `from`.
static int numbersAfter(const String &json, const char *key, int from, float *out, int max) {
  String k = String("\"") + key + "\":[";
  int at = json.indexOf(k, from);
  if (at < 0) return 0;
  at += k.length();
  int end = json.indexOf(']', at), n = 0;
  while (at < end && n < max) {
    out[n++] = json.substring(at, end).toFloat();
    at = json.indexOf(',', at);
    if (at < 0 || at > end) break;
    at++;
  }
  return n;
}

// Where the forecast is for: the settings, until (and unless) the lookup
// from the internet address answers.
// Fixed buffers, not Strings: the screen reads `place` while the network
// task may write it, and a char array never moves (a torn name at worst,
// never freed memory). Loaded in netBegin(), before the network task.
static char place[48], latitude[12], longitude[12];

static void loadWhere() {
  utf8Copy(place, cfg::str("weather.place").c_str(), sizeof place);
  if (cfg::isSet("weather.lat") && cfg::isSet("weather.lon")) {
    snprintf(latitude, sizeof latitude, "%.2f", cfg::real("weather.lat"));
    snprintf(longitude, sizeof longitude, "%.2f", cfg::real("weather.lon"));
  }
}

void netBegin() {
  wifiInit();
  ownCa = cfg::str("mqtt.ca");
  loadWhere();
}

bool netDemo;
const char *weatherPlace() { return netDemo ? "Lisbon" : place; }

bool weatherKnowsWhere() { return latitude[0] && longitude[0]; }

long localDate(time_t t) {
  struct tm tm;
  localtime_r(&t, &tm);
  return (tm.tm_year + 1900) * 10000L + (tm.tm_mon + 1) * 100 + tm.tm_mday;
}

int weatherDayIndex(const Weather &w, time_t day) {
  long d = localDate(day);
  for (int i = 0; i < w.days; i++)
    if (w.dayDate[i] == d) return i;
  return -1;
}

static String textAfter(const String &json, const char *key) {
  String k = String("\"") + key + "\":\"";
  int at = json.indexOf(k);
  if (at < 0) return "";
  at += k.length();
  return json.substring(at, json.indexOf('"', at));
}

// Fork: the town typed in the setup app (weather.place), found by Open-Meteo's
// geocoding: 1 found (its coordinates are now the weather's), 0 no such town,
// -1 no answer. Over TLS, as the forecast (the same Let's Encrypt chain).
static int geocodePlace(const String &name) {
  String q;
  for (unsigned char c : name) {
    if (isalnum(c) || c == '-' || c == '.' || c == '_') q += (char)c;
    else {
      char hex[4];
      snprintf(hex, sizeof hex, "%%%02X", c);
      q += hex;
    }
  }
  NetTls use;
  WiFiClientSecure tls;
  tls.setCACert(LETSENCRYPT_CA);
  tls.setHandshakeTimeout(NET_HANDSHAKE_S);
  tls.setTimeout(8000);
  HTTPClient http;
  http.setTimeout(8000);
  http.setConnectTimeout(NET_CONNECT_MS);
  if (!http.begin(tls, "https://geocoding-api.open-meteo.com/v1/search?count=1&format=json&name=" + q)) return -1;
  int status = http.GET();
  String body;
  if (status == 200 && !netReadBody(http, body, 4096)) status = -200;
  http.end();
  if (status != 200) {
    Serial.printf("weather: couldn't look up the town (%d)\n", status);
    return -1;
  }
  float lat = numberAfter(body, "latitude", 0), lon = numberAfter(body, "longitude", 0);
  if (body.indexOf("\"results\"") < 0 || isnan(lat) || isnan(lon) || fabsf(lat) > 90 || fabsf(lon) > 180) {
    Serial.printf("weather: no town called %s\n", name.c_str());
    return 0;
  }
  snprintf(latitude, sizeof latitude, "%.2f", lat);
  snprintf(longitude, sizeof longitude, "%.2f", lon);
  Serial.printf("weather: %s is at %s, %s\n", name.c_str(), latitude, longitude);
  return 1;
}

static bool addressLocate(bool keepName);

bool weatherLocate() {
  if (!netUp()) return false;
  // Fork: a typed town wins over the address's guess, which can be a town or
  // two away (the guess overwrote it before). With its coordinates set too
  // there's nothing to find; else Open-Meteo finds it by name, and only when
  // there's no such town does the address's guess (if that's on) take over.
  String typed = cfg::str("weather.place");
  if (typed.length() && !(cfg::isSet("weather.lat") && cfg::isSet("weather.lon"))) {
    int found = geocodePlace(typed);
    if (!found && typed.indexOf(',') > 0) found = geocodePlace(typed.substring(0, typed.indexOf(',')));  // "Rye, NY": the name alone
    if (found > 0) return true;
    if (found < 0) {  // no answer: the address's guess meanwhile, under the typed name, and the name again later
      if (cfg::flag("weather.locate") && !weatherKnowsWhere()) addressLocate(true);
      return false;
    }
  } else if (typed.length()) return true;
  return cfg::flag("weather.locate") && addressLocate(false);
}

// The town from the internet address (ip-api.com): its coordinates, and its name unless `keepName`.
static bool addressLocate(bool keepName) {
  HTTPClient http;
  http.setTimeout(6000);
  http.setConnectTimeout(NET_CONNECT_MS);
  if (!http.begin("http://ip-api.com/json/?fields=status,city,lat,lon")) return false;
  int status = http.GET();
  String body;
  if (status == 200 && !netReadBody(http, body, 2048)) status = -200;
  http.end();
  String city = textAfter(body, "city");
  float lat = numberAfter(body, "lat", 0), lon = numberAfter(body, "lon", 0);
  if (status != 200 || !city.length() || isnan(lat) || isnan(lon) || fabsf(lat) > 90 || fabsf(lon) > 180) {
    Serial.printf("weather: couldn't find the town from the address (%d)\n", status);
    return false;
  }
  char la[12], lo[12];
  snprintf(la, sizeof la, "%.2f", lat);
  snprintf(lo, sizeof lo, "%.2f", lon);
  strlcpy(latitude, la, sizeof latitude);
  strlcpy(longitude, lo, sizeof longitude);
  if (!keepName) utf8Copy(place, city.c_str(), sizeof place);
  Serial.printf("weather: the address is in %s\n", place);
  return true;
}

bool fetchWeather(Weather &w, String &error) {
  error = "";
  if (!netUp() || !weatherKnowsWhere()) return error = T(S_N_NO_WIFI), false;
  NetTls use;
  WiFiClientSecure tls;
  tls.setCACert(LETSENCRYPT_CA);  // api.open-meteo.com is on Let's Encrypt
  tls.setHandshakeTimeout(NET_HANDSHAKE_S);
  tls.setTimeout(10000);          // or body reads stop after the stream's 1 s default
  HTTPClient http;
  http.setTimeout(10000);
  http.setConnectTimeout(NET_CONNECT_MS);
  String url = String("https://api.open-meteo.com/v1/forecast?latitude=") + latitude + "&longitude=" + longitude +
               "&current=temperature_2m,relative_humidity_2m,weather_code,wind_speed_10m"
               "&daily=weather_code,temperature_2m_max,temperature_2m_min&timezone=auto&forecast_days=5";
  if (!http.begin(tls, url)) return error = T(S_N_WEATHER_BAD_ADDRESS), false;
  int status = http.GET();
  String body;
  bool read = status == 200 && netReadBody(http, body, 16384);
  http.end();
  if (status != 200 || !read) {
    Serial.printf("weather: request failed, %d\n", status);
    error = netFailText(T(S_N_SVC_WEATHER), status == 200 ? NET_ERR_BAD_BODY : status);
    return false;
  }

  int current = body.indexOf("\"current\":{"), daily = body.indexOf("\"daily\":{");
  if (current < 0 || daily < 0) {
    Serial.println("weather: reply has no current or daily part");
    return error = capFirst(TF(S_N_FAIL_UNREADABLE, T(S_N_SVC_WEATHER))), false;
  }
  Weather r = {};
  r.temp = numberAfter(body, "temperature_2m", current);
  r.humidity = (int)numberAfter(body, "relative_humidity_2m", current);
  r.code = (int)numberAfter(body, "weather_code", current);
  r.wind = numberAfter(body, "wind_speed_10m", current);
  float codes[5];
  r.days = numbersAfter(body, "weather_code", daily, codes, 5);
  r.days = min(r.days, numbersAfter(body, "temperature_2m_max", daily, r.dayMax, 5));
  r.days = min(r.days, numbersAfter(body, "temperature_2m_min", daily, r.dayMin, 5));
  if (isnan(r.temp) || isnan(r.wind) || r.days == 0) {
    Serial.println("weather: reply is missing numbers");
    return error = capFirst(TF(S_N_FAIL_UNREADABLE, T(S_N_SVC_WEATHER))), false;
  }
  // The days' own dates ("time":["2026-11-13",...]), so "Today" stays right after midnight.
  time_t now = time(nullptr);
  int at = body.indexOf("\"time\":[", daily), end = -1;
  if (at >= 0) at += 8, end = body.indexOf(']', at);
  for (int i = 0; i < r.days; i++) {
    r.dayCode[i] = (int)codes[i];
    long date = 0;
    int q = at >= 0 ? body.indexOf('"', at) : -1;
    if (q >= 0 && q < end) {
      int y, m, d;
      if (sscanf(body.c_str() + q + 1, "%4d-%2d-%2d", &y, &m, &d) == 3) date = y * 10000L + m * 100 + d;
      at = body.indexOf('"', q + 1);  // this one's closing quote
      if (at >= 0) at++;
    }
    r.dayDate[i] = date ? date : localDate(now + i * 86400L);
  }
  r.ok = true;
  r.at = now;
  w = r;
  autoTimezone(body);
  Serial.printf("weather: %.1f C, code %d, %d days\n", w.temp, w.code, w.days);
  return true;
}

// ---------------------------------------------------------------- the subway (fork, v1.16)

// A feed's bytes, into PSRAM as they come (a feed is a few hundred KB).
class PsramSink : public Stream {
 public:
  uint8_t *buf = nullptr;
  size_t len = 0, cap = 0, max;
  bool over = false;
  explicit PsramSink(size_t max) : max(max) {}
  ~PsramSink() { free(buf); }
  size_t write(uint8_t b) override { return write(&b, 1); }
  size_t write(const uint8_t *b, size_t n) override {
    if (len + n > max) return over = true, 0;
    if (len + n > cap) {
      size_t want = cap ? cap * 2 : 256 * 1024;
      while (want < len + n) want *= 2;
      if (want > max) want = max;
      uint8_t *more = (uint8_t *)heap_caps_realloc(buf, want, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
      if (!more) return over = true, 0;
      buf = more, cap = want;
    }
    netBreathe();
    memcpy(buf + len, b, n);
    len += n;
    return n;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
};

// MTA's feeds need no key (since 2023): https://api.mta.info. Each of the
// station's feeds is read whole and parsed; one that fails fails the lot
// (half the trains would look like none coming).
bool fetchSubway(SubwayBoard &b, String &error) {
  error = "";
  if (!netUp()) return error = T(S_N_NO_WIFI), false;
  const char *feeds[SUBWAY_FEEDS_MAX];
  int nf = subwayFeeds(b.station, feeds, SUBWAY_FEEDS_MAX);
  b.n[0] = b.n[1] = 0;
  time_t now = time(nullptr);
  for (int i = 0; i < nf; i++) {
    NetTls use;
    WiFiClientSecure tls;
    netTrust(tls, false);
    tls.setTimeout(15000);
    HTTPClient http;
    http.setTimeout(15000);
    http.setConnectTimeout(NET_CONNECT_MS);
    http.setUserAgent(String("sticky-os/") + updVersion());
    String url = String("https://api-endpoint.mta.info/Dataservice/mtagtfsfeeds/") + feeds[i];
    if (!http.begin(tls, url)) return error = netFailText("MTA", HTTPC_ERROR_CONNECTION_REFUSED, nullptr), false;
    uint32_t t0 = millis();
    int status = http.GET();
    PsramSink sink(4 * 1024 * 1024);
    if (status == 200 && (http.writeToStream(&sink) < 0 || sink.over)) status = NET_ERR_BAD_BODY;
    http.end();
    if (status != 200) {
      Serial.printf("subway: %s failed, %d\n", feeds[i], status);
      return error = netFailText("MTA", status, nullptr), false;
    }
    bool ok = subwayParseFeed(sink.buf, sink.len, b.station, now, b);
    Serial.printf("subway: %s, %u KB in %lu ms%s\n", feeds[i], (unsigned)(sink.len / 1024), (unsigned long)(millis() - t0), ok ? "" : ", not a feed");
    if (!ok) return error = capFirst(TF(S_N_FAIL_UNREADABLE, "MTA")), false;
  }
  b.at = time(nullptr);
  b.ok = true;
  Serial.printf("subway: %s, %d north, %d south\n", subwayStationName(b.station), b.n[0], b.n[1]);
  return true;
}

// ---------------------------------------------------------------- where the board is, and buses (fork, v1.17)

bool busConfigured() { return cfg::str("bus.key").length() > 0; }

// The networks in range, as beaconDB (Mozilla Location Service's API) takes
// them. Networks that ask not to be mapped (SSID ending _nomap) are left out.
static String wifiSeenJson(int &count) {
  count = 0;
  String json = "{\"considerIp\":false,\"wifiAccessPoints\":[";
  if (!netLockWifi(5000)) return "";
  int n = -2;
  for (int attempt = 0; attempt < 2 && n < 0; attempt++) {
    if (attempt) delay(700);
    WiFi.scanDelete();
    n = WiFi.scanNetworks(false, true);
  }
  for (int i = 0; i < n && count < 20; i++) {
    if (WiFi.SSID(i).endsWith("_nomap")) continue;
    json += String(count ? "," : "") + "{\"macAddress\":\"" + WiFi.BSSIDstr(i) + "\",\"signalStrength\":" + String((int)WiFi.RSSI(i)) +
            ",\"channel\":" + String((int)WiFi.channel(i)) + "}";
    count++;
  }
  WiFi.scanDelete();
  netUnlockWifi();
  Serial.printf("locate: %d networks seen, %d sent\n", n, count);
  return json + "]}";
}

static bool locateByWifi(NetPlace &p, String &error) {
  int count;
  String body = wifiSeenJson(count);
  if (count < 2) return error = "too few WiFi networks around", false;  // one can't place it (and beaconDB won't)
  NetTls use;
  WiFiClientSecure tls;
  netTrust(tls, false);
  tls.setTimeout(10000);
  HTTPClient http;
  http.setTimeout(10000);
  http.setConnectTimeout(NET_CONNECT_MS);
  http.setUserAgent(String("sticky-os/") + updVersion() + " (+https://github.com/ppgoesbig/sticky-os)");  // beaconDB asks apps to say who they are
  if (!http.begin(tls, "https://api.beacondb.net/v1/geolocate")) return error = netFailText("beaconDB", HTTPC_ERROR_CONNECTION_REFUSED, nullptr), false;
  http.addHeader("Content-Type", "application/json");
  int status = http.POST(body);
  String reply;
  if (status == 200 && !netReadBody(http, reply, 2048)) status = NET_ERR_BAD_BODY;
  http.end();
  float lat = numberAfter(reply, "lat", 0), lon = numberAfter(reply, "lng", 0), acc = numberAfter(reply, "accuracy", 0);
  Serial.printf("locate: beaconDB %d, %s\n", status, reply.substring(0, 120).c_str());
  if (status == 404) return error = "the WiFi networks here aren't in beaconDB yet", false;
  if (status != 200 || isnan(lat) || isnan(lon) || fabsf(lat) > 90 || fabsf(lon) > 180) return error = netFailText("beaconDB", status, nullptr), false;
  p = {lat, lon, isnan(acc) ? 0 : (int)acc, "wifi"};
  return true;
}

bool netLocate(NetPlace &p, String &error) {
  error = "";
  if (!netUp()) return error = T(S_N_NO_WIFI), false;
  String why;
  if (locateByWifi(p, why)) return true;
  if (cfg::isSet("weather.lat") && cfg::isSet("weather.lon")) {
    p = {cfg::real("weather.lat"), cfg::real("weather.lon"), 0, "set"};
    return true;
  }
  HTTPClient http;  // the internet address: a part of town
  http.setTimeout(6000);
  http.setConnectTimeout(NET_CONNECT_MS);
  if (http.begin("http://ip-api.com/json/?fields=status,lat,lon")) {
    int status = http.GET();
    String body;
    if (status == 200 && !netReadBody(http, body, 1024)) status = NET_ERR_BAD_BODY;
    http.end();
    float lat = numberAfter(body, "lat", 0), lon = numberAfter(body, "lon", 0);
    if (status == 200 && !isnan(lat) && !isnan(lon) && fabsf(lat) <= 90 && fabsf(lon) <= 180) {
      p = {lat, lon, 3000, "address"};
      return true;
    }
  }
  error = why;
  return false;
}

// The zone at a place: Open-Meteo's timezone=auto. Two decimals, as the weather's: about a kilometre.
static bool zoneAtPlace(const NetPlace &p, NetZone &z) {
  NetTls use;
  WiFiClientSecure tls;
  tls.setCACert(LETSENCRYPT_CA);  // as fetchWeather
  tls.setHandshakeTimeout(NET_HANDSHAKE_S);
  tls.setTimeout(8000);
  HTTPClient http;
  http.setTimeout(8000);
  http.setConnectTimeout(NET_CONNECT_MS);
  char url[160];
  snprintf(url, sizeof url, "https://api.open-meteo.com/v1/forecast?latitude=%.2f&longitude=%.2f&current=weather_code&timezone=auto&forecast_days=1", p.lat, p.lon);
  if (!http.begin(tls, url)) return false;
  int status = http.GET();
  String body;
  if (status == 200 && !netReadBody(http, body, 4096)) status = NET_ERR_BAD_BODY;
  http.end();
  String name = textAfter(body, "timezone");
  float off = numberAfter(body, "utc_offset_seconds", 0);
  if (status != 200 || !name.length() || isnan(off) || fabsf(off) > 14 * 3600) {
    Serial.printf("time zone: Open-Meteo had no answer (%d)\n", status);
    return false;
  }
  strlcpy(z.name, name.c_str(), sizeof z.name);
  z.offset = (int32_t)off, z.sure = true, z.how = "wifi";
  return true;
}

bool netAccessPoint(uint8_t mac[6]) {
  memset(mac, 0, 6);
  uint8_t *b = netUp() ? WiFi.BSSID() : nullptr;
  if (b) memcpy(mac, b, 6);
  return b;
}

bool netFindZone(NetZone &z, String &error) {
  error = "";
  if (!netUp()) return error = T(S_N_NO_WIFI), false;
  NetPlace p;
  String why;
  if (locateByWifi(p, why) && p.metres < 50000 && zoneAtPlace(p, z)) return true;  // vaguer than 50 km could be over a border
  HTTPClient http;
  http.setTimeout(6000);
  http.setConnectTimeout(NET_CONNECT_MS);
  int status = HTTPC_ERROR_CONNECTION_REFUSED;
  String body;
  if (http.begin("http://ip-api.com/json/?fields=status,timezone,offset,mobile,proxy,hosting")) {
    status = http.GET();
    if (status == 200 && !netReadBody(http, body, 1024)) status = NET_ERR_BAD_BODY;
    http.end();
  }
  String name = textAfter(body, "timezone");
  float off = numberAfter(body, "offset", 0);
  if (status != 200 || !name.length() || isnan(off) || fabsf(off) > 14 * 3600) {
    Serial.printf("time zone: ip-api.com had no answer (%d)\n", status);
    return error = T(S_ZONE_NOT_FOUND), false;
  }
  strlcpy(z.name, name.c_str(), sizeof z.name);
  z.offset = (int32_t)off, z.how = "address";
  // A phone's address is its carrier's, a VPN's is wherever that is.
  z.sure = body.indexOf("\"mobile\":false") >= 0 && body.indexOf("\"proxy\":false") >= 0 && body.indexOf("\"hosting\":false") >= 0;
  return true;
}

// A Bus Time reply (JSON) into PSRAM. The documented host first; the old one when that's not there.
static int busGet(const String &path, PsramSink &sink) {
  static const char *HOSTS[] = {"https://bustime-classic.mta.info", "https://bustime.mta.info"};
  int status = HTTPC_ERROR_CONNECTION_REFUSED;
  for (const char *host : HOSTS) {
    NetTls use;
    WiFiClientSecure tls;
    netTrust(tls, false);
    tls.setTimeout(12000);
    HTTPClient http;
    http.setTimeout(12000);
    http.setConnectTimeout(NET_CONNECT_MS);
    http.setUserAgent(String("sticky-os/") + updVersion());
    String url = String(host) + path + "&key=" + cfg::str("bus.key");
    if (!http.begin(tls, url)) continue;
    status = http.GET();
    sink.len = 0, sink.over = false;
    if (status == 200 && (http.writeToStream(&sink) < 0 || sink.over)) status = NET_ERR_BAD_BODY;
    http.end();
    Serial.printf("bus: %s%s, %d, %u bytes\n", host, path.substring(0, path.indexOf('?')).c_str(), status, (unsigned)sink.len);
    if (status == 200 || status == 401 || status == 403 || status == NET_ERR_BAD_BODY) break;  // an answer: the other host won't differ
  }
  return status;
}

bool fetchBusStops(double lat, double lon, BusStop *out, int &n, String &error) {
  error = "";
  int max = n;
  n = 0;
  if (!netUp()) return error = T(S_N_NO_WIFI), false;
  if (!busConfigured()) return error = "no MTA Bus Time key", false;
  char path[160];  // about 900 m by 840 m around the place
  snprintf(path, sizeof path, "/api/where/stops-for-location.json?lat=%.5f&lon=%.5f&latSpan=0.008&lonSpan=0.010", lat, lon);
  PsramSink sink(512 * 1024);
  int status = busGet(path, sink);
  if (status != 200) return error = netFailText("MTA Bus Time", status), false;
  char why[80];
  int k = busParseStops((const char *)sink.buf, sink.len, lat, lon, out, max, why, sizeof why);
  if (k < 0) return error = why[0] ? String("MTA Bus Time: ") + why : capFirst(TF(S_N_FAIL_UNREADABLE, "MTA Bus Time")), false;
  n = k;
  return true;
}

bool fetchBus(BusBoard &b, String &error) {
  error = "";
  b.n = 0;
  if (!netUp()) return error = T(S_N_NO_WIFI), false;
  if (!busConfigured()) return error = "no MTA Bus Time key", false;
  String path = String("/api/siri/stop-monitoring.json?version=2&OperatorRef=MTA&MaximumStopVisits=12&MonitoringRef=") + b.code;
  PsramSink sink(256 * 1024);
  int status = busGet(path, sink);
  if (status != 200) return error = netFailText("MTA Bus Time", status), false;
  char why[80];
  if (!busParseArrivals((const char *)sink.buf, sink.len, b, why, sizeof why))
    return error = why[0] ? String("MTA Bus Time: ") + why : capFirst(TF(S_N_FAIL_UNREADABLE, "MTA Bus Time")), false;
  b.at = time(nullptr);
  b.ok = true;
  Serial.printf("bus: stop %s, %d buses\n", b.code, b.n);
  return true;
}

// Up to `max` numbers of the array after `"key":[` at or after `from`; a
// null (a value the model doesn't give that far out) is NAN.
static int valuesAfter(const String &json, const char *key, int from, float *out, int max) {
  String k = String("\"") + key + "\":[";
  int at = json.indexOf(k, from);
  if (at < 0) return 0;
  at += k.length();
  int end = json.indexOf(']', at), n = 0;
  while (at < end && n < max) {
    while (at < end && json[at] == ' ') at++;
    out[n++] = json.startsWith("null", at) ? NAN : (float)atof(json.c_str() + at);
    at = json.indexOf(',', at);
    if (at < 0 || at > end) break;
    at++;
  }
  return n;
}

bool fetchHourly(long date, HourlyDay &out, String &error) {
  error = "";
  if (!netUp() || !weatherKnowsWhere()) return error = T(S_N_NO_WIFI), false;
  NetTls use;
  WiFiClientSecure tls;
  tls.setCACert(LETSENCRYPT_CA);  // api.open-meteo.com, as fetchWeather
  tls.setHandshakeTimeout(NET_HANDSHAKE_S);
  tls.setTimeout(10000);
  HTTPClient http;
  http.setTimeout(10000);
  http.setConnectTimeout(NET_CONNECT_MS);
  char day[12];
  snprintf(day, sizeof day, "%04ld-%02ld-%02ld", date / 10000, date / 100 % 100, date % 100);
  String url = String("https://api.open-meteo.com/v1/forecast?latitude=") + latitude + "&longitude=" + longitude +
               "&hourly=temperature_2m,precipitation_probability,precipitation,weather_code,wind_speed_10m"
               "&timezone=auto&start_date=" + day + "&end_date=" + day;
  if (!http.begin(tls, url)) return error = T(S_N_WEATHER_BAD_ADDRESS), false;
  int status = http.GET();
  String body;
  bool read = status == 200 && netReadBody(http, body, 8192);
  http.end();
  if (status != 200 || !read) {
    Serial.printf("weather: hourly for %s failed, %d\n", day, status);
    error = netFailText(T(S_N_SVC_WEATHER), status == 200 ? NET_ERR_BAD_BODY : status);
    return false;
  }
  int hourly = body.indexOf("\"hourly\":{");
  float v[5][25];
  int n = hourly < 0 ? 0 : valuesAfter(body, "temperature_2m", hourly, v[0], 25);
  static const char *const KEYS[] = {"precipitation_probability", "precipitation", "weather_code", "wind_speed_10m"};
  for (int k = 0; k < 4 && n; k++)
    if (valuesAfter(body, KEYS[k], hourly, v[k + 1], 25) != n) n = 0;
  if (n < 20) {
    Serial.printf("weather: hourly reply for %s has %d hours\n", day, n);
    return error = capFirst(TF(S_N_FAIL_UNREADABLE, T(S_N_SVC_WEATHER))), false;
  }
  HourlyDay r = {};
  r.date = date;
  r.hours = n;
  for (int i = 0; i < n; i++) {
    r.temp10[i] = isnan(v[0][i]) ? INT16_MIN : (int16_t)lroundf(v[0][i] * 10);
    r.rainPct[i] = isnan(v[1][i]) ? -1 : (int8_t)constrain((int)lroundf(v[1][i]), 0, 100);
    r.rain10[i] = isnan(v[2][i]) ? 0 : (uint16_t)constrain((long)lroundf(v[2][i] * 10), 0L, 65535L);
    r.code[i] = isnan(v[3][i]) ? 3 : (uint8_t)constrain((int)v[3][i], 0, 99);
    r.wind10[i] = isnan(v[4][i]) ? 0 : (uint16_t)constrain((long)lroundf(v[4][i] * 10), 0L, 65535L);
  }
  r.at = time(nullptr);
  out = r;
  Serial.printf("weather: hourly for %s, %d hours\n", day, n);
  return true;
}

// ---------------------------------------------------------------- MQTT

// One short connection to the broker in the settings: TLS (checked against
// mqtt.ca, or the public CAs) unless mqtt.tls is off.
// Every wait is bounded: the TCP connect 4 s, the TLS handshake 8 s, the
// broker's answer (CONNACK) 5 s. `why` says what failed, for the screen.
struct Broker {
  WiFiClientSecure tls;
  WiFiClient plain;
  PubSubClient mqtt;
  String host;  // PubSubClient keeps the pointer
  String why;
  NetTls *use = nullptr;
  ~Broker() { delete use; }
  bool open(const String &clientId, uint16_t bufferSize = 256) {
    host = cfg::str("mqtt.host");
    String user = cfg::str("mqtt.user"), pass = cfg::str("mqtt.password");
    uint16_t port = cfg::num("mqtt.port");
    if (!host.length()) return why = T(S_N_BROKER_NONE), false;
    Client *c = &plain;
    if (cfg::flag("mqtt.tls")) {
      netTrust(tls, true);
      use = new NetTls;
      c = &tls;
    }
    mqtt.setClient(*c);
    mqtt.setServer(host.c_str(), port);
    mqtt.setBufferSize(bufferSize);
    mqtt.setSocketTimeout(5);  // the wait for the broker's answer; PubSubClient's default is 15 s
    uint32_t start = millis();
    bool tcp = c == &tls ? tls.connect(host.c_str(), port, 4000) : plain.connect(host.c_str(), port, 4000);
    if (!tcp) {
      char err[80] = "";
      int e = c == &tls ? tls.lastError(err, sizeof err) : 0;
      bool slow = millis() - start >= NET_HANDSHAKE_S * 1000UL - 500;
      Serial.printf("mqtt: no connection to the broker after %lu ms%s%s\n", (unsigned long)(millis() - start), err[0] ? ": " : "", err);
      if (c != &tls || !e) why = T(S_N_BROKER_UNREACHABLE);
      else if (slow) why = T(S_N_BROKER_SLOW);
      else why = T(S_N_BROKER_TLS);
      return false;
    }
    if (mqtt.connect(clientId.c_str(), user.length() ? user.c_str() : nullptr, user.length() ? pass.c_str() : nullptr)) return true;
    switch (mqtt.state()) {
      case MQTT_CONNECT_BAD_CREDENTIALS:
      case MQTT_CONNECT_UNAUTHORIZED: why = T(S_N_BROKER_LOGIN); break;
      case MQTT_CONNECT_UNAVAILABLE: why = T(S_N_BROKER_UNAVAILABLE); break;
      case MQTT_CONNECTION_TIMEOUT: why = T(S_N_BROKER_SLOW); break;
      default: why = TF(S_N_BROKER_REFUSED, mqtt.state()); break;
    }
    Serial.printf("mqtt: broker said no, state %d\n", mqtt.state());
    return false;
  }
};

// ---------------------------------------------------------------- Claude usage

static ClaudeUsage *collecting;

static void onClaude(char *topic, uint8_t *payload, unsigned int length) {
  if (!collecting) return;
  char value[24];
  length = min<unsigned>(length, sizeof value - 1);
  memcpy(value, payload, length);
  value[length] = 0;
  String t = topic;
  // The week's two numbers: all models, and the per-model weekly cap.
  if (t.endsWith("seven_day/percent")) collecting->weekPct = atoi(value);
  else if (t.endsWith("seven_day/resets_at_unix")) collecting->weekReset = atol(value);
  // The per-model weekly cap: one number, the highest of them (Fable's, in practice). It resets with the week.
  else if (t.endsWith("weekly_scoped/percent")) collecting->fablePct = atoi(value);
  else if (t.endsWith("age_seconds")) collecting->ageSeconds = atol(value);
}

bool fetchClaude(ClaudeUsage &c, String &error) {
  error = "";
  if (!netUp() || !claudeConfigured()) return error = T(S_N_NO_WIFI), false;
  Broker b;
  b.mqtt.setCallback(onClaude);
  if (!b.open("sticky-" + deviceId())) {
    Serial.printf("claude: broker connect failed, state %d\n", b.mqtt.state());
    error = b.why;
    return false;
  }
  ClaudeUsage r = {false, -1, -1, 0, 0, 0, 0};
  collecting = &r;
  String topic = cfg::str("claude.topic") + "/#";
  b.mqtt.subscribe(topic.c_str());
  // Retained values arrive straight after the subscribe.
  for (uint32_t start = millis(); millis() - start < 1500;) {
    b.mqtt.loop();
    delay(10);
  }
  collecting = nullptr;
  b.mqtt.disconnect();
  if (r.weekPct < 0 && r.fablePct < 0) {
    Serial.println("claude: no usage numbers on the broker");
    return error = TF(S_N_BROKER_NO_USAGE, cfg::str("claude.topic").c_str()), false;
  }
  r.ok = true;
  r.fableReset = r.weekReset;
  r.at = time(nullptr);
  c = r;
  Serial.printf("claude: week %d%%, Fable %d%%\n", c.weekPct, c.fablePct);
  return true;
}

String netName() { return netUp() ? (netDemo ? String("HomeNet") : WiFi.SSID()) : String(); }
String netAddress() { return netUp() ? (netDemo ? String("192.0.2.42") : WiFi.localIP().toString()) : String(); }
int netSignal() { return netUp() ? WiFi.RSSI() : 0; }
String netMac() {
  if (netDemo) return "AA:BB:CC:00:11:22";
  uint8_t m[6];
  esp_read_mac(m, ESP_MAC_WIFI_STA);
  char s[18];
  snprintf(s, sizeof s, "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
  return s;
}

String deviceId() {
  uint8_t m[6];
  esp_read_mac(m, ESP_MAC_WIFI_STA);  // works with WiFi off too (Bluetooth setup mode)
  char s[9];
  snprintf(s, sizeof s, "%02x%02x%02x%02x", m[2], m[3], m[4], m[5]);
  return s;
}

bool publishTelemetry(const Metric *metrics, int count, const String &info, String &why) {
  why = "";
  if (!netUp() || !telemetryConfigured()) return why = T(S_N_NO_WIFI), false;
  Broker b;
  String id = deviceId();
  if (!b.open(id + "-sticky-telemetry", 1536)) return why = b.why, false;  // the identity record is about 1 KB
  bool ok = true;
  for (int i = 0; i < count; i++)
    ok &= b.mqtt.publish(("sensor/" + id + "/" + metrics[i].name).c_str(), metrics[i].value.c_str(), true);
  if (info.length()) ok &= b.mqtt.publish(("device/" + id + "/info").c_str(), info.c_str(), true);
  b.mqtt.loop();
  b.mqtt.disconnect();
  if (!ok) why = T(S_N_BROKER_NO_NUMBERS);
  return ok;
}
