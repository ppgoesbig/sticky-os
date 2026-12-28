// Fork: the time zone, right after a trip.
//
// The internet gives the board UTC; the hour on screen also needs the zone,
// device.timezone. That was picked once in the setup app and never looked at
// again, so a board taken to another zone kept the old hour. Now:
//
// - Set automatically (device.timezone_auto, on at first): on WiFi, the board
//   works out where it is from the WiFi networks around it, else from its
//   internet address, and keeps that place's zone. How often: tzone::due().
// - A phone's hotspot, or a VPN, can have an internet address from another
//   region. That answer alone never changes the clock: Settings > Display >
//   Time zone offers it, for a tap.
// - The same page has the list, to pick from by hand. Picking turns the
//   automatic setting off, or the next lookup would undo it.

#include "tzone.h"

static volatile bool zoneAsk;        // Check now, for the network task
static volatile bool zoneBusy;       // a lookup is on
static volatile uint32_t zonePicks;  // bumped by each choice by hand: a lookup already on its way is dropped
// Kept across deep sleep, or each wake would look again.
RTC_DATA_ATTR static time_t zoneLookedAt;
RTC_DATA_ATTR static uint8_t zoneAp[6];     // the access point it was looked up from
RTC_DATA_ATTR static char zoneOffer[64];    // a zone to offer, not sure enough to set; "": none
static char zoneSay[80];                    // the last lookup's outcome, under Check now; with zoneOffer, under dataLock

// Into the settings and the clock. Either task: the network one asks for the redraw itself.
static bool zoneSet(const char *posix) {
  String err, json = String("\"") + posix + "\"";
  pj::Val val;
  bool ok = pj::parse(json.c_str(), json.length(), val) && cfg::setInPlace("device.timezone", val, err);
  if (ok) netApplyTimezone();
  Serial.printf("time zone: %s%s%s\n", posix, ok ? "" : ", not set: ", err.c_str());
  if (ok) fetchAsk[APP_CALENDAR] = true;  // all-day events start at the local midnight
  return ok;
}

static void zoneAutoSet(bool on) {
  String err;
  const char *text = on ? "true" : "false";
  pj::Val val;
  bool ok = pj::parse(text, strlen(text), val) && cfg::setInPlace("device.timezone_auto", val, err);
  Serial.printf("time zone: automatic %s%s%s\n", text, ok ? "" : ": ", err.c_str());
}

// The network task, on WiFi: a lookup when it's asked for, or due.
static void zoneNetTick() {
  static uint32_t retryAt;
  static uint8_t fails;
  if (!timeKnown() || aiOnNetwork()) return;  // the offset needs the date; one TLS session at a time
  bool asked = zoneAsk;
  uint8_t ap[6];
  if (!netAccessPoint(ap)) return;
  if (!asked) {
    if (!cfg::flag("device.timezone_auto") || !tzone::due(zoneLookedAt, time(nullptr), zoneAp, ap)) return;
    if (fails && (int32_t)(millis() - retryAt) < 0) return;
  }
  uint32_t picks = zonePicks;
  zoneAsk = false, zoneBusy = true;  // asked again meanwhile: another one after this
  NetFast fast;
  NetZone z;
  String error;
  bool ok = netFindZone(z, error);
  zoneBusy = false;
  char say[sizeof zoneSay] = "", offer[sizeof zoneOffer] = "";
  if (!ok) {
    fails = min<uint8_t>(fails + 1, 6);
    retryAt = millis() + backoffMs(fails);
    utf8Copy(say, error.c_str(), sizeof say);
  } else {
    fails = 0;
    zoneLookedAt = time(nullptr);
    memcpy(zoneAp, ap, 6);
    char posix[64];
    bool differs = tzone::fromLookup(z.name, z.offset, netTimezone().c_str(), time(nullptr), posix, sizeof posix);
    Serial.printf("time zone: %s from the %s%s, %s\n", z.name, z.how, z.sure ? "" : " (a phone's or a VPN's)", differs ? "not the board's" : "as set");
    if (picks != zonePicks) return;  // picked by hand meanwhile: that stands
    // A zone found for a board that never had one is kept too, with its summer time rule.
    if (z.sure && (differs || !cfg::isSet("device.timezone"))) fetchDone[APP_CLOCK] = zoneSet(posix);
    else if (differs) strlcpy(offer, posix, sizeof offer);
    snprintf(say, sizeof say, T(offer[0] ? S_ZONE_UNSURE : S_ZONE_FOUND), tzone::label(posix));
  }
  xSemaphoreTake(dataLock, portMAX_DELAY);
  strlcpy(zoneSay, say, sizeof zoneSay);
  if (ok) strlcpy(zoneOffer, offer, sizeof zoneOffer);
  xSemaphoreGive(dataLock);
  fetchDone[APP_SETTINGS] = true;
}

// The time in a zone now, as the board writes times: "9:12 PM".
static String zoneClock(const char *posix) {
  int32_t off;
  time_t t = time(nullptr);
  if (!timeKnown() || !tzone::offsetAt(posix, t, off)) return "";
  t += off;
  struct tm tm;
  gmtime_r(&t, &tm);
  char v[16];
  tStrftime(v, sizeof v, "%H:%M", &tm);
  return v;
}

static String zoneName() {
  String tz = netTimezone();
  return tzone::label(tz.c_str());
}

static const int ZONE_AUTO = 110, ZONE_CHECK = 700, ZONE_TAKE = 701;  // the rows' ids

static void zoneRows(std::vector<ListRow> &rows) {
  char say[sizeof zoneSay], offer[sizeof zoneOffer];
  xSemaphoreTake(dataLock, portMAX_DELAY);
  strlcpy(say, zoneSay, sizeof say);
  strlcpy(offer, zoneOffer, sizeof offer);
  xSemaphoreGive(dataLock);
  String tz = netTimezone();
  bool autoOn = cfg::flag("device.timezone_auto");
  int now = tzone::choiceOf(tz.c_str());
  rows.push_back({ROW_BACK, -1, -1, T(S_SET_TIMEZONE), "", false});
  if (offer[0] && tz != offer)
    rows.push_back({ROW_LINK, ZONE_TAKE, SI_CLOCK12, TF(S_ZONE_TAKE, tzone::label(offer)), TF(S_ZONE_TAKE_HINT, zoneClock(offer).c_str()), false});
  rows.push_back({ROW_SWITCH, ZONE_AUTO, -1, T(S_ZONE_AUTO), T(autoOn ? S_ZONE_AUTO_ON : S_ZONE_AUTO_OFF), autoOn});
  rows.push_back({ROW_LINK, ZONE_CHECK, SI_CHECK, T(S_ZONE_CHECK), (zoneAsk || zoneBusy) && netUp() ? String(T(S_CHECKING)) : say[0] ? String(say) : String(T(S_ZONE_CHECK_HINT)), false});
  if (now < 0) rows.push_back({ROW_INFO, -1, -1, T(S_ZONE_NOW), tz + "  " + zoneClock(tz.c_str()), false});
  rows.push_back({ROW_HEADER, -1, -1, T(S_ZONE_PICK), "", false});
  for (int i = 0; i < tzone::CHOICE_COUNT; i++)
    rows.push_back({ROW_RADIO, i, -1, zoneClock(tzone::CHOICES[i].posix) + "  " + tzone::CHOICES[i].label, "", now == i});  // the time first: it's what to match
}

static void zoneOfferClear() {
  xSemaphoreTake(dataLock, portMAX_DELAY);
  zoneOffer[0] = zoneSay[0] = 0;
  xSemaphoreGive(dataLock);
}

// A zone from the list.
static void zonePick(int i) {
  if (i < 0 || i >= tzone::CHOICE_COUNT) return;
  zonePicks++;
  zoneAutoSet(false);
  zoneSet(tzone::CHOICES[i].posix);
  zoneOfferClear();
}

// The offered one. Automatic stays as it was: the board asked, and this is the answer.
static void zoneTake() {
  char offer[sizeof zoneOffer];
  xSemaphoreTake(dataLock, portMAX_DELAY);
  strlcpy(offer, zoneOffer, sizeof offer);
  xSemaphoreGive(dataLock);
  if (!offer[0]) return;
  zonePicks++;
  zoneSet(offer);
  zoneOfferClear();
}

static void zoneCheckNow() {
  if (netUp()) {
    zoneAsk = true;  // the network task looks, and asks for a redraw
    return;
  }
  xSemaphoreTake(dataLock, portMAX_DELAY);
  utf8Copy(zoneSay, T(S_ZONE_NO_WIFI), sizeof zoneSay);
  xSemaphoreGive(dataLock);
}

static void zoneAutoToggle() {
  bool on = !cfg::flag("device.timezone_auto");
  zonePicks++;
  zoneAutoSet(on);
  if (on) zoneCheckNow();
}

// The serial port's "timezone".
static void zoneReport() {
  Serial.printf("time zone: %s (%s), automatic %d, offered \"%s\", last looked up %ld\n", netTimezone().c_str(), zoneName().c_str(),
                cfg::flag("device.timezone_auto"), zoneOffer, (long)zoneLookedAt);
}
