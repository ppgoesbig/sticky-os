// Part of sticky-os.ino, split out by the fork to keep files readable: Weather: a day's hours.
// Arduino joins the sketch's .ino files in name order after sticky-os.ino, so the
// a01_ ... a11_ prefixes keep the original order (and everything declared above).

// ---------------------------------------------------------------- weather, hour by hour

// Weather -> tap a day (or the sky now, for today): its hours. Fetched when
// asked for (fetchHourly), kept for the session: five days in PSRAM.
static const int HOURLY_DAYS = 5;
static HourlyDay *hourlyCache;          // HOURLY_DAYS, PSRAM; written by the network task under dataLock
static volatile long hourlyAsk;         // the network task fetches this day
static String hourlyError;              // under dataLock: why the last fetch failed
static int hourlyPage;                  // portrait: the page of the list (-1: the one with the hour now)

static const HourlyDay *hourlyFor(long date) {
  if (!hourlyCache) return nullptr;
  for (int i = 0; i < HOURLY_DAYS; i++)
    if (hourlyCache[i].date == date && hourlyCache[i].hours) return &hourlyCache[i];
  return nullptr;
}

// Demo mode: a made-up day, so screenshots show no real place's weather.
static HourlyDay hourlyDemo(long date) {
  HourlyDay d = {};
  d.date = date, d.hours = 24, d.at = time(nullptr);
  int shift = date % 7;
  for (int h = 0; h < 24; h++) {
    float temp = 9 + 5 * sinf((h - 9 - shift * 0.3f) * PI / 12) + shift * 0.4f;
    int rain = h >= 13 + shift % 3 && h <= 18 + shift % 3 ? 20 + (h % 5) * 15 : h < 6 ? 5 : 10;
    d.temp10[h] = lroundf(temp * 10);
    d.rainPct[h] = rain;
    d.rain10[h] = rain >= 50 ? 4 + h % 4 * 3 : 0;
    d.wind10[h] = 80 + (h * 37 + shift * 11) % 120;
    d.code[h] = rain >= 50 ? 61 : rain >= 30 ? 3 : h < 7 || h > 19 ? 0 : 2;
  }
  return d;
}

// Opens a day's hours: shown at once if they're here, else asked for.
static void hourlyOpen(long date) {
  hourlyDate = date;
  hourlyPage = -1;
  bool have = hourlyFor(date) != nullptr;
  if (!demoMode && (!have || time(nullptr) - hourlyFor(date)->at > 3 * 3600)) {  // fresh enough for the session: 3 hours
    xSemaphoreTake(dataLock, portMAX_DELAY);
    hourlyError = "";
    xSemaphoreGive(dataLock);
    hourlyAsk = date;
  }
  Serial.printf("weather: hours of %ld\n", date);
  render(false);
}

// On the network task, between other fetches.
static void serviceHourly() {
  long date = hourlyAsk;
  if (!date) return;
  HourlyDay day;
  String error;
  bool ok = fetchHourly(date, day, error);
  xSemaphoreTake(dataLock, portMAX_DELAY);
  if (ok && hourlyCache) {
    int slot = 0;  // the same day again, else an empty slot, else the oldest
    for (int i = 0; i < HOURLY_DAYS; i++)
      if (hourlyCache[i].date == date || !hourlyCache[i].date) { slot = i; break; }
      else if (hourlyCache[i].at < hourlyCache[slot].at) slot = i;
    hourlyCache[slot] = day;
  }
  hourlyError = ok ? String() : error;
  xSemaphoreGive(dataLock);
  if (hourlyAsk == date) hourlyAsk = 0;
  fetchDone[APP_WEATHER] = true;
}

// The forecast's days that are today or later: the ones the arrows step through.
static int hourlyDayIndex(long date) {
  for (int i = 0; i < weather.days; i++)
    if (weather.dayDate[i] == date) return i;
  return -1;
}
static void hourlyStep(int by) {
  long today = localDate(time(nullptr));
  int i = hourlyDayIndex(hourlyDate) + by;
  if (i < 0 || i >= weather.days || weather.dayDate[i] < today) return;
  hourlyOpen(weather.dayDate[i]);
}

static const int HOURLY_HEAD_H = 64;
static int hourlyBackW() { return TALL ? 104 : 116; }

// The heading: Back, the day and its summary, and the arrows to the next and previous day.
static void hourlyHead(const HourlyDay *d) {
  int y = BODY_Y + 10, bw = hourlyBackW(), ab = 48;
  pillButton(16, y, bw, 48, fitted(&FreeSansBold12pt7b, T(S_BACK), bw - 16).c_str(), false, &FreeSansBold12pt7b);
  long today = localDate(time(nullptr));
  int at = hourlyDayIndex(hourlyDate);
  bool prev = at > 0 && weather.dayDate[at - 1] >= today, next = at >= 0 && at + 1 < weather.days;
  for (int k = 0; k < 2; k++) {  // < and >, drawn faint (one line) where there's no day
    int cx = W - 16 - ab / 2 - (k ? 0 : ab + 12), cy = y + 24;
    bool on = k ? next : prev;
    canvas->drawCircle(cx, cy, ab / 2, INK);
    if (on) canvas->drawCircle(cx, cy, ab / 2 - 1, INK);
    int dir = k ? 1 : -1;
    thickLine(cx - dir * 5, cy - 10, cx + dir * 5, cy, on ? 3 : 1);
    thickLine(cx + dir * 5, cy, cx - dir * 5, cy + 10, on ? 3 : 1);
  }
  struct tm dt = {};
  dt.tm_year = hourlyDate / 10000 - 1900, dt.tm_mon = hourlyDate / 100 % 100 - 1, dt.tm_mday = hourlyDate % 100, dt.tm_hour = 12;
  dt.tm_isdst = -1;
  time_t noon = mktime(&dt);  // so the weekday is worked out
  dt = *localtime(&noon);
  int tx = 16 + bw + 18, tw = W - tx - 2 * ab - 40;
  float hi = -1e9, lo = 1e9;  // the day's high and low, from its hours
  for (int h = 0; d && h < d->hours; h++)
    if (d->temp10[h] != INT16_MIN) hi = max(hi, d->temp10[h] / 10.0f), lo = min(lo, d->temp10[h] / 10.0f);
  // "High 7°  Low 0°" (the fonts have no degree sign: tempText draws a ring). In
  // landscape beside the day, whose name is shortened to make room; in portrait on a
  // line of its own under it.
  const GFXfont *f = &FreeSansBold12pt7b;
  int hiLoW = 0;
  if (hi >= lo) {
    char n[2][8];
    snprintf(n[0], sizeof n[0], "%d", wholeTemp(shownTemp(hi)));
    snprintf(n[1], sizeof n[1], "%d", wholeTemp(shownTemp(lo)));
    hiLoW = textW(f, T(S_HOURS_HIGH)) + textW(f, n[0]) + 20 + 24 + textW(f, T(S_HOURS_LOW)) + textW(f, n[1]) + 20;  // each with its degree ring
  }
  char title[64];
  for (int form = 0; form < 2; form++) {
    if (hourlyDate == today) tStrftime(title, sizeof title, TALL || form ? T(S_TODAY) : T(S_HOURS_TODAY_DATE), &dt);
    else tStrftime(title, sizeof title, TALL ? "%A" : form ? T(S_FMT_DAY_DATE) : T(S_FMT_WEEKDAY_DATE), &dt);
    if (TALL || !hiLoW || textW(&FreeSansBold18pt7b, title) + 26 + hiLoW <= tw - 30) break;
  }
  text(tx, y + 34, &FreeSansBold18pt7b, fitted(&FreeSansBold18pt7b, title, tw).c_str());
  if (!hiLoW) return;
  int x = tx + textW(&FreeSansBold18pt7b, title) + 26, ly = y + 32;
  if (TALL) x = 20, ly = BODY_Y + HOURLY_HEAD_H + 18;
  else if (x + hiLoW > tx + tw - 30) return;  // no room even so
  text(x, ly, f, T(S_HOURS_HIGH));
  x = tempText(canvas->getCursorX(), ly, f, shownTemp(hi), 0, "", 4) + 24;
  text(x, ly, f, T(S_HOURS_LOW));
  tempText(canvas->getCursorX(), ly, f, shownTemp(lo), 0, "", 4);
}

// Portrait puts the day's high and low on a line of their own: the list starts under it.
static int hourlyHiLoH() { return TALL ? 30 : 0; }

static float hourTemp(const HourlyDay &d, int h) { return d.temp10[h] == INT16_MIN ? NAN : shownTemp(d.temp10[h] / 10.0f); }

// Landscape: the day as a chart. The temperature as a line, its value
// every three hours; the chance of rain as bars under it (filled when rain
// is expected, at least 0.1 mm); the sky, the hour and the wind beneath.
static void hourlyChart(const HourlyDay &d) {
  int left = 52, right = W - 20, n = d.hours, colW = (right - left) / n;
  right = left + colW * n;
  int t0 = BODY_Y + HOURLY_HEAD_H + 46, t1 = t0 + 118;   // the temperature line
  int r0 = t1 + 24, r1 = r0 + 50;                        // the rain bars
  float lo = 1e9, hi = -1e9;
  for (int h = 0; h < n; h++)
    if (!isnan(hourTemp(d, h))) lo = min(lo, hourTemp(d, h)), hi = max(hi, hourTemp(d, h));
  if (lo > hi) lo = 0, hi = 1;
  if (hi - lo < 4) lo -= (4 - (hi - lo)) / 2, hi = lo + 4;
  auto px = [&](int h) { return left + h * colW + colW / 2; };
  auto py = [&](float v) { return t1 - (int)((v - lo) * (t1 - t0) / (hi - lo)); };
  char v[16];
  // The scale at the left, and faint lines across.
  for (int k = 0; k < 2; k++) {
    float val = k ? hi : lo;
    snprintf(v, sizeof v, "%d", wholeTemp(val));
    textRight(left - 10, py(val) + 6, &FreeSans9pt7b, v);
    for (int x = left; x < right; x += 6) canvas->drawPixel(x, py(val), INK);
  }
  // Now, on today: a dashed line at the hour.
  time_t nowT = time(nullptr);
  struct tm tmNow = *localtime(&nowT);
  if (d.date == localDate(nowT)) {
    int x = left + tmNow.tm_hour * colW + tmNow.tm_min * colW / 60;
    for (int y = t0 - 30; y < r1; y += 8) canvas->drawFastVLine(x, y, 4, INK), canvas->drawFastVLine(x + 1, y, 4, INK);
    textCentre(x, t0 - 34, &FreeSansBold9pt7b, T(S_HOURS_NOW));
  }
  // The line, a dot on each hour, the value every third.
  for (int h = 0; h + 1 < n; h++)
    if (!isnan(hourTemp(d, h)) && !isnan(hourTemp(d, h + 1))) thickLine(px(h), py(hourTemp(d, h)), px(h + 1), py(hourTemp(d, h + 1)), 3);
  for (int h = 0; h < n; h++) {
    if (isnan(hourTemp(d, h))) continue;
    canvas->fillCircle(px(h), py(hourTemp(d, h)), h % 3 ? 2 : 5, INK);
    if (h % 3) continue;
    snprintf(v, sizeof v, "%d", wholeTemp(hourTemp(d, h)));
    textCentre(px(h), py(hourTemp(d, h)) - 12, &FreeSansBold12pt7b, v);
  }
  // Rain: the chance as a bar; filled when some is expected.
  canvas->drawFastHLine(left, r1, right - left, INK);
  text(4, r1 - 18, &FreeSans9pt7b, T(S_HOURS_RAIN));
  for (int h = 0; h < n; h++) {
    if (d.rainPct[h] <= 0) continue;
    int bh = max(2, d.rainPct[h] * (r1 - r0) / 100), bx = left + h * colW + 3, bw = colW - 6;
    if (d.rain10[h] >= 1) canvas->fillRect(bx, r1 - bh, bw, bh, INK);
    else canvas->drawRect(bx, r1 - bh, bw, bh, INK), canvas->drawRect(bx + 1, r1 - bh + 1, bw - 2, bh - 1, INK);
  }
  for (int h = 0; h < n; h += 3) {  // the busiest chance of each three hours, over its bars
    int most = -1;
    for (int k = h; k < h + 3 && k < n; k++) most = max(most, (int)d.rainPct[k]);
    if (most < 20) continue;
    snprintf(v, sizeof v, "%d%%", most);
    textCentre(px(h) + colW, r0 - 2, &FreeSans9pt7b, v);
  }
  // The sky, the hour and the wind, every three hours.
  int sy = r1 + 26, hy = r1 + 70, wy = r1 + 94;
  for (int h = 0; h < n; h += 3) {
    int cx = px(h) + colW;  // centred on the three hours
    skyIcon(cx, sy, 34, d.code[h + 1 < n ? h + 1 : h]);
    snprintf(v, sizeof v, "%02d:00", h);
    textCentre(cx, hy, &FreeSansBold9pt7b, v);
    snprintf(v, sizeof v, "%d", (d.wind10[h] + 5) / 10);
    textCentre(cx, wy, &FreeSans9pt7b, v);
  }
  text(4, wy, &FreeSans9pt7b, T(S_KMH));
  for (int h = 3; h < n; h += 3) canvas->drawFastVLine(left + h * colW, r1 + 6, wy - r1 - 4, INK);
}

// Portrait: a row for each hour, a page at a time (swipe up and down).
static const int HOURLY_ROW = 50;
static int hourlyRowsPerPage() { return (H - BODY_Y - HOURLY_HEAD_H - hourlyHiLoH() - 60) / HOURLY_ROW; }
static int hourlyPages(const HourlyDay &d) { return (d.hours + hourlyRowsPerPage() - 1) / hourlyRowsPerPage(); }

static void hourlyList(const HourlyDay &d) {
  int per = hourlyRowsPerPage(), pages = hourlyPages(d);
  time_t nowT = time(nullptr);
  int nowHour = d.date == localDate(nowT) ? localtime(&nowT)->tm_hour : -1;
  if (hourlyPage < 0) hourlyPage = nowHour >= 0 ? nowHour / per : 0;
  hourlyPage = constrain(hourlyPage, 0, pages - 1);
  int top = BODY_Y + HOURLY_HEAD_H + hourlyHiLoH() + 22;
  // The column headings.
  text(20, top + 4, &FreeSans9pt7b, T(S_HOURS_HOUR));
  text(176, top + 4, &FreeSans9pt7b, T(S_HOURS_TEMP));
  text(276, top + 4, &FreeSans9pt7b, T(S_HOURS_RAIN));
  textRight(W - 20, top + 4, &FreeSans9pt7b, T(S_HOURS_WIND));
  canvas->drawFastHLine(20, top + 14, W - 40, INK);
  char v[24];
  for (int row = 0; row < per; row++) {
    int h = hourlyPage * per + row;
    if (h >= d.hours) break;
    int y = top + 18 + row * HOURLY_ROW, cy = y + HOURLY_ROW / 2;
    if (h == nowHour) canvas->fillRoundRect(12, y + 8, 5, HOURLY_ROW - 16, 2, INK);  // the hour now
    snprintf(v, sizeof v, "%02d:00", h);
    text(26, cy + 8, h == nowHour ? &FreeSansBold12pt7b : &FreeSans12pt7b, v);
    skyIcon(136, cy, 40, d.code[h]);
    if (!isnan(hourTemp(d, h))) tempText(176, cy + 10, &FreeSansBold18pt7b, hourTemp(d, h), 0, "", 4);
    if (d.rainPct[h] >= 0) {
      snprintf(v, sizeof v, "%d%%", d.rainPct[h]);
      text(276, cy + (d.rain10[h] ? 0 : 8), &FreeSansBold12pt7b, v);
    }
    if (d.rain10[h]) {
      snprintf(v, sizeof v, "%d.%d mm", d.rain10[h] / 10, d.rain10[h] % 10);
      text(276, cy + 22, &FreeSans9pt7b, v);
    }
    snprintf(v, sizeof v, "%d", (d.wind10[h] + 5) / 10);
    textRight(W - 20, cy + 8, &FreeSans12pt7b, v);
    if (row + 1 < per && h + 1 < d.hours) canvas->drawFastHLine(26, y + HOURLY_ROW - 1, W - 46, INK);
  }
  snprintf(v, sizeof v, "%d / %d", hourlyPage + 1, pages);
  String foot = String(v) + "   " + T(hourlyPage + 1 < pages ? S_HOURS_LATER : S_HOURS_EARLIER);
  textCentre(W / 2, H - 14, &FreeSans9pt7b, foot.c_str());
}

static void drawHourly() {
  HourlyDay demo;
  const HourlyDay *d = demoMode ? (demo = hourlyDemo(hourlyDate), &demo) : hourlyFor(hourlyDate);
  hourlyHead(d);
  if (!d) {
    bool asking = hourlyAsk == hourlyDate;
    textCentre(W / 2, H / 2, &FreeSansBold18pt7b, T(asking ? S_HOURS_FETCHING : netUp() ? S_HOURS_NONE : S_HOURS_NO_WIFI));
    if (!asking) failureLine(H / 2 + 44, hourlyError);
    if (!asking) textCentre(W / 2, H / 2 + 84, &FreeSans12pt7b, T(okHint(S_HOURS_BACK)));
    return;
  }
  if (TALL) hourlyList(*d);
  else hourlyChart(*d);
  if (!demoMode && hourlyError.length()) {  // a refresh failed: the hours shown are older
    String why = TF(S_CAL_NOT_UPDATED, hourlyError.c_str());
    textCentre(W / 2, BODY_Y + HOURLY_HEAD_H + hourlyHiLoH() + 14, &FreeSans9pt7b, fitted(&FreeSans9pt7b, why, W - 40).c_str());
  }
}

// A tap with a day's hours open: Back, or the arrows.
static void hourlyTap(int x, int y) {
  if (y > BODY_Y + HOURLY_HEAD_H + 4) return;
  if (x < 16 + hourlyBackW() + 10) {
    hourlyDate = 0;
    return render(false);
  }
  if (x > W - 16 - 48 - 6) return hourlyStep(1);
  if (x > W - 16 - 2 * 48 - 24) return hourlyStep(-1);
}

// Sideways: the next or previous day. Up and down: the list's pages in
// portrait; down closes the chart in landscape.
static void hourlySwipe(int dx, int dy) {
  if (abs(dx) > abs(dy)) return hourlyStep(dx < 0 ? 1 : -1);
  HourlyDay demo;
  const HourlyDay *d = demoMode ? (demo = hourlyDemo(hourlyDate), &demo) : hourlyFor(hourlyDate);
  if (TALL && d) {
    int before = hourlyPage, pages = hourlyPages(*d);
    if (dy > 0 && hourlyPage == 0) {
      hourlyDate = 0;
      return render(false);
    }
    hourlyPage = constrain(hourlyPage + (dy < 0 ? 1 : -1), 0, pages - 1);
    if (hourlyPage != before) render(false);
    return;
  }
  if (dy > 0) {
    hourlyDate = 0;
    render(false);
  }
}

// A tap on the Weather app's own screen: a day opens its hours (the sky now: today's).
static bool weatherTap(int x, int y) {
  if (!weather.ok) return false;
  for (int i = 0; i < weatherDayHits; i++)
    if (x >= weatherDayHit[i].x && x < weatherDayHit[i].x + weatherDayHit[i].w && y >= weatherDayHit[i].y && y < weatherDayHit[i].y + weatherDayHit[i].h) {
      hourlyOpen(weatherDayHit[i].date);
      return true;
    }
  return false;
}
