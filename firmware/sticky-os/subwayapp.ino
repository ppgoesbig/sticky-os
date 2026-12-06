// Fork (v1.16): the Subway app, in the Bus app's place: the next NYC subway
// trains at your station, both ways, counting down. v1.17: Transit, with NYC
// buses too, and what's near you to pick from.
//
// The places are the subway.stations setting (one or two stations, by name
// or stop id) and the bus.stops setting (one or two stops, by code), set
// from the setup app or here: tap the name for "Near you", the stations and
// bus stops nearest the board (where it is, from the WiFi around it: see
// netLocate), and tap one; or type a station's name. Trains are MTA's
// GTFS-realtime feeds (public, no key); buses MTA Bus Time (a free key,
// bus.key). Each is read while the app is on screen, every SUBWAY_EVERY_S.
//
//   tap the name         Near you: pick a station or stop (it replaces the one shown)
//   swipe up / down      the next place, with more than one
//   OK                   fetch now
//   UP / DOWN            the next app, as everywhere

#define SUBWAY_EVERY_S 60
#define NEAR_KEEP_S (6 * 3600)  // where the board is, found again after this (it seldom moves)

RTC_DATA_ATTR static int subwayShown;   // which place is on screen, kept across deep sleep
static SubwayBoard *subwayBoard;        // each station's last good reply, and (the last) the network task's; PSRAM
static String subwayError[SUBWAY_MAX_STATIONS];  // why the last try failed; under dataLock
static BusBoard *busBoard;              // the same for bus stops
static String busError[BUS_MAX_STOPS];
static int subwayFound[8], subwayFoundN;          // the search's stations (SUB_RESULTS)
static bool subwayDemoOn;
static int subwayDemoStation();

// Near you. Where the board is (kept across deep sleep), and the bus stops near it. Under dataLock.
RTC_DATA_ATTR static float hereLat, hereLon;
RTC_DATA_ATTR static int hereMetres;
RTC_DATA_ATTR static char hereHow[8];
RTC_DATA_ATTR static time_t hereAt;
static volatile bool nearLocate, nearBusAsk;  // asked of the network task
static String nearError, nearBusError;
static BusStop busNear[BUS_NEAR_MAX];
static int busNearN = -1;  // -1: not looked for yet

static void subwayBegin() {
  subwayBoard = (SubwayBoard *)heap_caps_calloc(SUBWAY_MAX_STATIONS + 1, sizeof(SubwayBoard), MALLOC_CAP_SPIRAM);
  if (!subwayBoard) subwayBoard = (SubwayBoard *)calloc(SUBWAY_MAX_STATIONS + 1, sizeof(SubwayBoard));
  busBoard = (BusBoard *)heap_caps_calloc(BUS_MAX_STOPS + 1, sizeof(BusBoard), MALLOC_CAP_SPIRAM);
  if (!busBoard) busBoard = (BusBoard *)calloc(BUS_MAX_STOPS + 1, sizeof(BusBoard));
}

static int subwayStationsNow(int *out) {
  return subwayStations(cfg::str("subway.stations").c_str(), out, SUBWAY_MAX_STATIONS);
}
static int busStopsNow(BusStop *out) {
  return busStopsSetting(cfg::str("bus.stops").c_str(), out, BUS_MAX_STOPS);
}

// The places (TransitPlace, bus.h), stations first: the one on screen is subwayShown among them.
static int transitPlaces(TransitPlace *out) {
  int st[SUBWAY_MAX_STATIONS], ns = subwayStationsNow(st), n = 0;
  if (subwayDemoOn) st[0] = subwayDemoStation(), ns = 1;
  for (int i = 0; i < ns; i++) out[n] = {}, out[n].index = i, out[n++].station = st[i];
  BusStop bs[BUS_MAX_STOPS];
  int nb = subwayDemoOn ? 0 : busStopsNow(bs);
  for (int i = 0; i < nb; i++) out[n] = {}, out[n].bus = true, out[n].index = i, out[n++].stop = bs[i];
  return n;
}
static const int TRANSIT_MAX = SUBWAY_MAX_STATIONS + BUS_MAX_STOPS;

static bool subwayFresh() {
  TransitPlace pl[TRANSIT_MAX];
  int n = transitPlaces(pl);
  if (!n) return true;  // nothing to fetch
  const TransitPlace &p = pl[constrain(subwayShown, 0, n - 1)];
  xSemaphoreTake(dataLock, portMAX_DELAY);
  bool fresh;
  if (p.bus) {
    const BusBoard &b = busBoard[p.index];
    fresh = b.ok && !strcmp(b.code, p.stop.code) && time(nullptr) - b.at < SUBWAY_EVERY_S;
  } else {
    const SubwayBoard &b = subwayBoard[p.index];
    fresh = b.ok && b.station == p.station && time(nullptr) - b.at < SUBWAY_EVERY_S;
  }
  xSemaphoreGive(dataLock);
  return fresh;
}

// On the network task: where the board is, then the bus stops near it.
static void nearNetTick() {
  if (nearLocate) {
    NetPlace p = {};
    String err;
    bool ok = netLocate(p, err);
    Serial.printf("transit: %s\n", ok ? String("here is " + String(p.lat, 5) + ", " + String(p.lon, 5) + " (" + p.how + ", " + p.metres + " m)").c_str()
                                      : ("can't tell where: " + err).c_str());
    xSemaphoreTake(dataLock, portMAX_DELAY);
    if (ok) {
      hereLat = p.lat, hereLon = p.lon, hereMetres = p.metres, hereAt = time(nullptr);
      strlcpy(hereHow, p.how, sizeof hereHow);
      busNearN = -1;
    }
    nearError = ok ? "" : err;
    nearLocate = false;
    if (ok && busConfigured()) nearBusAsk = true;
    xSemaphoreGive(dataLock);
    fetchDone[APP_SUBWAY] = true;
  }
  if (nearBusAsk && hereAt && busConfigured()) {
    BusStop found[BUS_NEAR_MAX];
    int n = BUS_NEAR_MAX;
    String err;
    bool ok = fetchBusStops(hereLat, hereLon, found, n, err);
    Serial.printf("transit: %d bus stops near%s%s\n", ok ? n : 0, ok ? "" : ", ", err.c_str());
    xSemaphoreTake(dataLock, portMAX_DELAY);
    for (int i = 0; i < n; i++) busNear[i] = found[i];
    busNearN = ok ? n : 0;
    nearBusError = err;
    xSemaphoreGive(dataLock);
    fetchDone[APP_SUBWAY] = true;
  }
  nearBusAsk = false;
}

// On the network task: the place on screen, when it's due or asked for.
static void subwayNetTick() {
  static uint32_t nextAt;
  static uint8_t fails;
  static String lastKey;
  if (!subwayBoard || !busBoard) return;
  if (nearLocate || nearBusAsk) {
    fetchAsk[APP_SUBWAY] = false;
    return nearNetTick();
  }
  TransitPlace pl[TRANSIT_MAX];
  int n = transitPlaces(pl);
  if (!n || subwayDemoOn) {
    fetchAsk[APP_SUBWAY] = false;
    return;
  }
  int i = constrain(subwayShown, 0, n - 1);
  const TransitPlace &p = pl[i];
  String key = p.bus ? String("bus ") + p.stop.code : String(p.station);
  bool asked = fetchAsk[APP_SUBWAY];
  if (!asked) {
    if (!(screen == SCREEN_APP && app == APP_SUBWAY && subwayMode == SUB_VIEW)) return;
    if (key == lastKey && nextAt && (int32_t)(millis() - nextAt) < 0) return;
    if (aiOnNetwork()) return;  // one TLS session at a time; asked for, it goes ahead
  }
  fetchAsk[APP_SUBWAY] = false;
  String error;
  bool ok;
  if (p.bus) {
    BusBoard &fresh = busBoard[BUS_MAX_STOPS];  // only this task touches it
    fresh = {};
    strlcpy(fresh.code, p.stop.code, sizeof fresh.code);
    ok = fetchBus(fresh, error);
    xSemaphoreTake(dataLock, portMAX_DELAY);
    BusBoard &b = busBoard[p.index];
    if (ok) b = fresh;
    else if (strcmp(b.code, p.stop.code)) b = {}, strlcpy(b.code, p.stop.code, sizeof b.code);  // another stop's: gone
    busError[p.index] = error;
    xSemaphoreGive(dataLock);
  } else {
    SubwayBoard &fresh = subwayBoard[SUBWAY_MAX_STATIONS];
    fresh = {};
    fresh.station = p.station;
    ok = fetchSubway(fresh, error);
    xSemaphoreTake(dataLock, portMAX_DELAY);
    if (ok) subwayBoard[p.index] = fresh;
    else if (subwayBoard[p.index].station != p.station) subwayBoard[p.index] = {}, subwayBoard[p.index].station = p.station;
    subwayError[p.index] = error;
    xSemaphoreGive(dataLock);
  }
  fails = ok ? 0 : min<uint8_t>(fails + 1, 6);
  nextAt = millis() + (ok ? SUBWAY_EVERY_S * 1000UL : min<uint32_t>(backoffMs(fails), 5 * 60000UL));
  if (!nextAt) nextAt = 1;
  lastKey = key;
  fetchDone[APP_SUBWAY] = true;
}

// ---------------------------------------------------------------- drawing

// Where the name was drawn: a tap there opens Near you.
static int subwayNameBottom;

// The station's lines as bullet labels ("GS" is "S"; one S however many shuttles).
static int subwayRouteLabels(int station, const char **out, int max) {
  int n = 0;
  const char *rs = subwayStationRoutes(station);
  static char words[2][16][4];  // two stations' at once (Near you): each call its own
  static int which;
  char (*w)[4] = words[which ^= 1];
  int nw = 0;
  for (const char *p = rs; *p && nw < 16;) {
    while (*p == ' ') p++;
    int k = 0;
    while (*p && *p != ' ') {
      if (k < 3) w[nw][k++] = *p;
      p++;
    }
    if (!k) break;
    w[nw][k] = 0;
    const char *label = subwayRouteLabel(w[nw]);
    bool dup = false;
    for (int j = 0; j < n; j++) dup |= !strcmp(out[j], label);
    if (!dup && n < max) out[n++] = label == w[nw] ? w[nw] : label;
    nw++;
  }
  return n;
}

// Bus Time's names are in capitals ("5 AV/UNION ST"): as words ("5 Av/Union St").
static String busTitle(const char *s) {
  String out;
  bool start = true;
  for (const char *p = s; *p; p++) {
    char c = *p;
    if (isalpha((unsigned char)c)) {
      out += start ? (char)toupper((unsigned char)c) : (char)tolower((unsigned char)c);
      start = false;
    } else {
      out += c;
      start = !isdigit((unsigned char)c) && c != '\'';  // "42nd" stays, "B'way" too
    }
  }
  out.replace("Sbs", "SBS");
  return out;
}

static const char *busDirWord(const char *d) {
  static const struct { const char *d; StrId s; } DIRS[] = {{"N", S_TBUS_DIR_N}, {"S", S_TBUS_DIR_S}, {"E", S_TBUS_DIR_E}, {"W", S_TBUS_DIR_W},
                                                         {"NE", S_TBUS_DIR_NE}, {"NW", S_TBUS_DIR_NW}, {"SE", S_TBUS_DIR_SE}, {"SW", S_TBUS_DIR_SW}};
  for (auto &x : DIRS)
    if (!strcmp(d, x.d)) return T(x.s);
  return "";
}

static void walkText(int metres, char *out, size_t cap) {
  int mins = max(1, (int)lround(metres * 1.3 / 80));  // streets aren't straight lines: 80 m a minute, a third more
  snprintf(out, cap, T(S_NEAR_WALK), mins);
}

static void drawSubwayResults() {
  text(16, BODY_Y + 40, &FreeSansBold18pt7b, T(S_SUB_PICK_TITLE));
  canvas->fillRect(16, BODY_Y + 54, W - 32, 2, INK);
  const int rowH = 62, top = BODY_Y + 60;
  int rows = min(subwayFoundN, (H - top - 70) / rowH);
  if (!subwayFoundN) textCentre(W / 2, H / 2, &FreeSans12pt7b, T(S_SUB_FOUND_NONE));
  for (int r = 0; r < rows; r++) {
    int s = subwayFound[r], y = top + r * rowH;
    text(16, y + 28, &FreeSansBold12pt7b, fitted(&FreeSansBold12pt7b, subwayStationName(s), W - 32).c_str());
    const char *labels[16];
    int nl = subwayRouteLabels(s, labels, 16), bx = 16 + 11;
    for (int k = 0; k < nl && bx < W - 30; k++) {
      bool wide = strlen(labels[k]) > 1;
      if (wide) bx += 6;
      fdraw::routeBullet(*canvas, bx, y + 46, 11, labels[k], false, &FreeSansBold9pt7b);
      bx += wide ? 40 : 28;
    }
    canvas->drawFastHLine(16, y + rowH - 2, W - 32, INK);
  }
  pillButton(16, H - 62, TALL ? W - 32 : 300, 50, T(S_SUB_SEARCH_AGAIN), false, &FreeSansBold12pt7b);
}

// Near you's stations (the nearest four): the same for drawing and for taps.
static int nearStations(int *out, int *metres) {
  if (!hereAt) return 0;
  return subwayNearest(hereLat, hereLon, out, metres, 4);
}

static void drawNearby() {
  fdraw::NearbyView v = {};
  v.title = T(S_NEAR_TITLE);
  v.subHead = T(S_NEAR_SUBWAY), v.busHead = T(S_NEAR_BUS);
  v.typeBtn = T(S_NEAR_TYPE), v.againBtn = T(S_NEAR_AGAIN);
  char where[96];
  String cant;
  if (nearLocate && !hereAt) v.where = T(S_NEAR_LOCATING);
  else if (!hereAt) {
    cant = TF(S_NEAR_CANT, nearError.length() ? nearError.c_str() : "?");
    v.where = cant.c_str();
  } else if (!strcmp(hereHow, "wifi")) snprintf(where, sizeof where, T(S_NEAR_WIFI), max(10, (hereMetres + 5) / 10 * 10)), v.where = where;
  else v.where = T(!strcmp(hereHow, "set") ? S_NEAR_SET : S_NEAR_ADDRESS);
  if (nearLocate && hereAt) v.where = T(S_NEAR_LOCATING);
  int st[4], m[4];
  v.nSub = nearStations(st, m);
  for (int i = 0; i < v.nSub; i++) {
    fdraw::NearRow &r = v.sub[i];
    strlcpy(r.name, subwayStationName(st[i]), sizeof r.name);
    r.routeCount = subwayRouteLabels(st[i], r.routes, 12);
    walkText(m[i], r.walk, sizeof r.walk);
  }
  v.subNote = hereAt ? "" : nearLocate ? T(S_NEAR_LOCATING) : "";
  if (!busConfigured()) v.busNote = T(S_NEAR_BUS_KEY);
  else if (!hereAt) v.busNote = v.subNote;
  else if (busNearN < 0 || nearBusAsk) v.busNote = T(S_NEAR_BUS_GETTING);
  else if (!busNearN) v.busNote = nearBusError.length() ? nearBusError.c_str() : T(S_NEAR_BUS_NONE);
  v.nBus = max(0, min(busNearN, 4));
  for (int i = 0; i < v.nBus; i++) {
    fdraw::NearRow &r = v.bus[i];
    strlcpy(r.name, busTitle(busNear[i].name).c_str(), sizeof r.name);
    const char *dw = busDirWord(busNear[i].dir);
    snprintf(r.sub, sizeof r.sub, "%s%s%s", dw, dw[0] ? "  ·  " : "", busNear[i].routes);
    walkText(busNear[i].metres, r.walk, sizeof r.walk);
  }
  fdraw::nearbyScreen(*canvas, W, H, BODY_Y, v, &FreeSansBold18pt7b, &FreeSansBold12pt7b, &FreeSansBold12pt7b, &FreeSans9pt7b,
                      &FreeSansBold9pt7b, &FreeSansBold12pt7b);
}

static void drawBusStop(const TransitPlace &p, int places) {
  const BusBoard &b = busBoard[p.index];
  bool have = b.ok && !strcmp(b.code, p.stop.code);
  time_t now = time(nullptr);
  fdraw::BusView v = {};
  String name = busTitle(have && b.name[0] ? b.name : p.stop.name[0] ? p.stop.name : p.stop.code);
  v.stop = name.c_str();
  // Under the name: which way, and the routes seen.
  String sub = busDirWord(p.stop.dir);
  if (have) {
    String routes;
    for (int k = 0; k < b.n; k++)
      if ((" " + routes + " ").indexOf(String(" ") + b.arr[k].route + " ") < 0) routes += String(routes.length() ? " " : "") + b.arr[k].route;
    if (routes.length()) sub += String(sub.length() ? "  ·  " : "") + routes;
  }
  v.sub = sub.c_str();
  String upd = have ? updatedText(b.at, 1) : String("");
  v.updated = upd.c_str();
  v.none = T(S_TBUS_NONE);
  v.foot = T(places > 1 ? S_SUB_FOOT_TWO : S_TBUS_FOOT);
  String why;
  if (!have) {
    why = busError[p.index];
    v.centre = T(why.length() ? S_TBUS_CANT : S_TBUS_GETTING);
  } else {
    for (int k = 0; k < b.n && v.n < 8; k++) {
      const BusArrival &a = b.arr[k];
      if (a.at && a.at < now - 30) continue;  // gone
      fdraw::BusRow &r = v.rows[v.n++];
      strlcpy(r.route, a.route, sizeof r.route);
      strlcpy(r.dest, busTitle(a.dest).c_str(), sizeof r.dest);
      long mins = a.at ? (long)(a.at - now) / 60 : -1;
      if (!a.at) strlcpy(r.when, capFirst(a.away).c_str(), sizeof r.when);
      else if (mins <= 0) strlcpy(r.when, T(S_SUB_NOW), sizeof r.when);
      else snprintf(r.when, sizeof r.when, T(S_SUB_MIN), mins);
    }
  }
  fdraw::busScreen(*canvas, W, H, BODY_Y, v, &FreeSansBold18pt7b, &FreeSansBold12pt7b, &FreeSans12pt7b, &FreeSansBold12pt7b, &FreeSans9pt7b,
                   &FreeSansBold12pt7b);
  if (!have && why.length()) {
    int mid = (BODY_Y + 98 + H - 34) / 2;
    failureLine(mid + 40, why);
    textCentre(W / 2, mid + 76, &FreeSans12pt7b, T(okHint(S_PRESS_OK_RETRY)));
  }
}

static void drawSubway() {
  fdraw::measure = textW;
  if (subwayMode == SUB_TYPING) return keyboardDraw(noteKb, BODY_Y + 4);
  if (subwayMode == SUB_RESULTS) return drawSubwayResults();
  if (subwayMode == SUB_NEARBY) return drawNearby();
  TransitPlace pl[TRANSIT_MAX];
  int n = transitPlaces(pl);
  if (!n) {  // nothing yet: what it does, and a button for what's near
    int y = BODY_Y + 56, w = TALL ? W - 56 : W - 120;
    for (const String &t : wrapped(&FreeSansBold18pt7b, T(S_SUB_PICK_TITLE), w)) text(28, y, &FreeSansBold18pt7b, t.c_str()), y += 42;
    y += 6;
    for (const String &t : wrapped(&FreeSans12pt7b, T(S_SUB_PICK), w)) text(28, y, &FreeSans12pt7b, t.c_str()), y += 30;
    pillButton(28, y + 20, TALL ? W - 56 : 320, 56, T(S_SUB_NEAR_BTN), true, &FreeSansBold12pt7b);
    subwayNameBottom = H;  // anywhere
    return;
  }
  int i = subwayShown = constrain(subwayShown, 0, n - 1);
  subwayNameBottom = BODY_Y + 88;
  if (pl[i].bus) return drawBusStop(pl[i], n);
  int si = pl[i].index;
  const SubwayBoard &b = subwayBoard[si];
  bool have = b.ok && b.station == pl[i].station;
  time_t now = time(nullptr);

  fdraw::SubwayView v = {};
  v.station = subwayStationName(pl[i].station);
  v.routeCount = subwayRouteLabels(pl[i].station, v.routes, 16);
  bool stale = false;
  String upd = have ? updatedText(b.at, 1, &stale) : String("");
  v.updated = upd.c_str();
  v.dirName[0] = T(S_SUB_NORTH), v.dirName[1] = T(S_SUB_SOUTH), v.none = T(S_SUB_NONE);
  v.foot = T(n > 1 ? S_SUB_FOOT_TWO : S_SUB_FOOT);
  String why;
  if (!have) {
    why = subwayError[si];
    v.centre = T(why.length() ? S_SUB_CANT : S_SUB_GETTING);
  } else {
    for (int d = 0; d < 2; d++)
      for (int k = 0; k < b.n[d] && v.n[d] < 8; k++) {
        long mins = (long)(b.arr[d][k].at - now) / 60;
        if (b.arr[d][k].at < now - 30) continue;  // gone
        fdraw::SubwayRow &r = v.rows[d][v.n[d]++];
        memcpy(r.route, b.arr[d][k].route, sizeof r.route);
        r.express = b.arr[d][k].express;
        strlcpy(r.dest, b.arr[d][k].dest, sizeof r.dest);
        if (mins <= 0) strlcpy(r.when, T(S_SUB_NOW), sizeof r.when);
        else snprintf(r.when, sizeof r.when, T(S_SUB_MIN), mins);
      }
  }
  fdraw::subwayScreen(*canvas, W, H, BODY_Y, v, &FreeSansBold18pt7b, &FreeSansBold12pt7b, &FreeSans12pt7b, &FreeSansBold18pt7b,
                      &FreeSans9pt7b, &FreeSansBold12pt7b, &FreeSansBold9pt7b);
  if (!have && why.length()) {
    int mid = (BODY_Y + 98 + H - 34) / 2;
    failureLine(mid + 40, why);
    textCentre(W / 2, mid + 76, &FreeSans12pt7b, T(okHint(S_PRESS_OK_RETRY)));
  }
}

// ---------------------------------------------------------------- taps, OK, swipes

static void subwayFind() {
  keyboardBegin(noteKb, "", T(S_SUB_FIND), T(S_SUB_FIND_HINT), 40);
  subwayMode = SUB_TYPING;
  render(false);
}

// Near you: where the board is (found again when asked, or when it's old), then what's near.
static void nearOpen(bool again) {
  subwayMode = SUB_NEARBY;
  xSemaphoreTake(dataLock, portMAX_DELAY);
  if (again || !hereAt || time(nullptr) - hereAt > NEAR_KEEP_S) nearLocate = true;
  else if (busConfigured() && busNearN < 0) nearBusAsk = true;
  xSemaphoreGive(dataLock);
  if (nearLocate || nearBusAsk) fetchFor(APP_SUBWAY, true);
  render(false);
}

// The combined index of a station or stop just saved, to show it.
static void transitShow(bool bus, int index) {
  int st[SUBWAY_MAX_STATIONS];
  subwayShown = bus ? subwayStationsNow(st) + index : index;
}

// Which of its kind a new pick replaces: the one on screen when it's that
// kind, else the next free one, else the first.
static int transitSlot(bool bus, int have, int max) {
  TransitPlace pl[TRANSIT_MAX];
  int n = transitPlaces(pl);
  if (n && subwayShown >= 0 && subwayShown < n && pl[subwayShown].bus == bus) return pl[subwayShown].index;
  return have < max ? have : 0;
}

static bool transitSave(const char *key, const String &value) {
  String v = value, err;  // as a JSON string: Bus Time's names could hold a quote
  v.replace("\\", "/");
  v.replace("\"", "'");
  String json = "\"" + v + "\"";
  pj::Val val;
  bool ok = pj::parse(json.c_str(), json.length(), val) && cfg::setInPlace(key, val, err);
  Serial.printf("transit: %s %s: %s\n", key, value.c_str(), ok ? "saved" : err.c_str());
  return ok;
}

// A station picked: it takes the place of the one on screen (or is added).
static void subwayPick(int station) {
  int st[SUBWAY_MAX_STATIONS], n = subwayStationsNow(st);
  int i = transitSlot(false, n, SUBWAY_MAX_STATIONS);
  for (int k = 0; k < n; k++)
    if (st[k] == station) i = k;  // already there: show it
  st[i] = station;
  if (i >= n) n = i + 1;
  // Each by its first stop id (names repeat: "86 St"); the id finds the whole complex.
  String value;
  for (int k = 0; k < n; k++) {
    String ids = subwayStationIds(st[k]);
    int sp = ids.indexOf(' ');
    value += String(k ? "; " : "") + (sp > 0 ? ids.substring(0, sp) : ids);
  }
  transitSave("subway.stations", value);
  transitShow(false, i);
  subwayMode = SUB_VIEW;
  xSemaphoreTake(dataLock, portMAX_DELAY);
  subwayBoard[i] = {};
  subwayBoard[i].station = station;
  subwayError[i] = "";
  xSemaphoreGive(dataLock);
  fetchFor(APP_SUBWAY, true);
  render(false);
}

static void busPick(const BusStop &stop) {
  BusStop bs[BUS_MAX_STOPS];
  int n = busStopsNow(bs);
  int i = transitSlot(true, n, BUS_MAX_STOPS);
  for (int k = 0; k < n; k++)
    if (!strcmp(bs[k].code, stop.code)) i = k;
  bs[i] = stop;
  if (i >= n) n = i + 1;
  String value;
  for (int k = 0; k < n; k++) {
    char e[80];
    busStopEntry(bs[k], e, sizeof e);
    value += String(k ? "; " : "") + e;
  }
  transitSave("bus.stops", value);
  transitShow(true, i);
  subwayMode = SUB_VIEW;
  xSemaphoreTake(dataLock, portMAX_DELAY);
  busBoard[i] = {};
  strlcpy(busBoard[i].code, stop.code, sizeof busBoard[i].code);
  busError[i] = "";
  xSemaphoreGive(dataLock);
  fetchFor(APP_SUBWAY, true);
  render(false);
}

static void subwayKeyboardDone() {
  String q = noteKb.text;
  q.trim();
  if (!q.length()) {
    subwayMode = SUB_VIEW;
    return render(false);
  }
  subwayFoundN = subwaySearch(q.c_str(), subwayFound, 8);
  Serial.printf("subway: \"%s\", %d stations\n", q.c_str(), subwayFoundN);
  if (subwayFoundN == 1) return subwayPick(subwayFound[0]);
  subwayMode = SUB_RESULTS;
  render(false);
}

static void nearTap(int x, int y) {
  fdraw::NearbyLayout L = fdraw::nearbyLayout(W, H, BODY_Y);
  if (y >= L.btnY - 6) return x < L.btn2X - 8 ? subwayFind() : nearOpen(true);
  auto row = [&](int lx, int ly, int count) {
    if (x < lx || x > lx + L.colW || y < ly - 8) return -1;
    int r = (y - ly) / L.rowH;
    return r < min(count, L.rows) ? r : -1;
  };
  int st[4], m[4];
  int ns = nearStations(st, m);
  int r = row(L.subX, L.subY, ns);
  if (r >= 0) return subwayPick(st[r]);
  r = row(L.busX, L.busY, max(0, min(busNearN, 4)));
  if (r >= 0) {
    BusStop s = busNear[r];
    return busPick(s);
  }
}

static void subwayTap(int x, int y) {
  if (subwayMode == SUB_TYPING) {
    int r = keyboardTap(noteKb, x, y);
    if (r == KB_CHANGED) return redrawSoon();
    if (r == KB_CANCEL) {
      subwayMode = SUB_VIEW;
      return render(false);
    }
    if (r == KB_DONE) subwayKeyboardDone();
    return;
  }
  if (subwayMode == SUB_NEARBY) return nearTap(x, y);
  if (subwayMode == SUB_RESULTS) {
    if (y >= H - 70) return subwayFind();
    const int rowH = 62, top = BODY_Y + 60;
    int r = (y - top) / rowH;
    if (y >= top && r >= 0 && r < subwayFoundN && top + (r + 1) * rowH <= H - 70) return subwayPick(subwayFound[r]);
    if (!subwayFoundN) return subwayFind();
    return;
  }
  if (y < subwayNameBottom) return nearOpen(false);
  action();  // elsewhere: fetch now, as OK
}

static void subwayOk() {
  if (subwayMode == SUB_TYPING) return subwayKeyboardDone();
  if (subwayMode == SUB_RESULTS || subwayMode == SUB_NEARBY) {
    subwayMode = SUB_VIEW;
    return render(false);
  }
  TransitPlace pl[TRANSIT_MAX];
  if (!transitPlaces(pl)) return nearOpen(false);
  fetchFor(APP_SUBWAY, true);
  render(true);
}

// Up and down: the next place. True when it was one.
static bool subwaySwipe(int dx, int dy) {
  if (subwayMode != SUB_VIEW || abs(dx) >= abs(dy)) return false;
  TransitPlace pl[TRANSIT_MAX];
  int n = transitPlaces(pl);
  if (n < 2) return true;
  subwayShown = (subwayShown + (dy < 0 ? 1 : n - 1)) % n;
  const TransitPlace &p = pl[subwayShown];
  Serial.printf("transit: %d of %d, %s\n", subwayShown + 1, n, p.bus ? p.stop.code : subwayStationName(p.station));
  fetchFor(APP_SUBWAY, false);
  render(false);
  return true;
}

static void subwayIcon(int cx, int cy, int s, int t) { fdraw::subwayIcon(*canvas, cx, cy, s, t); }

// ---------------------------------------------------------------- demo, serial

// Demo mode (screenshots): Times Sq with trains every few minutes. Under dataLock.
static int subwayDemoStation() {
  int s;
  return subwaySearch("Times Sq-42", &s, 1) ? s : 0;
}

static void subwayDemoFill(bool on) {
  SubwayBoard &b = subwayBoard[0];
  b = {};
  subwayError[0] = "";
  if (!on) return;
  b.station = subwayDemoStation();
  static const struct { const char *r; bool x; const char *dest; int min; int dir; } DEMO[] = {
      {"1", false, "Van Cortlandt Park-242 St", 0, 0}, {"A", false, "Inwood-207 St", 2, 0}, {"7", true, "Flushing-Main St", 4, 0},
      {"Q", false, "96 St", 6, 0},  {"2", false, "Wakefield-241 St", 9, 0},  {"3", false, "New Lots Av", 1, 1},
      {"C", false, "Euclid Av", 3, 1}, {"R", false, "Bay Ridge-95 St", 5, 1}, {"1", false, "South Ferry", 7, 1},
      {"E", false, "World Trade Center", 8, 1}};
  time_t t = time(nullptr) + 20;
  for (auto &d : DEMO) {
    SubwayArrival &a = b.arr[d.dir][b.n[d.dir]++];
    strlcpy(a.route, d.r, sizeof a.route);
    a.express = d.x;
    strlcpy(a.dest, d.dest, sizeof a.dest);
    a.at = t + d.min * 60;
  }
  b.at = time(nullptr);
  b.ok = true;
}

static void subwayDemo(bool on) {
  subwayDemoOn = on;
  xSemaphoreTake(dataLock, portMAX_DELAY);
  subwayDemoFill(on);
  xSemaphoreGive(dataLock);
}

// The serial "subway" command: the places and what each last got; "subway find <words>"
// searches; "subway near" finds where the board is, and what's near.
static void subwayCommand(String args) {
  args.trim();
  if (args.startsWith("find ")) {
    int found[8], n = subwaySearch(args.c_str() + 5, found, 8);
    for (int k = 0; k < n; k++) Serial.printf("subway: %s (%s): %s\n", subwayStationName(found[k]), subwayStationIds(found[k]), subwayStationRoutes(found[k]));
    if (!n) Serial.println("subway: no station by that name");
    return;
  }
  if (args == "near") {
    xSemaphoreTake(dataLock, portMAX_DELAY);
    nearLocate = true;
    xSemaphoreGive(dataLock);
    fetchFor(APP_SUBWAY, true);
    Serial.println("transit: finding where the board is (see the lines that follow)");
    return;
  }
  TransitPlace pl[TRANSIT_MAX];
  int n = transitPlaces(pl);
  Serial.printf("transit: %d places, showing %d\n", n, n ? constrain(subwayShown, 0, n - 1) + 1 : 0);
  xSemaphoreTake(dataLock, portMAX_DELAY);
  if (hereAt) Serial.printf("transit: here %.5f, %.5f (%s, %d m)\n", hereLat, hereLon, hereHow, hereMetres);
  for (int k = 0; k < max(0, busNearN); k++) Serial.printf("transit:   near: bus %s %s %s, %d m: %s\n", busNear[k].code, busNear[k].dir, busNear[k].name, busNear[k].metres, busNear[k].routes);
  for (int i = 0; i < n; i++) {
    const TransitPlace &p = pl[i];
    if (p.bus) {
      const BusBoard &b = busBoard[p.index];
      bool have = b.ok && !strcmp(b.code, p.stop.code);
      Serial.printf("transit: %d bus stop %s %s, %s", i + 1, p.stop.code, p.stop.name, have ? "" : "nothing yet");
      if (have) Serial.printf("%d buses, %ld s old", b.n, (long)(time(nullptr) - b.at));
      if (busError[p.index].length()) Serial.printf(", error: %s", busError[p.index].c_str());
      Serial.println();
      for (int k = 0; have && k < b.n; k++) {
        char hm[12] = "--:--";
        time_t at = b.arr[k].at;
        if (at) tStrftime(hm, sizeof hm, "%H:%M", localtime(&at));
        Serial.printf("transit:   %s %s %s (%s)\n", b.arr[k].route, hm, b.arr[k].dest, b.arr[k].away);
      }
      continue;
    }
    const SubwayBoard &b = subwayBoard[p.index];
    bool have = b.ok && b.station == p.station;
    Serial.printf("transit: %d %s, %s", i + 1, subwayStationName(p.station), have ? "" : "nothing yet");
    if (have) Serial.printf("%d north, %d south, %ld s old", b.n[0], b.n[1], (long)(time(nullptr) - b.at));
    if (subwayError[p.index].length()) Serial.printf(", error: %s", subwayError[p.index].c_str());
    Serial.println();
    for (int d = 0; have && d < 2; d++)
      for (int k = 0; k < b.n[d]; k++) {
        char hm[12];
        time_t at = b.arr[d][k].at;
        tStrftime(hm, sizeof hm, "%H:%M", localtime(&at));
        Serial.printf("subway:   %s %s%s %s %s\n", d ? "S" : "N", b.arr[d][k].route, b.arr[d][k].express ? "X" : "", hm, b.arr[d][k].dest);
      }
  }
  xSemaphoreGive(dataLock);
}
