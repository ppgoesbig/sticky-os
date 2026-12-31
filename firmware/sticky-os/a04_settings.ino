// Part of sticky-os.ino, split out by the fork to keep files readable: Settings and About, and the list screens they share.
// Arduino joins the sketch's .ino files in name order after sticky-os.ino, so the
// a01_ ... a11_ prefixes keep the original order (and everything declared above).

// ---------------------------------------------------------------- settings and about

// Everything the board knows about itself, as label and value pairs.
static std::vector<std::pair<String, String>> aboutLines() {
  std::vector<std::pair<String, String>> out;
  char v[128], num[16];
  auto add = [&](StrId label, const char *value) { out.push_back({T(label), value}); };
  add(S_ABOUT_VERSION, updVersion());
  add(S_ABOUT_FORK, "ppgoesbig/sticky-os");  // fork: which build this is, at a glance
  snprintf(v, sizeof v, T(S_ABOUT_FIRMWARE_V), __DATE__ " " __TIME__, STICKY_STR(STICKY_COMMIT));
  add(S_ABOUT_FIRMWARE, v);
  add(S_ABOUT_NAME, deviceName().c_str());
  add(S_ABOUT_LANGUAGE, i18nInfo().name);
  snprintf(v, sizeof v, T(S_ABOUT_CHIP_V), ESP.getChipModel(), ESP.getChipRevision(), ESP.getChipCores(), (unsigned long)ESP.getCpuFreqMHz());
  add(S_ABOUT_CHIP, v);
  snprintf(v, sizeof v, T(S_ABOUT_MEMORY_CHIPS_V), (unsigned)(ESP.getFlashChipSize() >> 20), (unsigned)((ESP.getPsramSize() + (1 << 19)) >> 20));
  add(S_ABOUT_MEMORY_CHIPS, v);
  snprintf(v, sizeof v, T(S_ABOUT_FREE_V), (unsigned)(ESP.getFreeHeap() >> 10), (unsigned)(ESP.getMinFreeHeap() >> 10), (unsigned)(ESP.getFreePsram() >> 10));
  add(S_ABOUT_FREE, v);
  add(S_ABOUT_MAC, netMac().c_str());
  if (netUp()) snprintf(v, sizeof v, "%s, %d dBm", netName().c_str(), netSignal());
  else utf8Copy(v, T(S_NOT_CONNECTED_LOWER), sizeof v);
  add(S_ABOUT_WIFI, v);
  add(S_ABOUT_IP, netUp() ? netAddress().c_str() : "-");
  if (telemetryConfigured()) add(S_ABOUT_TELEMETRY, telemetryStatus[0] ? telemetryStatus : T(S_ABOUT_NOT_SENT));
  add(S_ABOUT_BLUETOOTH, T(S_ABOUT_BLUETOOTH_V));
  snprintf(v, sizeof v, T(S_ABOUT_SETTINGS_V), (unsigned)cfg::setCount(), (unsigned)cfg::keyCount(), SETUP_URL_SHORT);
  add(S_ABOUT_SETTINGS, v);
  time_t t = time(nullptr);
  if (timeKnown()) strftime(v, sizeof v, "%Y-%m-%d %H:%M:%S %Z", localtime(&t));
  else utf8Copy(v, T(S_NOT_SET), sizeof v);
  add(S_ABOUT_TIME, v);
  snprintf(v, sizeof v, "%s, %d x %d, %s", panelName, NW, NH, T(rotation & 1 ? S_PORTRAIT_LOWER : S_LANDSCAPE_LOWER));
  add(S_ABOUT_SCREEN, v);
  if (touchOk) snprintf(v, sizeof v, T(S_ABOUT_TOUCH_V), touch.address(),
                        (unsigned long)touchDowns, (unsigned long)touchFails, (unsigned long)touchReads);
  else utf8Copy(v, T(S_NOT_FOUND), sizeof v);
  add(S_ABOUT_TOUCH, v);
  snprintf(num, sizeof num, "%.2f", now.millivolts / 1000.0f);
  decimalFix(num);
  if (now.battery) snprintf(v, sizeof v, T(S_ABOUT_BATTERY_V), now.percent, num, now.milliamps, T(now.usb ? S_USB_POWER : S_ON_BATTERY));
  else utf8Copy(v, T(S_GAUGE_NOT_FOUND), sizeof v);
  add(S_ABOUT_BATTERY, v);
  snprintf(num, sizeof num, "%.1f", now.tempC);
  decimalFix(num);
  if (now.climate) snprintf(v, sizeof v, T(S_ABOUT_CLIMATE_V), num, now.humidity);
  else utf8Copy(v, T(S_SENSOR_NOT_FOUND), sizeof v);
  add(S_ABOUT_CLIMATE, v);
  if (readMotion()) snprintf(v, sizeof v, T(S_ABOUT_MOTION_V), motionMg[0], motionMg[1], motionMg[2]);
  else utf8Copy(v, T(S_SENSOR_NOT_FOUND), sizeof v);
  add(S_ABOUT_MOTION, v);
  if (!photosCardIn()) utf8Copy(v, T(S_NO_CARD), sizeof v);
  else snprintf(v, sizeof v, T(S_CARD_IN), TP(S_PHOTOS_N, photosCount()).c_str());
  add(S_ABOUT_SD, v);
  snprintf(v, sizeof v, T(S_ABOUT_STORAGE_V), TP(S_PHOTOS_N, photoStoreCount()).c_str(), (unsigned)(LittleFS.usedBytes() / 1024), (unsigned)(LittleFS.totalBytes() / 1024));
  add(S_ABOUT_STORAGE, v);
  snprintf(v, sizeof v, T(S_ABOUT_SAVED_V), (int)notesItems().size(), (int)events.size());
  add(S_ABOUT_SAVED, v);
  uint32_t up = millis() / 1000;
  snprintf(v, sizeof v, T(S_ABOUT_RUNNING_V), (unsigned long)(up / 3600), (unsigned long)(up / 60 % 60), (int)esp_reset_reason());
  add(S_ABOUT_RUNNING, v);
  if (restartLine.length()) add(S_ABOUT_LAST_RESTART, restartLine.c_str());  // fork (fork_crash.ino)
  if (crashLine.length()) add(S_ABOUT_LAST_CRASH, crashLine.c_str());  // fork (fork_crash.ino)
  return out;
}

static void dumpAbout() {
  Serial.printf("about: %-14s %s\n", T(S_ABOUT_WEBSITE), SITE_URL);
  Serial.printf("about: %-14s https://%s\n", T(S_ABOUT_SOURCE), SOURCE_URL_SHORT);
  Serial.printf("about: %-14s https://www.%s\n", T(S_ABOUT_VIDEOS), VIDEOS_URL_SHORT);
  for (auto &line : aboutLines()) Serial.printf("about: %-14s %s\n", line.first.c_str(), line.second.c_str());
}


// ---------------------------------------------------------------- list screens: Settings and About

// Fork: Refresh while asleep's choice, as words: "Never", "Every minute", "Every 15 minutes".
static void ambientLabel(char *v, size_t n, int i) {
  if (AMBIENT_MIN[i] == 1) utf8Copy(v, T(S_AMBIENT_MINUTE), n);
  else if (AMBIENT_MIN[i]) snprintf(v, n, T(S_AMBIENT_EVERY), AMBIENT_MIN[i]);
  else utf8Copy(v, T(S_NEVER), n);
}

static void thickLine(int x0, int y0, int x1, int y1, int t, uint16_t colour = INK) {
  for (int k = -t / 2; k <= t / 2; k++)
    for (int j = -t / 2; j <= t / 2; j++) canvas->drawLine(x0 + k, y0 + j, x1 + k, y1 + j, colour);
}

// A circle's line, t px thick inside radius r. Drawn a row at a time, ink
// only (what's inside stays): circles drawn one inside the other leave
// pinholes between them.
static void ring(int cx, int cy, int r, int t) {
  float outer = (r + 0.5f) * (r + 0.5f), inner = (r - t + 0.5f) * (r - t + 0.5f);
  for (int dy = -r; dy <= r; dy++) {
    int xo = (int)sqrtf(max(0.0f, outer - dy * dy));
    if (dy * dy >= inner) {
      canvas->drawFastHLine(cx - xo, cy + dy, 2 * xo + 1, INK);
      continue;
    }
    int xi = (int)sqrtf(inner - dy * dy);
    canvas->drawFastHLine(cx - xo, cy + dy, xo - xi, INK);
    canvas->drawFastHLine(cx + xi + 1, cy + dy, xo - xi, INK);
  }
}

static void appIcon(int a, int cx, int cy, int s);
static void appIconSmall(int a, int cx, int cy, int s);
static bool appShown(int a);
static std::vector<int> homeApps();
static void openApp(int next);

enum SetIcon { SI_ROTATION, SI_TEMPERATURE, SI_SOUND, SI_SLEEP, SI_WIFI, SI_APPS, SI_ABOUT, SI_SETUP, SI_ADD, SI_UPDATE, SI_CHECK, SI_LANGUAGE, SI_CLEAN, SI_KEY_UP, SI_KEY_DOWN, SI_CLOCK12, SI_BATTERY, SI_OK_BUTTON, SI_FILES, SI_DISPLAY, SI_AI, SI_SEARCH };
// A list row's icon: -1 none, 0.. a settings picture (SetIcon), 100 + n app
// n's icon, ICON_SIGNAL + bars * 2 + locked: a network's signal (Settings -> WiFi).
static const int ICON_SIGNAL = 200;
static const int ICON_GAME = 400;  // + GameId: a game's icon

// Fork: where a hint says "press OK" and OK puts the board to sleep instead, it says what to tap.
static StrId okHint(StrId id) {
  if (settings.okPressDo == KA_ACTION) return id;
  return id == S_PRESS_OK_RETRY ? S_TAP_RETRY : id == S_Q_CLOSE ? S_Q_CLOSE_SWIPE : id == S_HOURS_BACK ? S_HOURS_BACK_TAP : id;
}

// Fork (v1.16.1): a button's set up in words (Settings > Buttons): an app's name, or a KeyAction.
static const char *keyActionName(int v) {
  if (v >= 0 && v < APP_COUNT) return appName(v);
  switch (v) {
    case KA_SLEEP: return T(S_KA_SLEEP);
    case KA_ACTION: return T(S_KA_ACTION);
    case KA_HOME: return T(S_KA_HOME);
    case KA_ASK: return T(S_KA_ASK);
    case KA_NOTE: return T(S_KA_NOTE);
    default: return T(S_KEY_NOTHING);
  }
}

static void settingsIcon(int which, int cx, int cy) {  // about 32 x 32
  switch (which) {
    case SI_ROTATION:  // a board and a turning arrow
      canvas->drawRoundRect(cx - 7, cy - 12, 14, 24, 3, INK);
      canvas->drawRoundRect(cx - 6, cy - 11, 12, 22, 2, INK);
      for (int k = 0; k < 2; k++) canvas->drawCircleHelper(cx, cy, 15 - k, 1 | 2, INK);
      canvas->fillTriangle(cx + 10, cy - 13, cx + 18, cy - 8, cx + 10, cy - 3, INK);
      break;
    case SI_TEMPERATURE:  // a thermometer
      canvas->drawRoundRect(cx - 5, cy - 15, 10, 22, 5, INK);
      canvas->drawRoundRect(cx - 4, cy - 14, 8, 20, 4, INK);
      canvas->fillCircle(cx, cy + 9, 7, INK);
      canvas->fillRect(cx - 1, cy - 6, 3, 12, INK);
      break;
    case SI_SOUND:  // a speaker and its waves
      canvas->fillRect(cx - 14, cy - 5, 7, 10, INK);
      canvas->fillTriangle(cx - 8, cy, cx + 1, cy - 11, cx + 1, cy + 11, INK);
      canvas->fillRect(cx - 8, cy - 5, 9, 10, INK);
      for (int k = 0; k < 2; k++) {
        canvas->drawCircleHelper(cx + 2, cy, 7 - k, 2 | 4, INK);
        canvas->drawCircleHelper(cx + 2, cy, 13 - k, 2 | 4, INK);
      }
      break;
    case SI_SLEEP:  // a moon
      canvas->fillCircle(cx, cy, 13, INK);
      canvas->fillCircle(cx + 7, cy - 5, 11, PAPER);
      break;
    case SI_WIFI: wifiIcon(cx - 15, cy - 10, netUp() ? netBars() : 0); break;
    case SI_APPS:  // four little tiles
      for (int i = 0; i < 4; i++) canvas->fillRoundRect(cx - 13 + (i % 2) * 15, cy - 13 + (i / 2) * 15, 11, 11, 3, INK);
      break;
    case SI_ABOUT: appIconSmall(APP_ABOUT, cx, cy, 28); break;
    case SI_SETUP:  // a laptop, for the setup app
      canvas->drawRoundRect(cx - 12, cy - 11, 24, 16, 2, INK);
      canvas->drawRoundRect(cx - 11, cy - 10, 22, 14, 1, INK);
      canvas->fillRoundRect(cx - 16, cy + 7, 32, 4, 2, INK);
      break;
    case SI_ADD:  // a plus
      canvas->fillRect(cx - 12, cy - 2, 24, 4, INK);
      canvas->fillRect(cx - 2, cy - 12, 4, 24, INK);
      break;
    case SI_UPDATE:  // an arrow down into a tray
      canvas->fillRect(cx - 2, cy - 15, 5, 13, INK);
      canvas->fillTriangle(cx - 9, cy - 3, cx + 9, cy - 3, cx, cy + 6, INK);
      canvas->fillRect(cx - 15, cy + 3, 4, 11, INK);
      canvas->fillRect(cx + 11, cy + 3, 4, 11, INK);
      canvas->fillRect(cx - 15, cy + 11, 30, 4, INK);
      break;
    case SI_KEY_UP:    // fork: a button with an arrow up
    case SI_KEY_DOWN: {  // and down
      canvas->drawRoundRect(cx - 12, cy - 12, 24, 24, 6, INK);
      canvas->drawRoundRect(cx - 11, cy - 11, 22, 22, 5, INK);
      int d = which == SI_KEY_UP ? -1 : 1;
      canvas->fillTriangle(cx - 6, cy - 2 * d, cx + 6, cy - 2 * d, cx, cy + 6 * d, INK);
      break;
    }
    case SI_CLEAN:  // fork: a screen with a sweep and two sparkles
      canvas->drawRoundRect(cx - 14, cy - 10, 22, 18, 3, INK);
      canvas->drawRoundRect(cx - 13, cy - 9, 20, 16, 2, INK);
      for (int k = 0; k < 3; k++) canvas->drawLine(cx - 9 + k, cy + 4, cx + 1 + k, cy - 6, INK);
      canvas->drawFastHLine(cx + 9, cy - 12, 7, INK);
      canvas->drawFastVLine(cx + 12, cy - 15, 7, INK);
      canvas->drawFastHLine(cx + 10, cy + 9, 5, INK);
      canvas->drawFastVLine(cx + 12, cy + 7, 5, INK);
      break;
    case SI_CLOCK12:  // fork: a clock face at ten past two
      ring(cx, cy, 14, 2);
      canvas->fillRect(cx - 1, cy - 9, 3, 10, INK);
      for (int k = -1; k <= 1; k++) canvas->drawLine(cx, cy + k, cx + 7, cy - 3 + k, INK);
      break;
    case SI_BATTERY: batteryIcon(cx - 19, cy - 9); break;  // fork
    case SI_OK_BUTTON:  // fork: a round button, pressed
      ring(cx, cy, 14, 2);
      canvas->fillCircle(cx, cy, 7, INK);
      break;
    case SI_FILES:  // fork: a folder, an arrow up out of it
      canvas->fillRoundRect(cx - 15, cy - 13, 13, 6, 2, INK);
      canvas->drawRoundRect(cx - 15, cy - 9, 30, 22, 3, INK);
      canvas->drawRoundRect(cx - 14, cy - 8, 28, 20, 2, INK);
      canvas->fillRect(cx - 1, cy - 1, 3, 10, INK);
      canvas->fillTriangle(cx - 6, cy, cx + 6, cy, cx, cy - 7, INK);
      break;
    case SI_DISPLAY:  // fork: a sun, for the screen's settings
      ring(cx, cy, 7, 2);
      for (int k = 0; k < 8; k++) {
        float a = k * PI / 4;
        thickLine(cx + cosf(a) * 11, cy + sinf(a) * 11, cx + cosf(a) * 15, cy + sinf(a) * 15, 2);
      }
      break;
    case SI_AI: askIcon(cx, cy, 32); break;  // fork: sparkles
    case SI_SEARCH:  // fork: a magnifying glass
      ring(cx - 3, cy - 3, 9, 3);
      thickLine(cx + 4, cy + 4, cx + 12, cy + 12, 4);
      break;
    case SI_LANGUAGE:  // a globe: a circle, its equator and a meridian
      ring(cx, cy, 14, 2);
      canvas->drawFastHLine(cx - 13, cy, 27, INK);
      canvas->drawFastHLine(cx - 11, cy - 7, 23, INK);
      canvas->drawFastHLine(cx - 11, cy + 7, 23, INK);
      for (int k = 0; k < 2; k++) canvas->drawEllipse(cx, cy, 6 - k, 13, INK);
      canvas->drawFastVLine(cx, cy - 13, 27, INK);
      break;
    case SI_CHECK:  // a circle of arrow: look again
      for (int k = 0; k < 3; k++) {
        canvas->drawCircleHelper(cx, cy, 12 - k, 1 | 2 | 4, INK);  // three quarters, open at the bottom left
      }
      canvas->fillTriangle(cx - 17, cy - 1, cx - 5, cy - 1, cx - 11, cy + 7, INK);
      break;
  }
}

// A network's signal for the WiFi lists: the bars, and a lock when it needs a password.
static void signalIcon(int cx, int cy, int bars, bool locked) {
  wifiIcon(cx - 22, cy - 12, bars);
  if (locked) {
    canvas->fillRoundRect(cx + 12, cy + 1, 12, 10, 2, INK);
    canvas->drawRoundRect(cx + 14, cy - 5, 8, 10, 4, INK);
    canvas->drawRoundRect(cx + 15, cy - 4, 6, 8, 3, INK);
  }
}

static void switchMark(int right, int cy, bool on) {  // 56 x 30, its right edge at `right`
  int x = right - 56, y = cy - 15;
  if (on) {
    canvas->fillRoundRect(x, y, 56, 30, 15, INK);
    canvas->fillCircle(x + 41, cy, 11, PAPER);
  } else {
    canvas->drawRoundRect(x, y, 56, 30, 15, INK);
    canvas->drawRoundRect(x + 1, y + 1, 54, 28, 14, INK);
    canvas->fillCircle(x + 15, cy, 9, INK);
  }
}

static void radioMark(int right, int cy, bool on) {
  ring(right - 14, cy, 14, 3);
  if (on) canvas->fillCircle(right - 14, cy, 7, INK);
}

static void chevron(int right, int cy) {
  thickLine(right - 12, cy - 9, right - 3, cy, 3);
  thickLine(right - 3, cy, right - 12, cy + 9, 3);
}

static const int LIST_LEFT = 24, LIST_TEXT = 82, LIST_LINE = 30;

static int listTextX(const ListRow &r) { return r.icon >= 0 ? LIST_TEXT : LIST_LEFT; }
static int listTextW(const ListRow &r) {
  bool control = r.kind == ROW_SWITCH || r.kind == ROW_RADIO || r.kind == ROW_LINK;
  return W - listTextX(r) - (control ? 90 : 28);
}

static bool relnotesHave();  // fork, fork_relnotes.ino: this and the next
static int relnoteHeight(const ListRow &r);
static int listRowHeight(const ListRow &r) {
  if (r.kind == ROW_BRAND) return H - 34 - (BODY_Y + 6) - (relnotesHave() ? 56 : 0);  // the whole page (listPages()), but fork: What's new's row
  if (r.kind == ROW_NOTE || r.kind == ROW_FOLD) return relnoteHeight(r);  // fork
  if (r.kind == ROW_GRAPH) return TALL ? 290 : 230;  // fork
  if (r.kind == ROW_HEADER) return 44;
  if (r.kind == ROW_BACK) return 58;
  int lines = r.summary.length() ? wrapped(r.kind == ROW_INFO ? &FreeSansBold12pt7b : &FreeSans12pt7b, r.summary, listTextW(r)).size() : 0;
  return 22 + LIST_LINE * ((r.title.length() ? 1 : 0) + lines) - (lines ? 4 : 0) + 4;  // no title: the summary alone
}

// Splits the rows into pages that fit under the status bar; a heading never ends a page.
static std::vector<int> listPages(const std::vector<ListRow> &rows) {
  std::vector<int> starts = {0};
  int y = BODY_Y + 6, bottom = H - 34;
  for (int i = 0; i < (int)rows.size(); i++) {
    int h = listRowHeight(rows[i]);
    if (rows[i].kind == ROW_HEADER && i + 1 < (int)rows.size()) h += listRowHeight(rows[i + 1]);
    if (rows[i].kind == ROW_FOLD && rows[i].on && i + 1 < (int)rows.size()) h += listRowHeight(rows[i + 1]);  // fork: nor an open release
    if (y + h > bottom && i > starts.back()) {
      starts.push_back(i);
      y = BODY_Y + 6;
    }
    y += listRowHeight(rows[i]);
  }
  return starts;
}

static void drawAboutHome(int top, int h);
static void relnoteDraw(const ListRow &r, int y);  // fork, fork_relnotes.ino

static std::vector<ListRow> listShown;     // the rows of the page on screen, for taps
static std::vector<std::pair<int, int>> listHit;  // their top and bottom on screen

static void drawList(const std::vector<ListRow> &rows) {
  auto pages = listPages(rows);
  listPage = constrain(listPage, 0, (int)pages.size() - 1);
  int first = pages[listPage], last = listPage + 1 < (int)pages.size() ? pages[listPage + 1] : rows.size();
  listShown.clear();
  listHit.clear();
  int y = BODY_Y + 6;
  for (int i = first; i < last; i++) {
    const ListRow &r = rows[i];
    int h = listRowHeight(r), x = listTextX(r), right = W - 28;
    listShown.push_back(r);
    listHit.push_back({y, y + h});
    if (r.kind == ROW_HEADER) {
      if (i > first) canvas->drawFastHLine(LIST_LEFT, y + 4, W - 2 * LIST_LEFT, INK);
      text(LIST_LEFT, y + 34, &FreeSans9pt7b, r.title.c_str());  // printed twice: bolder
      text(LIST_LEFT + 1, y + 34, &FreeSans9pt7b, r.title.c_str());
    } else if (r.kind == ROW_BRAND) {
      drawAboutHome(y, h);
    } else if (r.kind == ROW_GRAPH) {  // fork
      batteryGraph(y, h);
    } else if (r.kind == ROW_NOTE || r.kind == ROW_FOLD) {  // fork
      relnoteDraw(r, y);
    } else if (r.kind == ROW_BACK) {
      thickLine(LIST_LEFT + 12, y + 20, LIST_LEFT + 2, y + 30, 3);
      thickLine(LIST_LEFT + 2, y + 30, LIST_LEFT + 12, y + 40, 3);
      text(LIST_LEFT + 30, y + 38, &FreeSansBold18pt7b, fitted(&FreeSansBold18pt7b, r.title, W - 90).c_str());
      canvas->drawFastHLine(LIST_LEFT, y + h - 2, W - 2 * LIST_LEFT, INK);
      canvas->drawFastHLine(LIST_LEFT, y + h - 1, W - 2 * LIST_LEFT, INK);
    } else {
      bool info = r.kind == ROW_INFO;
      int cy = y + h / 2;
      if (r.icon >= ICON_GAME) gameIcon(r.icon - ICON_GAME, LIST_LEFT + 22, cy, 34);
      else if (r.icon >= ICON_SIGNAL) signalIcon(LIST_LEFT + 22, cy, (r.icon - ICON_SIGNAL) / 2, (r.icon - ICON_SIGNAL) & 1);
      else if (r.icon >= 100) appIconSmall(r.icon - 100, LIST_LEFT + 22, cy, 34);
      else if (r.icon >= 0) settingsIcon(r.icon, LIST_LEFT + 22, cy);
      const GFXfont *titleFont = info ? &FreeSans12pt7b : &FreeSansBold12pt7b;
      int titleY = r.summary.length() ? y + 30 : cy + 8;  // alone, the title sits level with its switch or circle
      text(x, titleY, titleFont, fitted(titleFont, r.title, listTextW(r)).c_str());
      int ly = r.title.length() ? y + 30 + LIST_LINE - 2 : y + 30;
      if (r.summary.length())
        for (auto &line : wrapped(info ? &FreeSansBold12pt7b : &FreeSans12pt7b, r.summary, listTextW(r))) {
          text(x, ly, info ? &FreeSansBold12pt7b : &FreeSans12pt7b, line.c_str());
          ly += LIST_LINE;
        }
      if (r.kind == ROW_SWITCH) switchMark(right, cy, r.on);
      else if (r.kind == ROW_RADIO) radioMark(right, cy, r.on);
      else if (r.kind == ROW_LINK) chevron(right, cy);
      bool nextIsHeader = i + 1 < last && rows[i + 1].kind == ROW_HEADER;
      if (i + 1 < last && !nextIsHeader) canvas->drawFastHLine(x, y + h - 1, W - x - LIST_LEFT, INK);
    }
    y += h;
  }

  if (pages.size() > 1) {  // where this page is: a scroll bar, and "2 / 3" at the foot
    int top = BODY_Y + 8, len = H - 34 - top, n = pages.size();
    canvas->drawRoundRect(W - 10, top, 6, len, 3, INK);
    canvas->fillRoundRect(W - 10, top + len * listPage / n, 6, len / n, 3, INK);
    char where[80];
    snprintf(where, sizeof where, "%d / %d   %s", listPage + 1, n, T(listPage + 1 < n ? S_LIST_MORE : S_LIST_BACK));
    textCentre(W / 2, H - 10, &FreeSans9pt7b, where);
  }
}

// ---- Fork: Settings as inset groups: the main page and its sections. The
// rows between ROW_HEADERs are a group, drawn in a rounded box, one line a row
// (title and summary); in landscape the groups go in two columns, a row of
// groups at a time. A ROW_BACK first is the page's title. Long lists of
// choices (languages, apps, networks) stay drawList's.

struct InsetPos {
  int x, y, w, h, page;
};
static int insetLayout(const std::vector<ListRow> &rows, std::vector<InsetPos> &pos);
static const int INSET_ROW = 60, INSET_GAP = 14, INSET_M = 22;
static std::vector<std::pair<int, int>> insetHitX;  // the shown rows' left and right on screen

// Where each row goes; the number of pages.
static int insetLayout(const std::vector<ListRow> &rows, std::vector<InsetPos> &pos) {
  pos.assign(rows.size(), InsetPos{0, 0, 0, 0, -1});
  int cols = TALL ? 1 : 2, colW = (W - 2 * INSET_M - (cols - 1) * INSET_GAP) / cols;
  int top = BODY_Y + 10, bottom = H - (TALL ? 12 : 8), page = 0;
  size_t i = 0;
  if (!rows.empty() && rows[0].kind == ROW_BACK) {
    pos[0] = {0, BODY_Y + 6, W, 58, 0};
    top = BODY_Y + 6 + 58 + 8;
    i = 1;
  }
  std::vector<std::pair<size_t, size_t>> groups;  // [first, end)
  while (i < rows.size()) {
    if (rows[i].kind == ROW_HEADER) {
      i++;
      continue;
    }
    size_t first = i;
    while (i < rows.size() && rows[i].kind != ROW_HEADER) i++;
    groups.push_back({first, i});
  }
  int y = top;
  for (size_t g = 0; g < groups.size(); g += cols) {
    int tallest = 0;
    for (int c = 0; c < cols && g + c < groups.size(); c++)
      tallest = max(tallest, (int)(groups[g + c].second - groups[g + c].first) * INSET_ROW);
    if (y + tallest > bottom && y > top) {
      page++;
      y = top;
    }
    for (int c = 0; c < cols && g + c < groups.size(); c++) {
      int x = INSET_M + c * (colW + INSET_GAP), ry = y;
      for (size_t r = groups[g + c].first; r < groups[g + c].second; r++, ry += INSET_ROW) pos[r] = {x, ry, colW, INSET_ROW, page};
    }
    y += tallest + INSET_GAP;
  }
  return page + 1;
}

static void drawInset(const std::vector<ListRow> &rows) {
  std::vector<InsetPos> pos;
  int pages = insetLayout(rows, pos);
  listPage = constrain(listPage, 0, pages - 1);
  listShown.clear();
  listHit.clear();
  insetHitX.clear();
  for (size_t i = 0; i < rows.size(); i++) {
    const ListRow &r = rows[i];
    const InsetPos &p = pos[i];
    if (r.kind == ROW_HEADER || p.page < 0) continue;
    if (r.kind == ROW_BACK) {  // the title, on every page
      listShown.push_back(r);
      listHit.push_back({p.y, p.y + p.h});
      insetHitX.push_back({0, W});
      thickLine(LIST_LEFT + 12, p.y + 20, LIST_LEFT + 2, p.y + 30, 3);
      thickLine(LIST_LEFT + 2, p.y + 30, LIST_LEFT + 12, p.y + 40, 3);
      text(LIST_LEFT + 30, p.y + 40, &FreeSansBold18pt7b, fitted(&FreeSansBold18pt7b, r.title, W - 90).c_str());
      continue;
    }
    if (p.page != listPage) continue;
    listShown.push_back(r);
    listHit.push_back({p.y, p.y + p.h});
    insetHitX.push_back({p.x, p.x + p.w});
    bool first = i == 0 || rows[i - 1].kind == ROW_HEADER || rows[i - 1].kind == ROW_BACK;
    bool last = i + 1 == rows.size() || rows[i + 1].kind == ROW_HEADER;
    if (first) {  // the group's box
      size_t end = i;
      while (end < rows.size() && rows[end].kind != ROW_HEADER) end++;
      int h = (end - i) * INSET_ROW;
      canvas->drawRoundRect(p.x, p.y, p.w, h, 14, INK);
      canvas->drawRoundRect(p.x + 1, p.y + 1, p.w - 2, h - 2, 13, INK);
    }
    if (!last) canvas->drawFastHLine(p.x + 2, p.y + p.h - 1, p.w - 4, INK);
    int cy = p.y + p.h / 2, right = p.x + p.w - 14, ix = p.x + 30;
    if (r.icon >= ICON_GAME) gameIcon(r.icon - ICON_GAME, ix, cy, 30);
    else if (r.icon >= ICON_SIGNAL) signalIcon(ix, cy, (r.icon - ICON_SIGNAL) / 2, (r.icon - ICON_SIGNAL) & 1);
    else if (r.icon >= 100) appIconSmall(r.icon - 100, ix, cy, 30);
    else if (r.icon >= 0) settingsIcon(r.icon, ix, cy);
    int tx = r.icon >= 0 ? p.x + 58 : p.x + 18;
    int control = r.kind == ROW_SWITCH ? 56 : r.kind == ROW_RADIO ? 28 : r.kind == ROW_LINK ? 12 : 0;
    int tw = right - control - 12 - tx;
    if (r.kind == ROW_SWITCH) switchMark(right, cy, r.on);
    else if (r.kind == ROW_RADIO) radioMark(right, cy, r.on);
    else if (r.kind == ROW_LINK) chevron(right, cy);
    if (r.summary.length()) {
      text(tx, p.y + 27, &FreeSansBold12pt7b, fitted(&FreeSansBold12pt7b, r.title, tw).c_str());
      text(tx, p.y + 49, &FreeSans9pt7b, fitted(&FreeSans9pt7b, r.summary, tw).c_str());
    } else {
      text(tx, cy + 8, &FreeSansBold12pt7b, fitted(&FreeSansBold12pt7b, r.title, tw).c_str());
    }
  }
  if (pages > 1) {
    char where[80];
    snprintf(where, sizeof where, "%d / %d   %s", listPage + 1, pages, T(listPage + 1 < pages ? S_LIST_MORE : S_LIST_BACK));
    textCentre(W / 2, H - 4, &FreeSans9pt7b, where);
  }
}

static int insetRowAt(int x, int y) {  // which shown row is at x, y, -1: none
  for (int i = 0; i < (int)listHit.size() && i < (int)insetHitX.size(); i++)
    if (y >= listHit[i].first && y < listHit[i].second && x >= insetHitX[i].first && x < insetHitX[i].second) return i;
  return -1;
}

static int insetPageCount(const std::vector<ListRow> &rows) {
  std::vector<InsetPos> pos;
  return insetLayout(rows, pos);
}

// The pages drawn as inset groups.
static bool settingsInset() {
  return settingsPage == SP_MAIN || settingsPage == SP_DISPLAY || settingsPage == SP_POWER || settingsPage == SP_BUTTONS || settingsPage == SP_AI;
}

// A page's way back: an option goes back to its section, a section to the main page.
static int settingsParent(int page) {
  switch (page) {
    case SP_WIFI_SCAN:
    case SP_WIFI_NET: return SP_WIFI;
    case SP_LANGUAGE:
    case SP_ROTATION:
    case SP_TEMPERATURE:
    case SP_SCROLL:
    case SP_TIMEZONE:
    case SP_CLEAN: return SP_DISPLAY;
    case SP_SLEEP:
    case SP_SLEEP_FACE:
    case SP_AMBIENT: return SP_POWER;
    case SP_OK_MODE:
    case SP_OK_HOLD:
    case SP_KEY_UP:
    case SP_KEY_DOWN: return SP_BUTTONS;
    default: return SP_MAIN;
  }
}

static int listRowAt(int y) {  // which shown row is at y, -1: none
  for (int i = 0; i < (int)listHit.size(); i++)
    if (y >= listHit[i].first && y < listHit[i].second) return i;
  return -1;
}

static std::vector<ListRow> settingsRows();
static std::vector<ListRow> aboutRows();
static std::vector<ListRow> askListRows();  // fork, ask.ino

// The rows of the list app on screen.
static std::vector<ListRow> listRows() { return app == APP_SETTINGS ? settingsRows() : app == APP_ASK ? askListRows() : aboutRows(); }

// A page on or back; `wrap`: past the last page comes the first (OK does that).
static void listScroll(int by, bool wrap = false) {
  int pages = app == APP_SETTINGS && settingsInset() ? insetPageCount(settingsRows()) : (int)listPages(listRows()).size();  // fork
  int before = listPage;
  listPage += by;
  if (wrap) listPage = (listPage % pages + pages) % pages;
  else listPage = constrain(listPage, 0, pages - 1);
  if (listPage != before) render(false);
}

// ---- Settings

static void startSetupMode();
static void wifiStartJoin(const String &ssid, const String &pass, bool saved);
static void batteryRows(std::vector<ListRow> &rows);  // fork, fork_battery.ino
static void zoneRows(std::vector<ListRow> &rows);  // fork, fork_timezone.ino: this and the next five
static String zoneName();
static void zonePick(int i);
static void zoneTake();
static void zoneCheckNow();
static void zoneAutoToggle();

static std::vector<ListRow> settingsRows() {
  std::vector<ListRow> rows;
  char v[160];
  auto add = [&](int kind, int id, int icon, String title, String summary, bool on = false) {
    rows.push_back({kind, id, icon, title, summary, on});
  };
  switch (settingsPage) {
    case SP_LANGUAGE:
      add(ROW_BACK, -1, -1, T(S_SET_LANGUAGE), "");
      add(ROW_INFO, -1, -1, "", T(S_SET_LANGUAGE_HINT));
      for (int l = 0; l < LANG_COUNT; l++)
        add(ROW_RADIO, l, -1, LANGS[l].name, "", i18nLang() == l);  // each by its own name
      return rows;
    case SP_ROTATION:
      add(ROW_BACK, -1, -1, T(S_SET_ROTATION), "");
      for (int t = 0; t < TURN_COUNT; t++)
        add(ROW_RADIO, t, -1, T(TURN_LABELS[t]), t == TURN_AUTO ? T(S_SET_ROTATION_AUTO_HINT) : "", settings.turn == t);
      return rows;
    case SP_TEMPERATURE:
      add(ROW_BACK, -1, -1, T(S_SET_TEMPERATURE), "");
      add(ROW_RADIO, 0, -1, T(S_CELSIUS), "", !settings.fahrenheit);
      add(ROW_RADIO, 1, -1, T(S_FAHRENHEIT), "", settings.fahrenheit);
      return rows;
    case SP_TIMEZONE:  // fork
      zoneRows(rows);
      return rows;
    case SP_SLEEP:
      add(ROW_BACK, -1, -1, T(S_SET_SLEEP), "");
      for (int i = 0; i < SLEEP_CHOICES; i++) {
        if (SLEEP_MINUTES[i]) snprintf(v, sizeof v, T(S_AFTER_MINUTES), SLEEP_MINUTES[i]);
        else utf8Copy(v, T(S_NEVER), sizeof v);
        add(ROW_RADIO, i, -1, v, i ? T(S_SET_SLEEP_HINT) : "", settings.sleepChoice == i);
      }
      return rows;
    case SP_CLEAN:
      add(ROW_BACK, -1, -1, T(S_SET_CLEAN), "");
      for (int i = 0; i < 3; i++) add(ROW_RADIO, i, -1, T(CLEAN_LABELS[i]), i == 0 ? T(S_CLEAN_OFTEN_HINT) : i == 2 ? T(S_CLEAN_RARELY_HINT) : "", settings.cleanChoice == i);
      return rows;
    case SP_SCROLL:  // fork: home's sensitivity
      add(ROW_BACK, -1, -1, T(S_SET_SCROLL), "");
      for (int i = 0; i < homescroll::SENSITIVITIES; i++)
        add(ROW_RADIO, i, -1, T(SCROLL_LABELS[i]), i == 0 ? T(S_SCROLL_GENTLE_HINT) : i == 1 ? T(S_SCROLL_NORMAL_HINT) : T(S_SCROLL_FAST_HINT), settings.scrollChoice == i);
      return rows;
    case SP_SLEEP_FACE:
      add(ROW_BACK, -1, -1, T(S_SET_SLEEP_FACE), "");
      add(ROW_RADIO, 0, -1, T(S_SLEEP_FACE_AS_IT_WAS), "", settings.sleepFace == 0);
      add(ROW_RADIO, 1, -1, T(S_SLEEP_FACE_CLOCK), T(S_SLEEP_FACE_CLOCK_HINT), settings.sleepFace == 1);
      return rows;
    case SP_AMBIENT:
      add(ROW_BACK, -1, -1, T(S_SET_AMBIENT), "");
      for (int i = 0; i < AMBIENT_CHOICES; i++) {
        ambientLabel(v, sizeof v, i);
        add(ROW_RADIO, i, -1, v, AMBIENT_MIN[i] == 1 ? T(S_AMBIENT_NIGHT_HINT) : i ? T(S_AMBIENT_HINT) : "", settings.ambientChoice == i);
      }
      return rows;
    case SP_OK_MODE:  // fork: what a press of OK does
    case SP_OK_HOLD:  // fork (v1.16.1): and holding it
    case SP_KEY_UP:
    case SP_KEY_DOWN: {
      bool okPage = settingsPage == SP_OK_MODE || settingsPage == SP_OK_HOLD;
      int now = settingsPage == SP_OK_MODE ? settings.okPressDo : settingsPage == SP_OK_HOLD ? settings.okHoldDo
              : settingsPage == SP_KEY_UP ? settings.upApp : settings.downApp;
      if (now < 0) now = KEY_NONE;
      add(ROW_BACK, -1, -1, T(settingsPage == SP_OK_MODE ? S_SET_OK_PRESS : settingsPage == SP_OK_HOLD ? S_SET_OK_HOLD
                              : settingsPage == SP_KEY_UP ? S_SET_KEY_UP : S_SET_KEY_DOWN), "");
      auto choice = [&](int v, StrId hint) { add(ROW_RADIO, v, -1, keyActionName(v), hint == S_COUNT ? "" : T(hint), now == v); };
      if (settingsPage == SP_OK_MODE) choice(KA_SLEEP, S_OK_SLEEP_ASK_HINT), choice(KA_ACTION, S_KA_ACTION_HINT);
      if (settingsPage == SP_OK_HOLD) choice(KA_ASK, S_KA_ASK_HINT), choice(KA_NOTE, S_KA_NOTE_HINT);
      if (!okPage) choice(KA_SLEEP, S_COUNT);
      if (settingsPage == SP_OK_HOLD) choice(KA_SLEEP, S_COUNT);
      choice(KA_HOME, S_COUNT);
      choice(KEY_NONE, S_COUNT);
      add(ROW_HEADER, -1, -1, T(S_KA_OPEN), "");
      for (int k = 0; k < APP_COUNT; k++)
        if (APP_ORDER[k] != APP_CLOCK)  // fork: no Clock app
          add(ROW_RADIO, APP_ORDER[k], 100 + APP_ORDER[k], appName(APP_ORDER[k]), "", now == APP_ORDER[k]);
      return rows;
    }
    case SP_APPS:
      add(ROW_BACK, -1, -1, T(S_SET_HOME_APPS), "");
      for (int a : APP_ORDER)
        if (a != APP_CLOCK)  // fork: no Clock app
        add(ROW_SWITCH, a, 100 + a, appName(a), T(a == APP_SETTINGS ? S_ALWAYS_SHOWN : appShown(a) ? S_SHOWN : S_HIDDEN), appShown(a));
      add(ROW_HEADER, -1, -1, T(S_SET_GAMES_FOLDER), "");
      for (int g = 0; g < GAME_COUNT; g++)
        add(ROW_SWITCH, 1000 + g, ICON_GAME + g, gameName(g), T(gameShown(g) ? S_SHOWN : S_HIDDEN), gameShown(g));
      add(ROW_HEADER, -1, -1, "", "");  // fork: from the old main page
      add(ROW_SWITCH, 104, 100 + APP_QUOTE, T(S_QUOTES_ONLINE), T(cfg::flag("quotes.online") ? S_QUOTES_ON : S_QUOTES_OFF), cfg::flag("quotes.online"));
      return rows;
    case SP_WIFI: {
      // The saved networks, in the order they're tried, the one in use
      // marked; then adding one from a scan.
      std::vector<WifiCred> nets = cfg::wifiNetworks();
      String status, current = netName();
      bool failed;
      xSemaphoreTake(dataLock, portMAX_DELAY);
      status = wifiStatus, failed = wifiJoinFailed;
      xSemaphoreGive(dataLock);
      add(ROW_BACK, -1, -1, T(S_SET_WIFI), "");
      if (status.length()) add(ROW_INFO, -1, -1, T(failed ? S_DIDNT_CONNECT : S_DONE), status);
      add(ROW_HEADER, -1, -1, T(S_SET_SAVED_NETWORKS), "");
      if (nets.empty()) add(ROW_INFO, -1, -1, T(S_NONE_YET), T(S_SET_ADD_BELOW));
      for (size_t i = 0; i < nets.size(); i++) {
        bool on = current.length() && nets[i].ssid == current;
        if (on) snprintf(v, sizeof v, T(S_CONNECTED_DBM), netSignal());
        else utf8Copy(v, T(nets[i].pass.length() ? S_SAVED : S_SAVED_OPEN), sizeof v);
        add(ROW_LINK, 200 + i, ICON_SIGNAL + (on ? netBars() : 0) * 2 + (nets[i].pass.length() > 0), nets[i].ssid, v);
      }
      add(ROW_HEADER, -1, -1, "", "");
      bool full = nets.size() >= (size_t)cfg::MAX_WIFI;
      add(ROW_LINK, 300, SI_ADD, T(S_ADD_NETWORK), T(full ? S_NETWORKS_FULL : S_SCAN_NEARBY));
      add(ROW_LINK, 301, SI_WIFI, T(S_CONNECT_AGAIN), T(S_CONNECT_AGAIN_HINT));
      return rows;
    }
    case SP_WIFI_SCAN: {
      add(ROW_BACK, -1, -1, T(S_ADD_NETWORK), "");
      if (!wifiScanned) {
        add(ROW_INFO, -1, -1, T(S_SCANNING), T(S_LOOKING));
        return rows;
      }
      std::vector<NetSeen> seen;
      String status;
      xSemaphoreTake(dataLock, portMAX_DELAY);
      seen = wifiSeen, status = wifiStatus;
      xSemaphoreGive(dataLock);
      std::vector<WifiCred> nets = cfg::wifiNetworks();
      if (seen.empty()) add(ROW_INFO, -1, -1, T(S_NO_NETWORKS), status.length() ? status : String(T(S_MOVE_CLOSER)));
      for (size_t i = 0; i < seen.size(); i++) {
        bool saved = false;
        for (const WifiCred &n : nets) saved |= n.ssid == seen[i].ssid;
        snprintf(v, sizeof v, "%s, %d dBm", T(saved ? (seen[i].secure ? S_SAVED_SECURED : S_SAVED_OPEN_SHORT) : seen[i].secure ? S_SECURED : S_OPEN), seen[i].rssi);
        add(ROW_LINK, 400 + i, ICON_SIGNAL + rssiBars(seen[i].rssi) * 2 + seen[i].secure, seen[i].ssid, v);
      }
      add(ROW_HEADER, -1, -1, "", "");
      add(ROW_LINK, 302, SI_WIFI, T(S_SCAN_AGAIN), "");
      return rows;
    }
    case SP_WIFI_NET: {
      std::vector<WifiCred> nets = cfg::wifiNetworks();
      if (wifiNetOpen < 0 || wifiNetOpen >= (int)nets.size()) {
        add(ROW_BACK, -1, -1, T(S_SET_WIFI), "");
        add(ROW_INFO, -1, -1, T(S_GONE), T(S_NOT_SAVED_ANY_MORE));
        return rows;
      }
      const WifiCred &n = nets[wifiNetOpen];
      bool on = netName() == n.ssid;
      add(ROW_BACK, -1, -1, n.ssid, "");
      if (on) snprintf(v, sizeof v, T(S_CONNECTED_IP), netAddress().c_str(), netSignal());
      else utf8Copy(v, T(S_SAVED_NOT_IN_USE), sizeof v);
      add(ROW_INFO, -1, -1, T(S_STATUS), v);
      snprintf(v, sizeof v, T(S_ORDER_V), wifiNetOpen + 1, (int)nets.size());
      add(ROW_INFO, -1, -1, T(S_ORDER), v);
      add(ROW_INFO, -1, -1, T(S_SECURITY), T(n.pass.length() ? S_PASSWORD_SAVED : S_OPEN_NO_PASSWORD));
      add(ROW_HEADER, -1, -1, "", "");
      add(ROW_LINK, 500, SI_WIFI, T(S_CONNECT_NOW), T(on ? S_CONNECTED_REJOIN : S_JOIN_NOW));
      add(ROW_LINK, 501, -1, T(wifiForgetArmed ? S_FORGET_ARMED : S_FORGET),
          T(wifiForgetArmed ? S_FORGET_KEEP : S_FORGET_HINT));
      return rows;
    }
    case SP_DISPLAY:  // fork: the sections of the main page
      add(ROW_BACK, -1, -1, T(S_SET_DISPLAY_PAGE), "");
      add(ROW_LINK, SP_LANGUAGE, SI_LANGUAGE, T(S_SET_LANGUAGE), i18nInfo().name);
      if (settings.turn == TURN_AUTO) snprintf(v, sizeof v, T(S_AUTO_NOW), T(rotation & 1 ? S_PORTRAIT_LOWER : S_LANDSCAPE_LOWER));
      else utf8Copy(v, T(TURN_LABELS[settings.turn]), sizeof v);
      add(ROW_LINK, SP_ROTATION, SI_ROTATION, T(S_SET_ROTATION), v);
      add(ROW_LINK, SP_TEMPERATURE, SI_TEMPERATURE, T(S_SET_TEMPERATURE), T(settings.fahrenheit ? S_FAHRENHEIT : S_CELSIUS));
      add(ROW_LINK, SP_TIMEZONE, SI_CLOCK12, T(S_SET_TIMEZONE), zoneName());
      add(ROW_HEADER, -1, -1, "", "");
      add(ROW_LINK, SP_CLEAN, SI_CLEAN, T(S_SET_CLEAN), T(CLEAN_LABELS[settings.cleanChoice]));
      add(ROW_LINK, SP_SCROLL, SI_KEY_DOWN, T(S_SET_SCROLL), T(SCROLL_LABELS[settings.scrollChoice]));
      add(ROW_SWITCH, 106, SI_CLOCK12, T(S_SET_CLOCK12), T(settings.clock12 ? S_CLOCK12_ON : S_CLOCK12_OFF), settings.clock12);
      add(ROW_SWITCH, 107, SI_BATTERY, T(S_SET_BATTERY_PCT), T(settings.batteryPct ? S_SHOWN : S_HIDDEN), settings.batteryPct);
      return rows;
    case SP_POWER:
      add(ROW_BACK, -1, -1, T(S_SET_POWER), "");
      if (SLEEP_MINUTES[settings.sleepChoice]) snprintf(v, sizeof v, T(S_SLEEP_AFTER), SLEEP_MINUTES[settings.sleepChoice]);
      else utf8Copy(v, T(S_NEVER), sizeof v);
      add(ROW_LINK, SP_SLEEP, SI_SLEEP, T(S_SET_SLEEP), v);
      add(ROW_LINK, SP_SLEEP_FACE, SI_CLOCK12, T(S_SET_SLEEP_FACE), T(settings.sleepFace ? S_SLEEP_FACE_CLOCK : S_SLEEP_FACE_AS_IT_WAS));
      if (settings.sleepFace) {
        ambientLabel(v, sizeof v, settings.ambientChoice);
        add(ROW_LINK, SP_AMBIENT, SI_CLEAN, T(S_SET_AMBIENT), v);
      }
      return rows;
    case SP_BUTTONS:
      add(ROW_BACK, -1, -1, T(S_SET_BUTTONS), "");
      add(ROW_LINK, SP_OK_MODE, SI_OK_BUTTON, T(S_SET_OK_PRESS), keyActionName(settings.okPressDo));
      add(ROW_LINK, SP_OK_HOLD, SI_OK_BUTTON, T(S_SET_OK_HOLD), keyActionName(settings.okHoldDo));
      add(ROW_LINK, SP_KEY_UP, SI_KEY_UP, T(S_SET_KEY_UP), keyActionName(settings.upApp));
      add(ROW_LINK, SP_KEY_DOWN, SI_KEY_DOWN, T(S_SET_KEY_DOWN), keyActionName(settings.downApp));
      add(ROW_HEADER, -1, -1, "", "");
      add(ROW_SWITCH, 100, SI_SOUND, T(S_BUTTON_SOUNDS), T(settings.mute ? S_SOUND_MUTED : settings.sound ? S_SOUND_ON : S_SOUND_OFF), settings.sound);
      return rows;
    case SP_AI:
      add(ROW_BACK, -1, -1, T(S_SET_AI), "");
      add(ROW_LINK, 109, SI_AI, T(S_SET_ASK_MODEL), askModelSummary());
      if (askRouter()) add(ROW_SWITCH, 108, SI_SEARCH, T(S_ASK_WEB), T(S_ASK_WEB_HINT), askWebSwitch());
      add(ROW_HEADER, -1, -1, "", "");
      add(ROW_SWITCH, 105, 100 + APP_GAMES, T(S_GAMES_AI), T(cfg::flag("games.ai") ? S_GAMES_AI_ON : S_GAMES_AI_OFF), cfg::flag("games.ai"));
      return rows;
    case SP_FILES:  // fork: drawFiles() draws the rest
      add(ROW_BACK, -1, -1, T(S_SET_FILES), "");
      return rows;
    case SP_BATTERY:  // fork: the graph, then the numbers
      add(ROW_BACK, -1, -1, T(S_SET_BATTERY), "");
      add(ROW_GRAPH, -1, -1, "", "");
      batteryRows(rows);
      return rows;
    case SP_UPDATE: {
      // This version, what the last check said and when, the newest
      // release to install with its notes, Check now, and the auto switch.
      UpdInfo u = updInfo();
      bool checking = updCheckAsk || u.state == UPD_CHECKING;
      add(ROW_BACK, -1, -1, T(S_SET_UPDATE), "");
      add(ROW_INFO, -1, -1, T(S_THIS_VERSION), updVersion());
      add(ROW_INFO, -1, -1, T(u.failed && !checking ? S_DIDNT_WORK : S_STATUS), checking ? String(T(S_CHECKING)) : u.status);
      if (u.checkedAt) {
        tStrftime(v, sizeof v, T(S_FMT_CHECKED), localtime(&u.checkedAt));
      } else if (u.checkedMs) {
        uint32_t ago = (millis() - u.checkedMs) / 60000;
        if (ago) snprintf(v, sizeof v, T(S_MIN_AGO), (unsigned long)ago);
        else utf8Copy(v, T(S_JUST_NOW), sizeof v);
      } else {
        utf8Copy(v, T(S_NOT_YET_CHECKED), sizeof v);
      }
      add(ROW_INFO, -1, -1, T(S_LAST_CHECKED), v);
      if (updNote.length()) add(ROW_INFO, -1, -1, T(S_NOT_NOW), updNote);
      if (u.available && !checking) add(ROW_LINK, 600, SI_UPDATE, TF(S_INSTALL, u.latest.c_str()), u.notes.length() ? u.notes : String(T(S_NO_NOTES)));
      add(ROW_HEADER, -1, -1, "", "");
      add(ROW_LINK, 601, SI_CHECK, T(S_CHECK_NOW), T(checking ? S_CHECKING : cfg::str("update.url").length() ? S_ASK_FEED : S_ASK_GITHUB));
      bool autoOn = cfg::flag("update.auto");
      add(ROW_SWITCH, 602, -1, T(S_AUTO_UPDATE), T(!autoOn ? S_AUTO_OFF : updIsDev() ? S_AUTO_DEV : S_AUTO_ON), autoOn);
      return rows;
    }
  }
  // Fork: the main page, four inset groups (drawInset): connections, apps and
  // AI, the board itself, the system. Each opens a short page.
  if (netUp()) snprintf(v, sizeof v, T(S_WIFI_ON_SUM), netName().c_str());
  else if (cfg::wifiNetworks().empty()) utf8Copy(v, T(S_NO_NETWORKS_TAP), sizeof v);
  else utf8Copy(v, T(S_NOT_CONNECTED), sizeof v);
  add(ROW_LINK, SP_WIFI, SI_WIFI, T(S_SET_WIFI), v);
  if (now.battery) snprintf(v, sizeof v, T(now.usb ? S_BATT_LINK_USB : S_BATT_LINK), now.percent);
  else utf8Copy(v, T(S_BATT_NO_GAUGE), sizeof v);
  add(ROW_LINK, SP_BATTERY, SI_BATTERY, T(S_SET_BATTERY), v);
  add(ROW_LINK, SP_FILES, SI_FILES, T(S_SET_FILES), T(S_SET_FILES_HINT));
  add(ROW_HEADER, -1, -1, "", "");
  snprintf(v, sizeof v, T(S_APPS_SHOWN), (int)homeApps().size(), APP_COUNT);
  add(ROW_LINK, SP_APPS, SI_APPS, T(S_SET_APPS_PAGE), v);
  add(ROW_LINK, SP_AI, SI_AI, T(S_SET_AI), askModelSummary());
  add(ROW_HEADER, -1, -1, "", "");
  String shown = String(T(settings.clock12 ? S_CLOCK12_ON : S_CLOCK12_OFF)) + ", " + T(settings.fahrenheit ? S_FAHRENHEIT : S_CELSIUS);
  add(ROW_LINK, SP_DISPLAY, SI_DISPLAY, T(S_SET_DISPLAY_PAGE), shown);
  if (SLEEP_MINUTES[settings.sleepChoice]) snprintf(v, sizeof v, T(S_SLEEP_AFTER_SHORT), SLEEP_MINUTES[settings.sleepChoice]);
  else utf8Copy(v, T(S_SLEEP_NEVER_SHORT), sizeof v);
  add(ROW_LINK, SP_POWER, SI_SLEEP, T(S_SET_POWER), v);
  add(ROW_LINK, SP_BUTTONS, SI_OK_BUTTON, T(S_SET_BUTTONS), TF(S_BUTTONS_SUM, keyActionName(settings.okPressDo), keyActionName(settings.okHoldDo)));
  add(ROW_HEADER, -1, -1, "", "");
  {
    UpdInfo u = updInfo();
    String status = updCheckAsk || u.state == UPD_CHECKING ? String(T(S_CHECKING)) : u.status;
    add(ROW_LINK, SP_UPDATE, SI_UPDATE, T(S_SET_UPDATE), String(updVersion()) + ". " + status);
  }
  add(ROW_LINK, 103, SI_SETUP, T(S_SET_SETUP_APP), T(S_SET_SETUP_APP_HINT));
  add(ROW_LINK, 102, SI_ABOUT, T(S_SET_ABOUT), T(S_ABOUT_DEVICE_HINT));
  return rows;
}

static void drawSettings() {
  if (wifiTyping) return keyboardDraw(wifiKb, BODY_Y + 4);
  if (wifiJoining) {  // a join: it takes a few seconds
    textCentre(W / 2, H / 2 - 50, &FreeSansBold18pt7b, T(S_CONNECTING_TO));
    textCentre(W / 2, H / 2, &FreeSansBold18pt7b, fitted(&FreeSansBold18pt7b, wifiJoinSsid, W - 40).c_str());
    textCentre(W / 2, H / 2 + 46, &FreeSans12pt7b, T(S_TAKES_15S));
    return;
  }
  if (settingsInset()) return drawInset(settingsRows());  // fork
  drawList(settingsRows());
  if (settingsPage == SP_FILES) drawFiles();  // fork
}

static void settingsOpenPage(int page) {
  settingsPage = page;
  listPage = 0;
  if (page == SP_LANGUAGE) {  // open on the page with the language in use
    std::vector<ListRow> rows = settingsRows();
    std::vector<int> starts = listPages(rows);
    for (size_t i = 0; i < rows.size(); i++)
      if (rows[i].kind == ROW_RADIO && rows[i].on)
        while (listPage + 1 < (int)starts.size() && starts[listPage + 1] <= (int)i) listPage++;
  }
  wifiForgetArmed = false;
  updNote = "";
  render(false);
}

// Back one page: the WiFi pages go back to WiFi, the rest to the main list.
static void settingsBack() { settingsOpenPage(settingsParent(settingsPage)); }  // fork: a section's options go back to it

static void wifiScanStart() {
  xSemaphoreTake(dataLock, portMAX_DELAY);
  wifiStatus = "";
  wifiSeen.clear();
  xSemaphoreGive(dataLock);
  wifiScanned = false;
  wifiBusy = true;
  wifiScanAsk = true;  // the network task scans and asks for a redraw
}

// A network to join: with the password typed (pass), or the saved one
// (saved). Joined, it is saved; the network task does both.
static void wifiStartJoin(const String &ssid, const String &pass, bool saved) {
  if (wifiBusy) return;
  wifiJoinSsid = ssid;
  wifiJoinPass = pass;
  wifiJoinSaved = saved;
  xSemaphoreTake(dataLock, portMAX_DELAY);
  wifiStatus = "";
  xSemaphoreGive(dataLock);
  wifiBusy = wifiJoining = true;
  wifiJoinAsk = true;
  Serial.printf("wifi: joining %s from Settings\n", ssid.c_str());
  render(false);
}

static void wifiForget(int index) {
  std::vector<WifiCred> nets = cfg::wifiNetworks();
  if (index < 0 || index >= (int)nets.size()) return;
  String ssid = nets[index].ssid, err;
  bool wasOn = netName() == ssid;
  nets.erase(nets.begin() + index);
  bool ok = cfg::setWifiInPlace(nets, err);
  xSemaphoreTake(dataLock, portMAX_DELAY);
  wifiJoinFailed = !ok;
  wifiStatus = ok ? TF(S_FORGOT, ssid.c_str()) : TF(S_COULDNT_FORGET, err.c_str());
  xSemaphoreGive(dataLock);
  Serial.printf("wifi: forget %s: %s\n", ssid.c_str(), ok ? "done" : err.c_str());
  if (ok && wasOn) reconnectAsk = true;  // off it, and on to another saved one
  wifiNetOpen = -1;
  settingsOpenPage(SP_WIFI);
}

// The password keyboard for a network from the scan.
static void wifiType(const String &ssid, const String &note) {
  keyboardBegin(wifiKb, "", ssid.c_str(), T(S_WIFI_PASSWORD_HINT), 64);
  keyboardSecret(wifiKb);
  wifiKb.note = note;
  wifiJoinSsid = ssid;
  wifiTyping = true;
  render(false);
}

static void wifiTypeResult(int r) {
  if (r == KB_CHANGED) return redrawSoon();
  if (r == KB_CANCEL) {
    wifiTyping = false;
    return render(false);
  }
  if (r != KB_DONE) return;
  String pass = wifiKb.text;
  bool hexKey = pass.length() == 64 && strspn(pass.c_str(), "0123456789abcdefABCDEF") == 64;
  if ((pass.length() < 8 || pass.length() > 63) && !hexKey) {
    wifiKb.note = T(S_WIFI_PASSWORD_LENGTH);
    return render(false);
  }
  wifiTyping = false;
  wifiStartJoin(wifiJoinSsid, pass, false);
}

// Settings -> Language: the board's words from now on, and the setting
// (device.language) kept, as the setup app would set it.
static void languageChoose(int lang) {
  if (lang < 0 || lang >= LANG_COUNT) return;
  String err, json = String("\"") + LANGS[lang].code + "\"";
  pj::Val val;
  bool ok = pj::parse(json.c_str(), json.length(), val) && cfg::setInPlace("device.language", val, err);
  i18nSet(lang);
  Serial.printf("settings: language %s%s%s\n", LANGS[lang].code, ok ? "" : ": ", err.c_str());
}

static void settingsTap(int x, int y) {
  int i = settingsInset() ? insetRowAt(x, y) : listRowAt(y);  // fork: inset groups sit side by side
  if (i < 0) return;
  ListRow r = listShown[i];
  bool changed = true;
  switch (r.kind) {
    case ROW_BACK: return settingsBack();
    case ROW_HEADER: return;
    case ROW_GRAPH:  // fork: the battery's day, or its week
      batteryRange = batteryRange == 24 ? 168 : 24;
      break;
    case ROW_RADIO:
      if (settingsPage == SP_LANGUAGE) {
        languageChoose(r.id);
        settingsPage = SP_DISPLAY;  // fork: back to its section
        listPage = 0;
        render(true);
        return;
      }
      if (settingsPage == SP_TIMEZONE) zonePick(r.id);  // fork
      else if (settingsPage == SP_ROTATION) settings.turn = r.id;
      else if (settingsPage == SP_TEMPERATURE) settings.fahrenheit = r.id == 1;
      else if (settingsPage == SP_SLEEP) settings.sleepChoice = r.id;
      else if (settingsPage == SP_CLEAN) settings.cleanChoice = r.id;
      else if (settingsPage == SP_SCROLL) settings.scrollChoice = r.id;
      else if (settingsPage == SP_SLEEP_FACE) settings.sleepFace = r.id;
      else if (settingsPage == SP_AMBIENT) settings.ambientChoice = r.id;
      else if (settingsPage == SP_KEY_UP) settings.upApp = r.id == KEY_NONE ? -1 : r.id;
      else if (settingsPage == SP_KEY_DOWN) settings.downApp = r.id == KEY_NONE ? -1 : r.id;
      else if (settingsPage == SP_OK_MODE) settings.okPressDo = r.id;
      else if (settingsPage == SP_OK_HOLD) settings.okHoldDo = r.id;
      settingsSave();
      setRotation(wantedRotation());
      Serial.printf("settings: rotation %s, fahrenheit %d, sleep %d min\n", TURN_NAMES[settings.turn], settings.fahrenheit,
                    SLEEP_MINUTES[settings.sleepChoice]);
      settingsPage = settingsParent(settingsPage);  // Android closes a choice once it's made (fork: to its section)
      listPage = 0;
      render(true);
      return;
    case ROW_SWITCH:
      if (settingsPage == SP_APPS && r.id != 104) {  // fork: 104, Quotes online, is on the apps page too
        if (r.id == APP_SETTINGS) return;
        if (r.id >= 1000 && r.id < 1000 + GAME_COUNT) {
          settings.gamesHidden ^= 1u << (r.id - 1000);
          Serial.printf("settings: game %s %s\n", GAME_NAMES[r.id - 1000], gameShown(r.id - 1000) ? "shown" : "hidden");
        } else {
          settings.hidden ^= 1u << r.id;
          Serial.printf("settings: %s %s\n", APP_NAMES[r.id], appShown(r.id) ? "shown" : "hidden");
        }
      } else if (r.id == 104 || r.id == 105) {  // quotes.online, games.ai: settings the setup app also sets
        const char *key = r.id == 104 ? "quotes.online" : "games.ai";
        String err;
        const char *text = r.on ? "false" : "true";
        pj::Val val;
        bool ok = pj::parse(text, strlen(text), val) && cfg::setInPlace(key, val, err);
        Serial.printf("settings: %s %s%s%s\n", key, text, ok ? "" : ": ", err.c_str());
        if (r.id == 104) quoteReset();  // the day's again, from where it now comes
        break;
      } else if (settingsPage == SP_UPDATE && r.id == 602) {  // a setting (update.auto), not a UI preference
        String err;
        const char *text = r.on ? "false" : "true";
        pj::Val val;
        bool ok = pj::parse(text, strlen(text), val) && cfg::setInPlace("update.auto", val, err);
        Serial.printf("settings: update.auto %s%s%s\n", text, ok ? "" : ": ", err.c_str());
        break;
      } else if (r.id == 110) {  // fork: the time zone by itself
        zoneAutoToggle();
        break;
      } else if (r.id == 108) {  // fork: Ask's web search
        askWebToggle();
        break;
      } else if (r.id == 106) {  // fork
        settings.clock12 = !settings.clock12;
        Serial.printf("settings: 12-hour time %d\n", settings.clock12);
      } else if (r.id == 107) {  // fork
        settings.batteryPct = !settings.batteryPct;
        Serial.printf("settings: battery percentage %d\n", settings.batteryPct);
      } else if (r.id == 100) {
        settings.sound = !settings.sound;
        beep(2600, 40);
        Serial.printf("settings: sound %d\n", settings.sound);
      }
      settingsSave();
      break;
    case ROW_LINK: {
      if (r.id >= 200 && r.id < 200 + cfg::MAX_WIFI) {  // a saved network
        wifiNetOpen = r.id - 200;
        return settingsOpenPage(SP_WIFI_NET);
      }
      if (r.id >= 400 && r.id < 500) {  // a network from the scan
        NetSeen n;
        xSemaphoreTake(dataLock, portMAX_DELAY);
        bool have = r.id - 400 < (int)wifiSeen.size();
        if (have) n = wifiSeen[r.id - 400];
        xSemaphoreGive(dataLock);
        if (!have) return;
        std::vector<WifiCred> nets = cfg::wifiNetworks();
        for (size_t k = 0; k < nets.size(); k++)
          if (nets[k].ssid == n.ssid) {  // saved already: its page
            wifiNetOpen = k;
            return settingsOpenPage(SP_WIFI_NET);
          }
        if (nets.size() >= (size_t)cfg::MAX_WIFI) return;
        if (!n.secure) return wifiStartJoin(n.ssid, "", false);
        return wifiType(n.ssid, "");
      }
      switch (r.id) {
        case 300: {  // add a network: scan first
          if (cfg::wifiNetworks().size() >= (size_t)cfg::MAX_WIFI) return;
          wifiScanStart();
          return settingsOpenPage(SP_WIFI_SCAN);
        }
        case 301:  // connect again
          canvas->fillRect(0, BODY_Y, W, H - BODY_Y, PAPER);
          textCentre(W / 2, H / 2, &FreeSansBold18pt7b, T(S_CONNECTING_WIFI));
          show(false);
          reconnectAsk = true;  // the network task does it and asks for a redraw
          return;
        case 302:
          wifiScanStart();
          return render(false);
        case 500: {
          std::vector<WifiCred> nets = cfg::wifiNetworks();
          if (wifiNetOpen >= 0 && wifiNetOpen < (int)nets.size()) wifiStartJoin(nets[wifiNetOpen].ssid, "", true);
          return;
        }
        case 501:
          if (!wifiForgetArmed) {
            wifiForgetArmed = true;
            return render(false);
          }
          return wifiForget(wifiNetOpen);
        case 102: return openApp(APP_ABOUT);
        case 109:  // fork: Ask's model page
          openApp(APP_ASK);
          return askOpenList(ASK_MODELS);
        case 103: return startSetupMode();
        case 600:  // install the release the page shows
          if (!now.usb && now.battery && now.percent < 20) {
            updNote = T(S_BATTERY_LOW_INSTALL);
            return render(false);
          }
          updNote = "";
          updInstallAsk = true;  // the network task installs; the loop shows the progress
          Serial.println("update: install asked from Settings");
          return;
        case 700:  // fork: the time zone, Check now
          zoneCheckNow();
          return render(false);
        case 701:  // fork: the one a lookup offers
          zoneTake();
          return render(false);
        case 601:
          updNote = "";
          updCheckAsk = true;
          Serial.println("update: check asked from Settings");
          return render(false);
      }
      return settingsOpenPage(r.id);
    }
    default: changed = false;
  }
  if (changed) render(false);
}

// ---- About

static void relnoteRows(std::vector<ListRow> &rows);  // fork, fork_relnotes.ino: this and the next
static void relnoteTap(int id);

static std::vector<ListRow> aboutRows() {
  std::vector<ListRow> rows;
  if (aboutNotes) {  // fork
    relnoteRows(rows);
    return rows;
  }
  rows.push_back({ROW_BRAND, -1, -1, "", "", false});
  if (relnotesHave()) rows.push_back({ROW_LINK, 0, -1, T(S_ABOUT_NEW), "", false});  // fork: at the foot of the first page
  for (auto &line : aboutLines()) rows.push_back({ROW_INFO, -1, -1, line.first, line.second, false});
  return rows;
}

// About's first page: the logo, what Sticky OS is (and that Seeed didn't
// make it), and where it lives: the website (also as a QR code), the source
// and the videos. In landscape the code is on the right; in portrait under
// the addresses. The rest of About follows a page at a time. Fork: What's new
// is the row under all this, so the lines are closer and the code gives way.
static void drawAboutHome(int top, int h) {
  int x = LIST_LEFT + 4, qr = 240;  // the code's square, its quiet zone included
  int qx = TALL ? (W - qr) / 2 : W - qr - 24, width = TALL ? W - 2 * x : qx - x - 16;
  int y = top + 12;
  brandDraw(BRAND_LOCKUP_ABOUT, x, y);
  y += BRAND_LOCKUP_ABOUT.h + 38;  // the first line's baseline
  for (const String &l : wrapped(&FreeSans12pt7b, T(S_ABOUT_INDEPENDENT), width)) {
    text(x, y, &FreeSans12pt7b, l.c_str());
    y += 28;
  }
  const struct { StrId label; const char *where; } homes[] = {
      {S_ABOUT_WEBSITE, SITE_URL_SHORT}, {S_ABOUT_SOURCE, SOURCE_URL_SHORT}, {S_ABOUT_VIDEOS, VIDEOS_URL_SHORT}};
  for (auto &home : homes) {
    text(x, y + 12, &FreeSans9pt7b, T(home.label));
    text(x, y + 40, &FreeSansBold12pt7b, fitted(&FreeSansBold12pt7b, home.where, width).c_str());
    y += 54;
  }
  int qy = TALL ? y + 8 : top + 14;
  int side = min(qr, top + h - 32 - qy);
  qx += (qr - side) / 2, qr = side;
  if (qr < 160) return;  // no room: the address is there in words
  drawQr(qx, qy, qr, SITE_URL);
  textCentre(qx + qr / 2, qy + qr + 22, &FreeSans9pt7b, SITE_URL_SHORT);
}

static void drawAbout() { drawList(aboutRows()); }

// Fork: What's new, its releases, and its way back. (Nothing else to tap: swipe or OK turns the pages.)
static void aboutTap(int y) {
  int i = listRowAt(y);
  if (i < 0) return;
  ListRow r = listShown[i];
  if (r.kind == ROW_FOLD) relnoteTap(r.id);
  else if (r.kind == ROW_LINK || r.kind == ROW_BACK) aboutNotes = r.kind == ROW_LINK, relnoteOpen = 0, listPage = 0;
  else return;
  render(false);
}
