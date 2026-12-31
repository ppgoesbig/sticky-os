// Part of sticky-os.ino, split out by the fork to keep files readable: Photos, the app icons, the home screen and quick settings.
// Arduino joins the sketch's .ino files in name order after sticky-os.ino, so the
// a01_ ... a11_ prefixes keep the original order (and everything declared above).

// ---------------------------------------------------------------- photos and the frame

static uint8_t *photoBuffer;  // BODY_H rows of four-grey pixels

// ---------------------------------------------------------------- app icons

static void openApp(int next);
static void fetchFor(int which, bool force);
static void deepSleep();
static void sleepHardware();

static int openTasks() {
  int n = 0;
  for (auto &it : notesItems()) n += it.kind == NK_TASK && !it.done;  // fork: not shopping
  return n;
}

static void quoteMarks(int x, int y, int r, uint16_t c);
static void chefHat(int cx, int cy, int s, int t);

// Each app's picture, drawn to fit a square of side s around cx, cy. Some
// are live: the clock's hands, today's date, the sky outside, this week's usage.
static void appIcon(int a, int cx, int cy, int s) {
  int r = s / 2, t = max(3, s / 16);
  time_t now_t = time(nullptr);
  struct tm tm = *localtime(&now_t);
  switch (a) {
    case APP_CLOCK: {
      ring(cx, cy, r, t);
      for (int i = 0; i < 12; i += 3) {
        float ang = i * PI / 6;
        canvas->fillCircle(cx + sin(ang) * (r - t - 5), cy - cos(ang) * (r - t - 5), 2, INK);
      }
      int h = timeKnown() ? tm.tm_hour % 12 : 10, m = timeKnown() ? tm.tm_min : 10;
      float ha = (h + m / 60.0f) * PI / 6, ma = m * PI / 30;
      thickLine(cx, cy, cx + sin(ha) * r * 0.45f, cy - cos(ha) * r * 0.45f, t);
      thickLine(cx, cy, cx + sin(ma) * r * 0.7f, cy - cos(ma) * r * 0.7f, t - 1);
      canvas->fillCircle(cx, cy, t, INK);
      break;
    }
    case APP_WEATHER: skyIcon(cx, cy, s, weather.ok ? weather.code : 2); break;
    case APP_CALENDAR: {
      int x = cx - r, y = cy - r + 4, w = s, h = s - 4;
      canvas->fillRoundRect(x, y, w, h, 8, INK);
      canvas->fillRoundRect(x + t, y + h / 4, w - 2 * t, h * 3 / 4 - t, 4, PAPER);
      canvas->fillRoundRect(x + w / 4 - 3, y - 6, 7, 14, 3, INK);
      canvas->fillRoundRect(x + w * 3 / 4 - 3, y - 6, 7, 14, 3, INK);
      char day[4];
      snprintf(day, sizeof day, "%d", timeKnown() ? tm.tm_mday : 1);
      textCentre(cx, y + h - t - 8, s >= 62 ? &FreeSansBold24pt7b : &FreeSansBold18pt7b, day);  // fork: home's tiles are larger upright
      break;
    }
    case APP_NOTES: {
      int x = cx - r + 4, y = cy - r;
      canvas->fillRoundRect(x, y, s - 8, s, 7, INK);  // the page: a t px frame, as the other icons
      canvas->fillRoundRect(x + t, y + t, s - 8 - 2 * t, s - 2 * t, 4, PAPER);
      for (int i = 0; i < 3; i++) {
        int ry = y + s * (22 + i * 26) / 100;
        canvas->drawRect(x + 8, ry, 11, 11, INK);
        canvas->drawRect(x + 9, ry + 1, 9, 9, INK);
        if (i == 0) thickLine(x + 10, ry + 5, x + 13, ry + 9, 2), thickLine(x + 13, ry + 9, x + 19, ry - 1, 2);
        canvas->fillRect(x + 25, ry + 4, s - 8 - 34, 4, INK);
      }
      break;
    }
    case APP_TIMER: {
      int cyy = cy + 4, rr = r - 4;
      ring(cx, cyy, rr, t);
      canvas->fillRect(cx - 6, cy - r - 4, 12, 6, INK);
      canvas->fillRect(cx - 2, cy - r, 4, 6, INK);
      thickLine(cx + rr - 2, cyy - rr + 2, cx + rr + 4, cyy - rr - 4, 3);
      // The part of the hour still to run, as a solid slice (a fan of thin triangles).
      float part = timerRunning ? (timerSecondsLeft() % 3600) / 3600.0f : 0.25f, end = part * 2 * PI;
      int sr = rr - t - 3;
      for (float ang = 0; ang < end; ang += 0.12f) {
        float to = min(ang + 0.12f, end);
        canvas->fillTriangle(cx, cyy, cx + sin(ang) * sr, cyy - cos(ang) * sr, cx + sin(to) * sr, cyy - cos(to) * sr, INK);
      }
      thickLine(cx, cyy, cx, cyy - rr + t + 3, 3);
      break;
    }
    case APP_PHOTOS: {
      int x = cx - r, y = cy - r * 3 / 4, w = s, h = s * 3 / 4;
      canvas->fillRoundRect(x, y, w, h, 7, INK);  // a solid frame: nested outlines leave nicks at the corners
      canvas->fillRoundRect(x + t, y + t, w - 2 * t, h - 2 * t, 4, PAPER);
      canvas->fillTriangle(x + t, y + h - t, x + w * 38 / 100, y + h * 40 / 100, x + w * 66 / 100, y + h - t, INK);
      canvas->fillTriangle(x + w * 45 / 100, y + h - t, x + w * 70 / 100, y + h * 55 / 100, x + w - t, y + h - t, INK);
      canvas->fillCircle(x + w * 74 / 100, y + h * 30 / 100, s / 12, INK);
      break;
    }
    case APP_CLAUDE: {  // a gauge with this week's usage
      int cyy = cy + r / 3, rr = r;
      canvas->fillCircle(cx, cyy, rr, INK);
      canvas->fillCircle(cx, cyy, rr - t - 1, PAPER);
      canvas->fillRect(cx - rr - 1, cyy + 1, 2 * rr + 2, rr + 1, PAPER);
      int pct = claude.ok ? constrain(claude.weekPct, 0, 100) : 0;
      for (int i = 0; i <= 4; i++) {
        float ang = PI - i * PI / 4;
        thickLine(cx + cos(ang) * (rr - t - 4), cyy - sin(ang) * (rr - t - 4), cx + cos(ang) * (rr - t - 9),
                  cyy - sin(ang) * (rr - t - 9), 2);
      }
      float ang = PI - pct * PI / 100;
      thickLine(cx, cyy, cx + cos(ang) * (rr - t - 8), cyy - sin(ang) * (rr - t - 8), t);
      canvas->fillCircle(cx, cyy, t + 1, INK);
      canvas->fillRect(cx - rr, cyy + t + 6, 2 * rr, t, INK);
      break;
    }
    case APP_SETTINGS: {  // a gear in outline, as the other icons: eight teeth on a ring, and the hub
      int body = r * 70 / 100;
      for (int i = 0; i < 8; i++) {
        float ang = i * PI / 4;
        thickLine(cx, cy, cx + cos(ang) * (r - 3), cy + sin(ang) * (r - 3), s / 6);
      }
      canvas->fillCircle(cx, cy, body, INK);
      canvas->fillCircle(cx, cy, body - t, PAPER);
      ring(cx, cy, body * 45 / 100, t);
      break;
    }
    case APP_QUOTE: {  // a speech bubble with an opening quote mark
      int x = cx - r, y = cy - r * 78 / 100, w = s, h = s * 68 / 100, tx = x + w * 22 / 100;
      for (int k = 0; k < t; k++) canvas->drawRoundRect(x + k, y + k, w - 2 * k, h - 2 * k, 12 - k, INK);
      canvas->fillTriangle(tx, y + h - t, tx + w * 26 / 100, y + h - t, tx - w * 4 / 100, y + h + s * 24 / 100, INK);
      canvas->fillTriangle(tx + t, y + h - t, tx + w * 26 / 100 - t * 2, y + h - t, tx - w * 4 / 100 + t / 2 + 1, y + h + s * 24 / 100 - t * 2 - 2, PAPER);
      quoteMarks(cx - s * 17 / 100, y + h * 66 / 100, max(4, s * 12 / 100), INK);
      break;
    }
    case APP_RECIPES: chefHat(cx, cy, s, t); break;
    case APP_GAMES: gamesFolderIcon(cx, cy, s * 135 / 100); break;  // a folder: four of its games, small
    case APP_BOOKS: booksIcon(cx, cy, s); break;
    case APP_SUBWAY: subwayIcon(cx, cy, s, t); break;  // fork (v1.16)
    case APP_HABITS: habitsIcon(cx, cy, s, t); break;
    case APP_HASS: hassIcon(cx, cy, s, t); break;
    case APP_ASK: askIcon(cx, cy, s); break;
    case APP_TODAY: todayAppIcon(cx, cy, s, t); break;
    case APP_ABOUT: {
      ring(cx, cy, r, t);
      canvas->fillCircle(cx, cy - r * 45 / 100, t, INK);
      canvas->fillRoundRect(cx - t / 2 - 1, cy - r * 18 / 100, t + 2, r * 70 / 100, 2, INK);
      break;
    }
  }
}

// Fork (v1.16.1): an app's icon at a list's size (Settings, 30-34 px), as it
// looks on home. appIcon()'s lines, gaps and fonts are in pixels for home's
// 54, so drawn small it came out different (a date too big for its page,
// lines run together). Drawn at 54 off screen, then shrunk: a pixel is ink
// where 40% of what it covers is.
static void appIconSmall(int a, int cx, int cy, int s) {
  static const int HOME = 54, SIDE = 100;  // room for the icons that reach past their square (Games, Calendar's rings)
  static TextCanvas *big;
  if (s >= HOME) return appIcon(a, cx, cy, s);
  if (!big) big = new TextCanvas(SIDE, SIDE);
  if (!big || !big->getBuffer()) return appIcon(a, cx, cy, s);
  TextCanvas *screenCanvas = canvas;
  canvas = big;
  big->fillScreen(PAPER);
  big->setTextColor(INK);
  appIcon(a, SIDE / 2, SIDE / 2, HOME);
  canvas = screenCanvas;
  canvas->setTextColor(INK);
  int d = (SIDE * s + HOME / 2) / HOME, x0 = cx - d / 2, y0 = cy - d / 2;
  for (int dy = 0; dy < d; dy++) {
    int sy0 = dy * SIDE / d, sy1 = max(sy0 + 1, (dy + 1) * SIDE / d);
    for (int dx = 0; dx < d; dx++) {
      int sx0 = dx * SIDE / d, sx1 = max(sx0 + 1, (dx + 1) * SIDE / d), inked = 0;
      for (int y = sy0; y < sy1; y++)
        for (int x = sx0; x < sx1; x++) inked += big->getPixel(x, y) == INK;
      if (inked * 10 >= (sx1 - sx0) * (sy1 - sy0) * 4) canvas->drawPixel(x0 + dx, y0 + dy, INK);
    }
  }
}

// A number in a black disc at the icon's corner: open tasks, minutes left.
static void badge(int cx, int cy, int number) {
  char n[6];
  snprintf(n, sizeof n, number > 99 ? "99+" : "%d", number);
  int w = max(30, textW(&FreeSans9pt7b, n) + 16);
  canvas->fillRoundRect(cx - w / 2, cy - 15, w, 30, 15, INK);
  canvas->drawRoundRect(cx - w / 2 - 2, cy - 17, w + 4, 34, 17, PAPER);
  canvas->setTextColor(PAPER);
  int x = cx - textW(&FreeSans9pt7b, n) / 2;
  text(x, cy + 6, &FreeSans9pt7b, n);
  text(x + 1, cy + 6, &FreeSans9pt7b, n);
  canvas->setTextColor(INK);
}

static int appBadge(int a) {
  if (a == APP_NOTES) return openTasks();
  if (a == APP_TIMER && timerRunning) return (timerSecondsLeft() + 59) / 60;
  if (a == APP_HABITS) return habitsLeftToday();
  return 0;
}

// ---------------------------------------------------------------- home screen

static int homeTop;    // the first row of icons on screen
static int homeFocus;  // which of the shown apps has the ring (UP / DOWN / OK)
static homescroll::Scroll homeMotion;  // fork: a scroll under way (homescroll.h)
static float homeDrawn;                // fork: where the last picture had the apps, px from the top
static bool homeDrawnMoving;           // fork: and that it was one on the way

// Fork (v1.16): no Clock app: the sleep screen is the clock (fork_sleep.ino). Its number stays,
// as the sleep screen's app and so the apps after it keep theirs.
static bool appShown(int a) { return a != APP_CLOCK && (a == APP_SETTINGS || !(settings.hidden & (1u << a))); }

static std::vector<int> homeApps() {
  std::vector<int> out;
  for (int a : APP_ORDER)
    if (appShown(a)) out.push_back(a);
  return out;
}

// Fork: no status bar over home (only its icons, top right), and a compact widget on
// two edges and shared lines. The left edge (16 px in): the time, its top level with the
// icons. The right edge: the icons, and the weather on the time's foot. Upright, a line
// under them has the date on the left and the next event on the right; in landscape both
// are beside the time, on the icons' line and the time's foot.
static int homeEventX, homeWeatherX;  // where these two were drawn, for a tap

// From a digit's cell's left edge to its ink, so the time's ink starts on the edge.
static int homeTimeInk(char c) {
  const GFXfont &f = ClockDigits72;
  int cell = 0;
  for (char d = '0'; d <= '9'; d++) cell = max<int>(cell, f.glyph[d - f.first].xAdvance);
  const GFXglyph &g = f.glyph[c - f.first];
  return (cell - g.xAdvance) / 2 + g.xOffset;
}

static HomeWidget homeWidget() {
  HomeWidget w;
  char t[8];
  time_t t0 = time(nullptr);
  struct tm tm = *localtime(&t0);
  if (timeKnown()) clockDigitsText(t, sizeof t, tm);
  else strlcpy(t, "00:00", sizeof t);
  w.timeX = 16 - homeTimeInk(t[0]), w.timeTop = 12;
  w.colX = w.timeX + bigTimeW(&ClockDigits72, t) + 24;
  w.weatherY = 84;  // the time's foot
  if (TALL) w.dateX = 16, w.dateY = w.eventY = 116, w.height = 138;
  else w.dateX = w.colX, w.dateY = 29, w.eventY = 84, w.height = 105;  // (480 - 105 - 12) / 121: three rows
  return w;
}

static HomeLayout homeLayout() {
  HomeLayout L;
  L.widgetH = homeWidget().height;
  // Fork: four rows of three upright, three rows of five in landscape. The landscape
  // icon is 54, the size appIcon() is drawn for: shrunk a little, its lines run together.
  L.cols = TALL ? 3 : 5;
  L.cellW = (W - 32) / L.cols;
  L.cellH = TALL ? 162 : 121;
  L.tile = TALL ? 110 : 84, L.tileY = TALL ? 11 : 8, L.icon = TALL ? 66 : 54;
  L.labelY = L.tileY + L.tile + (TALL ? 30 : 25);
  L.ring = TALL ? 5 : 3;
  L.gridTop = L.widgetH;  // fork: no bar above it
  L.rowsVisible = max(1, (H - L.gridTop - 12) / L.cellH);
  return L;
}

static int homeRows() {
  HomeLayout L = homeLayout();
  return ((int)homeApps().size() + L.cols - 1) / L.cols;
}

// Keeps the top row in range and the ringed icon on screen.
static void homeKeepInView() {
  HomeLayout L = homeLayout();
  int n = homeApps().size();
  homeFocus = constrain(homeFocus, 0, max(0, n - 1));
  int row = homeFocus / L.cols;
  if (row < homeTop) homeTop = row;
  if (row >= homeTop + L.rowsVisible) homeTop = row - L.rowsVisible + 1;
  homeTop = constrain(homeTop, 0, max(0, homeRows() - L.rowsVisible));
}

static bool homeCell(int slot, int &x, int &y, int &w, int &h) {  // false: scrolled off
  HomeLayout L = homeLayout();
  int row = slot / L.cols;
  w = L.cellW, h = L.cellH;
  x = 16 + (slot % L.cols) * w;
  if (homeMotion.moving()) {  // fork: on the way: rows partly in view too
    y = L.gridTop + row * h - (int)lroundf(homeMotion.at());
    return y + h > L.gridTop && y < H;
  }
  y = L.gridTop + (row - homeTop) * h;
  return row >= homeTop && row < homeTop + L.rowsVisible;
}

static const CalEvent *nextEvent() {
  uint32_t t = time(nullptr);
  for (const CalEvent &e : events)
    if (e.allDay ? e.start + 86400 > t : e.end > t) return &e;
  return nullptr;
}

// The widget: the time and date, the weather outside and the next event.
static void drawHomeWidget() {
  char line[80];
  time_t t = time(nullptr);
  struct tm tm = *localtime(&t);
  HomeLayout L = homeLayout();
  HomeWidget w = homeWidget();
  const int right = W - 16;
  int dateEnd = 0;
  if (timeKnown()) {
    clockDigitsText(line, sizeof line, tm);
    bigTime(&ClockDigits72, line, w.timeX + bigTimeW(&ClockDigits72, line) / 2, w.timeTop);
    tStrftime(line, sizeof line, i18nLang() == L_EN ? "%a %b %e" : T(S_FMT_DAY_DATE), &tm);  // "Mon Dec 28"
    text(w.dateX, w.dateY, &FreeSans12pt7b, line);
    dateEnd = w.dateX + textW(&FreeSans12pt7b, line);
  } else {
    text(16, w.timeTop + 45, &FreeSansBold12pt7b, fitted(&FreeSansBold12pt7b, T(netUp() ? S_CLOCK_SETTING_TIME : S_NO_WIFI_YET), w.colX - 32).c_str());
  }

  // The weather, on the right edge.
  if (weather.ok) {
    const int sky = 34, ringR = 3;
    const GFXfont *f = &FreeSansBold12pt7b;
    float temp = shownTemp(weather.temp);
    String number = String(wholeTemp(temp));
    // As tempText() sets it: the number, the ring, the unit. (Its advance: with a digit after it, less that digit.)
    int tw = textW(f, (number + "0").c_str()) - textW(f, "0") + 2 * ringR + 5 + textW(f, tempUnit());
    homeWeatherX = right - tw - 8 - sky;
    skyIcon(homeWeatherX + sky / 2, w.weatherY - 9, sky, weather.code);
    tempText(right - tw, w.weatherY, f, temp, 0, tempUnit(), ringR);
  } else {
    const char *why = T(!weatherConfigured() ? S_HOME_WEATHER_SETUP : netUp() ? S_HOME_WEATHER_COMING : S_HOME_NO_WEATHER);
    int room = right - w.colX;
    if (TALL) {  // a narrow column: up to two small lines
      std::vector<String> lines = wrapped(&FreeSans9pt7b, why, room);
      if (lines.size() > 2) lines[1] = fitted(&FreeSans9pt7b, lines[1] + " " + lines[2], room), lines.resize(2);
      for (int i = 0; i < (int)lines.size(); i++) textRight(right, w.weatherY - 18 * ((int)lines.size() - 1 - i), &FreeSans9pt7b, lines[i].c_str());
      homeWeatherX = w.colX;
    } else {
      String l = fitted(&FreeSans12pt7b, why, room);
      textRight(right, w.weatherY, &FreeSans12pt7b, l.c_str());
      homeWeatherX = right - textW(&FreeSans12pt7b, l.c_str());
    }
  }

  // The next event: upright, on the right edge after the date; in landscape, beside the time, up to the weather.
  String row, bare;  // bare: without "Next:", where that doesn't fit
  const CalEvent *e = nextEvent();
  if (e) {
    time_t st = e->start;
    struct tm s = *localtime(&st);
    bool today = s.tm_yday == tm.tm_yday && s.tm_year == tm.tm_year;
    if (e->allDay) tStrftime(line, sizeof line, today ? T(S_TODAY) : "%a", &s);
    else tStrftime(line, sizeof line, today ? "%H:%M" : T(S_FMT_DAY_HM), &s);
    row = TF(S_HOME_NEXT, line, e->title);
    bare = String(line) + "  " + e->title;
  } else if (calendarOk) {
    row = T(S_HOME_NOTHING);
  }
  int from = TALL ? dateEnd + 24 : w.colX, room = (TALL ? right : homeWeatherX - 24) - from;
  homeEventX = from;
  if (row.length() && room >= 120) {  // less: landscape, a long word on the weather
    if (bare.length() && textW(&FreeSans12pt7b, row.c_str()) > room) row = bare;
    row = fitted(&FreeSans12pt7b, row, room);
    if (TALL) homeEventX = right - textW(&FreeSans12pt7b, row.c_str());
    text(homeEventX, w.eventY, &FreeSans12pt7b, row.c_str());
  }
  canvas->drawFastHLine(16, L.gridTop - 6, W - 32, INK);
}

static void drawHome() {
  bool moving = homeMotion.moving();
  if (!moving) homeKeepInView();
  HomeLayout L = homeLayout();
  auto apps = homeApps();
  const int TILE = L.tile, R = TILE * 22 / 92;  // the corners in proportion
  for (int i = 0; i < (int)apps.size(); i++) {
    int x, y, w, h;
    if (!homeCell(i, x, y, w, h)) continue;
    int cx = x + w / 2, ty = y + L.tileY;
    canvas->drawRoundRect(cx - TILE / 2, ty, TILE, TILE, R, INK);
    canvas->drawRoundRect(cx - TILE / 2 + 1, ty + 1, TILE - 2, TILE - 2, R - 1, INK);
    appIconSmall(apps[i], cx, ty + TILE / 2, L.icon);
    int b = appBadge(apps[i]);
    if (b) badge(cx + TILE / 2 - 6, ty + 6, b);
    String label = fitted(&FreeSans12pt7b, appName(apps[i]), w - 8);
    textCentre(cx, y + L.labelY, &FreeSans12pt7b, label.c_str());
    if (i == homeFocus)  // the ring UP / DOWN moves and OK opens
      for (int k = 0; k < 3; k++) canvas->drawRoundRect(cx - TILE / 2 - L.ring - k, ty - L.ring - k, TILE + 2 * (L.ring + k), TILE + 2 * (L.ring + k), R + L.ring - 1, INK);
  }
  if (moving) {  // fork: a row passing under the widget: it goes over it
    canvas->fillRect(0, 0, W, L.gridTop - 5, PAPER);
    drawBar();
  }
  drawHomeWidget();

  int rows = homeRows();
  if (rows > L.rowsVisible) {  // a scroll bar, and arrows where there is more
    int top = L.gridTop, len = L.rowsVisible * L.cellH;
    float from = moving ? homeMotion.at() / L.cellH : homeTop;
    int thumb = len * L.rowsVisible / rows, at = top + (int)lroundf(len * from / rows);
    canvas->fillRect(W - 14, top, 14, H - top, PAPER);
    canvas->drawRoundRect(W - 12, top, 6, len, 3, INK);
    canvas->fillRoundRect(W - 12, at, 6, thumb, 3, INK);
    int cx = W / 2, bottom = top + len;
    if (!moving && homeTop + L.rowsVisible < rows) {
      thickLine(cx - 14, bottom + 1, cx, bottom + 9, 3);
      thickLine(cx, bottom + 9, cx + 14, bottom + 1, 3);
    }
  }
  homeDrawn = moving ? homeMotion.at() : homeTop * (float)L.cellH;
  homeDrawnMoving = showMoving = moving;
}

static void goHome() {
  tapWait.on = false;
  homeMotion.stop();  // fork
  screen = SCREEN_HOME;
  noteOpen = -1;
  notesTyping = false;
  wifiTyping = false;
  calMode = CM_VIEW;
  settingsPage = SP_MAIN, listPage = 0;
  askMode = ASK_CHAT;  // fork
  hourlyDate = 0;
  if (recipeMode == RM_TYPING) recipeMode = RM_LIST;
  gamesLeave();
  auto apps = homeApps();
  for (int i = 0; i < (int)apps.size(); i++)
    if (apps[i] == app) homeFocus = i;
  homeKeepInView();
  for (int a : {APP_WEATHER, APP_CALENDAR, APP_CLAUDE}) fetchFor(a, false);  // the widget and icons use them
  Serial.println("screen: home");
  render(false);
}

// Fork: scrolling. A finger on home goes to homeMotion (homescroll.h) first;
// homeTick() draws what it says, each picture as soon as the last one is up.

// A screenful at once, eased: a sideways swipe, and serial "swipe".
static void homeScroll(int pages) {
  HomeLayout L = homeLayout();
  int to = constrain(homeTop + pages * L.rowsVisible, 0, max(0, homeRows() - L.rowsVisible));
  if (to == homeTop) return;
  homeMotion.jump(to - homeTop, millis(), homeTop, homeRows(), L.rowsVisible, L.cellH);
}

static bool homeCaught;  // the finger down now stopped a glide: lifting it opens nothing

static void homeTouchDown(int y) {
  if (screen != SCREEN_HOME || setupMode) return;
  HomeLayout L = homeLayout();
  homeCaught = homeMotion.press(y, millis(), homeTop, homeRows(), L.rowsVisible, L.cellH,
                                homescroll::SENSITIVITY[settings.scrollChoice]);
}

static void homeTouchMove(int x, int y, int x0, int y0) {
  if (screen != SCREEN_HOME) return;
  if (!homeCaught && y > y0 && y0 < BAR_H + 24) return;  // down from the top edge: quick settings (swipe())
  homeMotion.move(y, x - x0, millis());
}

// The finger lifted: true if it was a scroll, so neither a tap nor a swipe.
static bool homeTouchUp() {
  if (screen != SCREEN_HOME) return false;
  homeCaught = false;
  return homeMotion.lift(millis());
}

// The loop, each pass: the next picture of a scroll under way.
static void homeTick() {
  if (homeMotion.phase() == homescroll::Scroll::IDLE) return;
  if (screen != SCREEN_HOME || setupMode) return homeMotion.stop();  // a button opened something
  if (homeMotion.phase() == homescroll::Scroll::DRAG) {
    if (!homeMotion.follow(millis(), homeDrawn)) return;
  } else if (homeMotion.phase() != homescroll::Scroll::GLIDE) {
    return;
  } else if (homeMotion.tick(millis(), showMs)) {  // there: a whole row at the top
    HomeLayout L = homeLayout();
    homeTop = homeMotion.target();
    // The ring stays on its app while that shows; else it comes along, in its column, so UP / DOWN carry on from what's shown.
    int row = constrain(homeFocus / L.cols, homeTop, homeTop + L.rowsVisible - 1), was = homeFocus;
    homeFocus = min(row * L.cols + homeFocus % L.cols, (int)homeApps().size() - 1);
    if (homeFocus != was || homeDrawnMoving || homeDrawn != homeTop * (float)L.cellH) render(false);
    return;
  }
  render(false);
}

static void homeMove(int move) {
  homeMotion.stop();  // fork
  int n = homeApps().size();
  if (!n) return;
  homeFocus = ((homeFocus + move) % n + n) % n;
  homeKeepInView();
  render(false);
}

static void homeTap(int x, int y) {
  HomeLayout L = homeLayout();
  if (y < L.gridTop - 6) {  // the widget: the part tapped opens its app
    // Fork: the time opens the Timer (there's no Clock app now).
    HomeWidget w = homeWidget();
    bool event = TALL ? y >= w.weatherY + 8 && x >= homeEventX - 12 : y >= w.dateY + 16 && x >= w.colX - 12 && x < homeWeatherX - 12;
    bool sky = y >= 40 && x >= homeWeatherX - 12;
    openApp(event ? APP_CALENDAR : sky ? APP_WEATHER : APP_TIMER);
    return;
  }
  auto apps = homeApps();
  for (int i = 0; i < (int)apps.size(); i++) {
    int cx, cy, w, h;
    if (homeCell(i, cx, cy, w, h) && x >= cx && x < cx + w && y >= cy && y < cy + h) {
      homeFocus = i;
      return openApp(apps[i]);
    }
  }
}

// ---------------------------------------------------------------- quick settings

// Fork (v1.16): no Sleep now (UP and DOWN held, or the auto sleep, still sleep); an icon on each tile.
enum Quick { Q_ROTATION, Q_SOUND, Q_WIFI, Q_CLEAN, Q_SETTINGS, Q_COUNT };

static void quickTile(int i, int &x, int &y, int &w, int &h) {
  int cols = TALL ? 2 : 3;
  w = (W - 32 - (cols - 1) * 12) / cols, h = TALL ? 130 : 112;
  x = 16 + (i % cols) * (w + 12), y = BODY_Y + (TALL ? 120 : 84) + (i / cols) * (h + 12);
  if (i == Q_COUNT - 1) w = W - 16 - x;  // fork: the last tile takes the rest of its row
}

static void drawQuick() {
  char line[80];
  time_t t = time(nullptr);
  if (timeKnown()) tStrftime(line, sizeof line, T(S_FMT_QUICK_TIME), localtime(&t));
  else utf8Copy(line, T(S_TIME_NOT_SET), sizeof line);
  text(24, BODY_Y + 44, &FreeSansBold18pt7b, line);
  if (now.battery)
    snprintf(line, sizeof line, T(S_QUICK_BATTERY), now.percent, T(now.usb ? S_CHARGING_USB : S_ON_BATTERY), now.milliamps);
  else utf8Copy(line, T(S_BATTERY_NOT_FOUND), sizeof line);
  text(24, BODY_Y + (TALL ? 90 : 72), &FreeSans12pt7b, fitted(&FreeSans12pt7b, line, W - 48).c_str());

  for (int i = 0; i < Q_COUNT; i++) {
    const char *label = "", *value = "";
    bool on = false;
    String v;
    switch (i) {
      case Q_ROTATION: label = T(S_Q_ROTATION); on = settings.turn == TURN_AUTO; value = T(on ? S_Q_ROTATION_ON : S_Q_LOCKED); break;
      case Q_SOUND: label = T(S_Q_SOUND); on = settings.sound; value = T(on ? S_ON : S_OFF); break;
      case Q_WIFI:
        label = T(S_Q_WIFI);
        on = netUp();
        v = on ? netName() : String(T(S_Q_TAP_CONNECT));
        value = v.c_str();
        break;
      case Q_CLEAN: label = T(S_Q_CLEAN); value = T(S_Q_FULL_REFRESH); break;
      case Q_SETTINGS: label = T(S_Q_ALL_SETTINGS); value = T(S_Q_OPEN_SETTINGS); break;
    }
    int x, y, w, h;
    quickTile(i, x, y, w, h);
    if (on) canvas->fillRoundRect(x, y, w, h, 18, INK);
    else {
      canvas->drawRoundRect(x, y, w, h, 18, INK);
      canvas->drawRoundRect(x + 1, y + 1, w - 2, h - 2, 17, INK);
    }
    // Fork: the tile's icon, top left, then its name and state under it.
    uint16_t fg = on ? PAPER : INK, bg = on ? INK : PAPER;
    int icx = x + 34, icy = y + (TALL ? 38 : 32), is = 32;
    switch (i) {
      case Q_ROTATION: fdraw::iconRotate(*canvas, icx, icy, is, fg); break;
      case Q_SOUND: fdraw::iconSound(*canvas, icx, icy, is, settings.sound, fg); break;
      case Q_WIFI: fdraw::iconWifi(*canvas, icx, icy, is, fg); break;
      case Q_CLEAN: fdraw::iconClean(*canvas, icx, icy, is, fg); break;
      case Q_SETTINGS: fdraw::iconGear(*canvas, icx, icy, is, fg, bg); break;
    }
    canvas->setTextColor(fg);
    text(x + 18, y + h - 34, &FreeSansBold12pt7b, fitted(&FreeSansBold12pt7b, label, w - 36).c_str());
    text(x + 18, y + h - 12, &FreeSans9pt7b, fitted(&FreeSans9pt7b, value, w - 36).c_str());
    canvas->setTextColor(INK);
  }
  int x, y, w, h;
  quickTile(Q_COUNT - 1, x, y, w, h);
  textCentre(W / 2, min(H - 16, y + h + 40), &FreeSans9pt7b, T(okHint(S_Q_CLOSE)));
}

static void openQuick() {
  if (setupMode) return;
  if (screen == SCREEN_WELCOME) screen = SCREEN_HOME;
  if (screen != SCREEN_QUICK) quickFrom = screen;
  screen = SCREEN_QUICK;
  Serial.println("screen: quick settings");
  render(false);
}

static void closeQuick() {
  screen = quickFrom;
  render(false);
}

static void quickTap(int x, int y) {
  for (int i = 0; i < Q_COUNT; i++) {
    int tx, ty, w, h;
    quickTile(i, tx, ty, w, h);
    if (x < tx || x >= tx + w || y < ty || y >= ty + h) continue;
    switch (i) {
      case Q_ROTATION:
        if (settings.turn == TURN_AUTO) {  // lock it the way it is now
          static const int LOCKED[] = {TURN_LANDSCAPE, TURN_PORTRAIT, TURN_LANDSCAPE_FLIPPED, TURN_PORTRAIT_FLIPPED};
          settings.turn = LOCKED[rotation];
        } else settings.turn = TURN_AUTO;
        settingsSave();
        break;
      case Q_SOUND:
        settings.sound = !settings.sound;
        settingsSave();
        beep(2600, 40);
        break;
      case Q_WIFI: reconnectAsk = true; break;
      case Q_CLEAN: render(true); return;
      case Q_SETTINGS:
        settingsPage = SP_MAIN, listPage = 0;
        openApp(APP_SETTINGS);
        return;
    }
    render(false);
    return;
  }
}
