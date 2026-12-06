// Fork (v1.16): the Subway app, in the Bus app's place: the next NYC subway
// trains at your station, both ways, counting down.
//
// The stations are the subway.stations setting (one or two, by name or stop
// id), set from the setup app or here: tap the station's name, type part of
// another's, pick it. Times are MTA's GTFS-realtime feeds (public, no key):
// each of the feeds the station's lines are in, read while the app is on
// screen, every SUBWAY_EVERY_S. The minutes count down with the clock.
//
//   tap the name         find another station (with two: changes the one shown)
//   swipe up / down      the other station, with two
//   OK                   fetch now
//   UP / DOWN            the next app, as everywhere

#define SUBWAY_EVERY_S 60

RTC_DATA_ATTR static int subwayShown;   // which of the two is on screen, kept across deep sleep
static SubwayBoard *subwayBoard;        // each station's last good reply, and (the last) the network task's; PSRAM
static String subwayError[SUBWAY_MAX_STATIONS];  // why the last try failed; under dataLock
static int subwayFound[8], subwayFoundN;          // the search's stations (SUB_RESULTS)
static bool subwayDemoOn;
static int subwayDemoStation();

static void subwayBegin() {
  subwayBoard = (SubwayBoard *)heap_caps_calloc(SUBWAY_MAX_STATIONS + 1, sizeof(SubwayBoard), MALLOC_CAP_SPIRAM);
  if (!subwayBoard) subwayBoard = (SubwayBoard *)calloc(SUBWAY_MAX_STATIONS + 1, sizeof(SubwayBoard));
}

static int subwayStationsNow(int *out) {
  return subwayStations(cfg::str("subway.stations").c_str(), out, SUBWAY_MAX_STATIONS);
}

static bool subwayFresh() {
  int st[SUBWAY_MAX_STATIONS], n = subwayStationsNow(st);
  if (!n) return true;  // nothing to fetch
  int i = constrain(subwayShown, 0, n - 1);
  xSemaphoreTake(dataLock, portMAX_DELAY);
  const SubwayBoard &b = subwayBoard[i];
  bool fresh = b.ok && b.station == st[i] && time(nullptr) - b.at < SUBWAY_EVERY_S;
  xSemaphoreGive(dataLock);
  return fresh;
}

// On the network task: the station on screen, when it's due or asked for.
static void subwayNetTick() {
  static uint32_t nextAt;
  static uint8_t fails;
  static int lastStation = -1;
  int st[SUBWAY_MAX_STATIONS], n = subwayStationsNow(st);
  if (!n || subwayDemoOn || !subwayBoard) {
    fetchAsk[APP_SUBWAY] = false;
    return;
  }
  int i = constrain(subwayShown, 0, n - 1);
  bool asked = fetchAsk[APP_SUBWAY];
  if (!asked) {
    if (!(screen == SCREEN_APP && app == APP_SUBWAY && subwayMode == SUB_VIEW)) return;
    if (st[i] == lastStation && nextAt && (int32_t)(millis() - nextAt) < 0) return;
    if (aiOnNetwork()) return;  // one TLS session at a time; asked for, it goes ahead
  }
  fetchAsk[APP_SUBWAY] = false;
  SubwayBoard &fresh = subwayBoard[SUBWAY_MAX_STATIONS];  // only this task touches it
  fresh = {};
  fresh.station = st[i];
  String error;
  bool ok = fetchSubway(fresh, error);
  xSemaphoreTake(dataLock, portMAX_DELAY);
  if (ok) subwayBoard[i] = fresh;
  else if (subwayBoard[i].station != st[i]) subwayBoard[i] = {}, subwayBoard[i].station = st[i];  // another station's: gone
  subwayError[i] = error;
  xSemaphoreGive(dataLock);
  fails = ok ? 0 : min<uint8_t>(fails + 1, 6);
  nextAt = millis() + (ok ? SUBWAY_EVERY_S * 1000UL : min<uint32_t>(backoffMs(fails), 5 * 60000UL));
  if (!nextAt) nextAt = 1;
  lastStation = st[i];
  fetchDone[APP_SUBWAY] = true;
}

// ---------------------------------------------------------------- drawing

// Where the name was drawn: a tap there finds another station.
static int subwayNameBottom;

// The station's lines as bullet labels ("GS" is "S"; one S however many shuttles).
static int subwayRouteLabels(int station, const char **out, int max) {
  int n = 0;
  const char *rs = subwayStationRoutes(station);
  static char words[16][4];
  int nw = 0;
  for (const char *p = rs; *p && nw < 16;) {
    while (*p == ' ') p++;
    int k = 0;
    while (*p && *p != ' ') {
      if (k < 3) words[nw][k++] = *p;
      p++;
    }
    if (!k) break;
    words[nw][k] = 0;
    const char *label = subwayRouteLabel(words[nw]);
    bool dup = false;
    for (int j = 0; j < n; j++) dup |= !strcmp(out[j], label);
    if (!dup && n < max) out[n++] = label == words[nw] ? words[nw] : label;
    nw++;
  }
  return n;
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

static void drawSubway() {
  fdraw::measure = textW;
  if (subwayMode == SUB_TYPING) return keyboardDraw(noteKb, BODY_Y + 4);
  if (subwayMode == SUB_RESULTS) return drawSubwayResults();
  int st[SUBWAY_MAX_STATIONS], n = subwayStationsNow(st);
  if (subwayDemoOn) st[0] = subwayDemoStation(), n = 1;
  if (!n) {  // no station yet: what it does, and a button to find one
    int y = BODY_Y + 56, w = TALL ? W - 56 : W - 120;
    for (const String &t : wrapped(&FreeSansBold18pt7b, T(S_SUB_PICK_TITLE), w)) text(28, y, &FreeSansBold18pt7b, t.c_str()), y += 42;
    y += 6;
    for (const String &t : wrapped(&FreeSans12pt7b, T(S_SUB_PICK), w)) text(28, y, &FreeSans12pt7b, t.c_str()), y += 30;
    pillButton(28, y + 20, TALL ? W - 56 : 320, 56, T(S_SUB_FIND), true, &FreeSansBold12pt7b);
    subwayNameBottom = H;  // anywhere
    return;
  }
  int i = subwayShown = constrain(subwayShown, 0, n - 1);
  const SubwayBoard &b = subwayBoard[i];
  bool have = b.ok && b.station == st[i];
  time_t now = time(nullptr);

  fdraw::SubwayView v = {};
  v.station = subwayStationName(st[i]);
  v.routeCount = subwayRouteLabels(st[i], v.routes, 16);
  bool stale = false;
  String upd = have ? updatedText(b.at, 1, &stale) : String("");
  v.updated = upd.c_str();
  v.dirName[0] = T(S_SUB_NORTH), v.dirName[1] = T(S_SUB_SOUTH), v.none = T(S_SUB_NONE);
  v.foot = T(n > 1 ? S_SUB_FOOT_TWO : S_SUB_FOOT);
  String why;
  if (!have) {
    why = subwayError[i];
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
  subwayNameBottom = BODY_Y + 88;
}

// ---------------------------------------------------------------- taps, OK, swipes

static void subwayFind() {
  keyboardBegin(noteKb, "", T(S_SUB_FIND), T(S_SUB_FIND_HINT), 40);
  subwayMode = SUB_TYPING;
  render(false);
}

// A station picked: it takes the place of the one on screen (or is the first).
static void subwayPick(int station) {
  int st[SUBWAY_MAX_STATIONS], n = subwayStationsNow(st);
  int i = n ? constrain(subwayShown, 0, n - 1) : 0;
  st[i] = station;
  if (i >= n) n = i + 1;
  // Each by its first stop id (names repeat: "86 St"); the id finds the whole complex.
  String value;
  for (int k = 0; k < n; k++) {
    String ids = subwayStationIds(st[k]);
    int sp = ids.indexOf(' ');
    value += String(k ? "; " : "") + (sp > 0 ? ids.substring(0, sp) : ids);
  }
  String json = "\"" + value + "\"", err;
  pj::Val val;
  bool ok = pj::parse(json.c_str(), json.length(), val) && cfg::setInPlace("subway.stations", val, err);
  Serial.printf("subway: stations %s: %s\n", value.c_str(), ok ? "saved" : err.c_str());
  subwayShown = i;
  subwayMode = SUB_VIEW;
  xSemaphoreTake(dataLock, portMAX_DELAY);
  subwayBoard[i] = {};
  subwayBoard[i].station = station;
  subwayError[i] = "";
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
  if (subwayMode == SUB_RESULTS) {
    if (y >= H - 70) return subwayFind();
    const int rowH = 62, top = BODY_Y + 60;
    int r = (y - top) / rowH;
    if (y >= top && r >= 0 && r < subwayFoundN && top + (r + 1) * rowH <= H - 70) return subwayPick(subwayFound[r]);
    if (!subwayFoundN) return subwayFind();
    return;
  }
  if (y < subwayNameBottom) return subwayFind();
  action();  // elsewhere: fetch now, as OK
}

static void subwayOk() {
  if (subwayMode == SUB_TYPING) return subwayKeyboardDone();
  if (subwayMode == SUB_RESULTS) {
    subwayMode = SUB_VIEW;
    return render(false);
  }
  int st[SUBWAY_MAX_STATIONS];
  if (!subwayStationsNow(st) && !subwayDemoOn) return subwayFind();
  fetchFor(APP_SUBWAY, true);
  render(true);
}

// Up and down: the other station. True when it was one.
static bool subwaySwipe(int dx, int dy) {
  if (subwayMode != SUB_VIEW || abs(dx) >= abs(dy)) return false;
  int st[SUBWAY_MAX_STATIONS], n = subwayStationsNow(st);
  if (n < 2) return true;
  subwayShown = (subwayShown + 1) % n;
  Serial.printf("subway: station %d of %d, %s\n", subwayShown + 1, n, subwayStationName(st[subwayShown]));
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

// The serial "subway" command: the stations and what each last got; "subway find <words>" searches.
static void subwayCommand(String args) {
  args.trim();
  if (args.startsWith("find ")) {
    int found[8], n = subwaySearch(args.c_str() + 5, found, 8);
    for (int k = 0; k < n; k++) Serial.printf("subway: %s (%s): %s\n", subwayStationName(found[k]), subwayStationIds(found[k]), subwayStationRoutes(found[k]));
    if (!n) Serial.println("subway: no station by that name");
    return;
  }
  int st[SUBWAY_MAX_STATIONS], n = subwayStationsNow(st);
  Serial.printf("subway: %d stations, showing %d\n", n, n ? constrain(subwayShown, 0, n - 1) + 1 : 0);
  xSemaphoreTake(dataLock, portMAX_DELAY);
  for (int i = 0; i < n; i++) {
    const SubwayBoard &b = subwayBoard[i];
    bool have = b.ok && b.station == st[i];
    Serial.printf("subway: %d %s, %s", i + 1, subwayStationName(st[i]), have ? "" : "nothing yet");
    if (have) Serial.printf("%d north, %d south, %ld s old", b.n[0], b.n[1], (long)(time(nullptr) - b.at));
    if (subwayError[i].length()) Serial.printf(", error: %s", subwayError[i].c_str());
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
