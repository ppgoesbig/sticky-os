// Part of sticky-os.ino, split out by the fork to keep files readable: The Calendar app.
// Arduino joins the sketch's .ino files in name order after sticky-os.ino, so the
// a01_ ... a11_ prefixes keep the original order (and everything declared above).

// ---------------------------------------------------------------- calendar

// Read only, and made to be read from across the room: a card with what's
// on now or next, the week with a dot under the busy days, then the agenda,
// a heading for each day (with its weather) and a row for each event.
// Events come from InfluxDB; they are added on the phone.
static int calMode = CM_VIEW;
static PsVec<CalHit> calHits;        // what was drawn where, for taps (PSRAM: each holds a copy of its event)
static CalEvent calOpen;             // the event shown in full
static int calPages = 1;
static int calStripPage[7];          // the agenda page each day of the strip starts on; -1: nothing that day
static int calStripX, calStripY, calStripW;  // where the strip was drawn
static const int CAL_STRIP_H = 66;

static time_t dayStart(time_t t) {
  struct tm tm = *localtime(&t);
  tm.tm_hour = tm.tm_min = tm.tm_sec = 0;
  tm.tm_isdst = -1;
  return mktime(&tm);
}
static time_t addDays(time_t day, int n) {
  struct tm tm = *localtime(&day);
  tm.tm_mday += n;
  tm.tm_hour = tm.tm_min = tm.tm_sec = 0;
  tm.tm_isdst = -1;
  return mktime(&tm);
}
static time_t calToday() { return dayStart(time(nullptr)); }
static time_t weekStart(time_t day) { return addDays(day, -((localtime(&day)->tm_wday + 6) % 7)); }  // Monday
static uint32_t eventEnd(const CalEvent &e) { return e.allDay ? max<uint32_t>(e.end, e.start + 86400) : max<uint32_t>(e.end, e.start + 60); }
static bool onDay(const CalEvent &e, time_t day, time_t next) { return (time_t)e.start < next && (time_t)eventEnd(e) > day; }

static void timeRange(const CalEvent &e, char *out, size_t size) {
  if (e.allDay) {
    utf8Copy(out, T(S_CAL_ALL_DAY), size);
    return;
  }
  time_t s = e.start, en = e.end;
  char a[12], b[12];  // fork: room for "12:30 PM"
  tStrftime(a, sizeof a, "%H:%M", localtime(&s));
  tStrftime(b, sizeof b, "%H:%M", localtime(&en));
  snprintf(out, size, "%s - %s", a, b);
}

// "25 min", "2 h 5 min", "3 h"
static String calDuration(long seconds) {
  long m = max(1L, (seconds + 59) / 60);
  if (m < 60) return TF(S_CAL_MIN, m);
  return TF(S_CAL_H, m / 60) + (m % 60 ? " " + TF(S_CAL_MIN, m % 60) : String());
}

// Fork: a button's words, centred at cx, cy and kept inside its width w: in `f`,
// else small on up to two lines, the last cut short if it must be.
static void buttonLabel(int cx, int cy, int w, const char *label, const GFXfont *f) {
  const GFXfont *small = &FreeSansBold9pt7b;
  int room = w - 20;
  if (textW(f, label) <= room) return textCentre(cx, cy + 8, f, label);
  std::vector<String> lines = wrapped(small, label, room);
  if (lines.size() > 2) lines[1] = fitted(small, lines[1] + " " + lines[2], room), lines.resize(2);
  int n = lines.size();
  for (int k = 0; k < n; k++) textCentre(cx, cy + 6 + (2 * k + 1 - n) * 11, small, lines[k].c_str());
}

static void pillButton(int x, int y, int w, int h, const char *label, bool filled, const GFXfont *f) {
  if (filled) canvas->fillRoundRect(x, y, w, h, min(h / 2, 20), INK);
  else {
    canvas->drawRoundRect(x, y, w, h, min(h / 2, 20), INK);
    canvas->drawRoundRect(x + 1, y + 1, w - 2, h - 2, min(h / 2, 20) - 1, INK);
  }
  canvas->setTextColor(filled ? PAPER : INK);
  buttonLabel(x + w / 2, y + h / 2, w, label, f);
  canvas->setTextColor(INK);
}

// The card: what's on now (and until when), or what's next (and how long
// until it), in large white type on black.
static void calCard(int x, int y, int w, int h, const CalList &all) {
  canvas->fillRoundRect(x, y, w, h, 14, INK);
  canvas->setTextColor(PAPER);
  time_t now = time(nullptr), today = calToday(), tomorrow = addDays(today, 1);
  const CalEvent *cur = nullptr, *next = nullptr;
  for (const CalEvent &e : all) {
    if (e.allDay) continue;
    if (!cur && (time_t)e.start <= now && (time_t)e.end > now) cur = &e;
    if (!next && (time_t)e.start > now) next = &e;
  }
  const CalEvent *shown = cur ? cur : next;
  String label, aside, last, then;  // then: the next event's start, after `last` (", then 16:00")
  char hm[12], line[48];
  if (cur) {
    time_t end = cur->end;
    tStrftime(hm, sizeof hm, "%H:%M", localtime(&end));
    label = T(S_CAL_NOW);
    aside = TF(S_CAL_UNTIL, hm);
    last = TF(S_CAL_LEFT, calDuration(cur->end - now).c_str());
    if (next && (time_t)next->start < tomorrow) {
      time_t s = next->start;
      tStrftime(hm, sizeof hm, "%H:%M", localtime(&s));
      then = TF(S_CAL_THEN, hm);
    }
  } else if (next && (time_t)next->start < tomorrow) {
    time_t s = next->start;
    tStrftime(hm, sizeof hm, "%H:%M", localtime(&s));
    label = TF(S_CAL_FREE_UNTIL, hm);
    aside = TF(S_CAL_IN, calDuration(next->start - now).c_str());
    timeRange(*next, line, sizeof line);
    last = line;
  } else if (next) {
    time_t s = next->start;
    label = T(S_CAL_NOTHING_ELSE_TODAY_CAPS);
    tStrftime(line, sizeof line, T((time_t)next->start < addDays(today, 2) ? S_CAL_TOMORROW_AT : S_FMT_DAY_DATE_TIME), localtime(&s));
    last = line;
  } else {
    label = T(calendarOk ? S_CAL_NOTHING_COMING_CAPS : S_CAL_CAPS);
  }
  const int pad = 18;
  int ty = y + 72;
  text(x + pad, y + 30, &FreeSansBold9pt7b, label.c_str());
  if (aside.length()) {  // beside the label when it fits, else under it
    if (textW(&FreeSansBold9pt7b, label.c_str()) + textW(&FreeSansBold12pt7b, aside.c_str()) + 2 * pad + 16 <= w)
      textRight(x + w - pad, y + 31, &FreeSansBold12pt7b, aside.c_str());
    else text(x + pad, y + 58, &FreeSansBold12pt7b, aside.c_str()), ty = y + 100;
  }
  String title = shown ? (shown->title[0] ? String(shown->title) : String(T(S_CAL_NO_TITLE)))
                       : String(T(calendarOk ? S_CAL_FREE : netUp() ? S_CAL_NO_CALENDAR : S_CAL_NO_WIFI));
  if (!shown && !calendarOk && calendarError.length()) last = calendarError;
  int lines = h >= 150 ? 2 : 1;
  std::vector<String> words = wrapped(&FreeSansBold18pt7b, title, w - 2 * pad);
  for (int i = 0; i < lines && i < (int)words.size(); i++) {
    String s = i == lines - 1 && (int)words.size() > lines ? fitted(&FreeSansBold18pt7b, words[i] + "...", w - 2 * pad) : words[i];
    text(x + pad, ty, &FreeSansBold18pt7b, s.c_str());
    ty += 40;
  }
  if (last.length()) {
    // "1 h 5 min left, then 23:00" is too wide for the narrow card in
    // landscape: the "then" goes on a line of its own when there's room, or
    // the line gets the smaller type, before anything is cut.
    int ly = min(ty - 6, y + h - 16), lw = w - 2 * pad;
    String whole = then.length() ? last + ", " + then : last;
    if (textW(&FreeSans12pt7b, whole.c_str()) <= lw) text(x + pad, ly, &FreeSans12pt7b, whole.c_str());
    else if (then.length() && ly + 28 <= y + h - 12) {
      text(x + pad, ly, &FreeSans12pt7b, fitted(&FreeSans12pt7b, last + ",", lw).c_str());
      text(x + pad, ly + 28, &FreeSans12pt7b, fitted(&FreeSans12pt7b, then, lw).c_str());
    } else text(x + pad, ly, &FreeSans9pt7b, fitted(&FreeSans9pt7b, whole, lw).c_str());
  }
  canvas->setTextColor(INK);
  if (shown) calHits.push_back({(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, *shown});
}

// The week, Monday first: today in a black circle, a dot under days with events.
static void calStrip(int x, int y, int w, const CalList &all) {
  calStripX = x, calStripY = y, calStripW = w;
  time_t today = calToday(), first = weekStart(today);

  int cw = w / 7;
  for (int i = 0; i < 7; i++) {
    time_t d = addDays(first, i), next = addDays(first, i + 1);
    int cx = x + i * cw + cw / 2, cy = y + 38;
    char num[4];
    textCentre(cx, y + 14, &FreeSans9pt7b, TItem(S_DAYS_INITIAL, i).c_str());
    snprintf(num, sizeof num, "%d", localtime(&d)->tm_mday);
    bool narrow = cw < 52;  // the left panel in landscape: smaller numbers, so they don't touch
    if (d == today) canvas->fillCircle(cx, cy, narrow ? 15 : 17, INK);
    canvas->setTextColor(d == today ? PAPER : INK);
    textCentre(cx, cy + (narrow ? 6 : 8), narrow ? &FreeSansBold9pt7b : &FreeSansBold12pt7b, num);
    canvas->setTextColor(INK);
    for (const CalEvent &e : all)
      if (onDay(e, d, next) && eventEnd(e) > (uint32_t)time(nullptr)) {
        canvas->fillCircle(cx, y + 62, 3, INK);
        break;
      }
  }
}

// The agenda between top and bottom, from x to right: the coming events,
// a heading for each day with its weather, today always first (with
// "Nothing else today" at its end). It is cut into pages.
static void calAgenda(int x, int right, int top, int bottom, const CalList &all) {
  struct Line {
    int kind;  // 0 heading, 1 event, 2 "Nothing else today"
    time_t day;
    const CalEvent *e;
  };
  time_t now = time(nullptr), today = calToday();
  std::vector<Line> lines;
  lines.push_back({0, today, nullptr});
  time_t lastDay = today;
  bool endedToday = false;
  for (const CalEvent &e : all) {
    if (eventEnd(e) <= (uint32_t)now || e.start > now + 60 * 86400) continue;
    time_t day = max(dayStart(e.start), today);
    if (day != lastDay) {
      if (lastDay == today) lines.push_back({2, today, nullptr}), endedToday = true;
      lines.push_back({0, day, nullptr});
      lastDay = day;
    }
    lines.push_back({1, day, &e});
  }
  if (!endedToday) lines.push_back({2, today, nullptr});

  const int HEAD = 54, ROW = 48, NOTE = 44;
  auto height = [&](const Line &l) { return l.kind == 0 ? HEAD : l.kind == 1 ? ROW : NOTE; };
  for (int &p : calStripPage) p = -1;
  time_t week = weekStart(today);
  int pages = 1;
  for (int pass = 0; pass < 2; pass++) {
    int page = 0, y = top;
    time_t heading = 0;
    for (size_t i = 0; i < lines.size(); i++) {
      const Line &l = lines[i];
      int need = height(l) + (l.kind == 0 && i + 1 < lines.size() ? height(lines[i + 1]) : 0);
      bool newPage = y + need > bottom;
      if (newPage) page++, y = top;
      bool draw = pass == 1 && page == calendarPage;
      if (l.kind == 0) heading = l.day;
      if (pass == 0 && l.kind == 0) {
        int col = (l.day - week + 3600) / 86400;
        if (col >= 0 && col < 7 && calStripPage[col] < 0) calStripPage[col] = page;
      }
      if (newPage && l.kind != 0) {  // a day carried over: its heading again
        if (draw) {
          struct tm d = *localtime(&heading);
          char head[64];
          tStrftime(head, sizeof head, T(S_CAL_MORE), &d);
          text(x, y + 34, &FreeSansBold12pt7b, fitted(&FreeSansBold12pt7b, head, right - x).c_str());
          canvas->drawFastHLine(x, y + 44, right - x, INK);
        }
        y += HEAD;
      }
      if (draw && l.kind == 0) {
        struct tm d = *localtime(&l.day);
        char head[72], date[40];
        tStrftime(date, sizeof date, T(S_FMT_DAY_DATE), &d);
        if (l.day == today) snprintf(head, sizeof head, T(S_CAL_TODAY_DATE), date);
        else if (l.day == addDays(today, 1)) snprintf(head, sizeof head, T(S_CAL_TOMORROW_DATE), date);
        else tStrftime(head, sizeof head, T(S_FMT_WEEKDAY_DATE), &d);
        int textEnd = right;
        int w = weather.ok ? weatherDayIndex(weather, l.day + 12 * 3600) : -1;  // the forecast for that date, if it has one
        if (w >= 0) {
          char temps[16];
          snprintf(temps, sizeof temps, "%d / %d", wholeTemp(shownTemp(weather.dayMax[w])), wholeTemp(shownTemp(weather.dayMin[w])));
          textRight(right, y + 34, &FreeSans12pt7b, temps);
          textEnd = right - textW(&FreeSans12pt7b, temps) - 12;
          skyIcon(textEnd - 16, y + 25, 30, weather.dayCode[w]);
          textEnd -= 40;
        }
        text(x, y + 34, &FreeSansBold12pt7b, fitted(&FreeSansBold12pt7b, head, textEnd - x - 8).c_str());
        canvas->drawFastHLine(x, y + 44, right - x, INK);
        canvas->drawFastHLine(x, y + 45, right - x, INK);
      } else if (draw && l.kind == 1) {
        const CalEvent &e = *l.e;
        char when[40];
        timeRange(e, when, sizeof when);
        if (!e.allDay) when[5] = 0;  // the start (HH:MM); the end is in the detail
        bool on = !e.allDay && (time_t)e.start <= now;
        if (on) canvas->fillRoundRect(x, y + 10, 5, 28, 2, INK);  // on now
        const GFXfont *wf = e.allDay ? &FreeSans9pt7b : &FreeSans12pt7b;
        text(x + 14, y + 32, wf, when);
        int tx = max(x + 100, x + 14 + textW(wf, when) + 10);  // "All day" can be longer in other languages
        text(tx, y + 32, &FreeSansBold12pt7b, fitted(&FreeSansBold12pt7b, e.title[0] ? String(e.title) : String(T(S_CAL_NO_TITLE)), right - tx).c_str());
        calHits.push_back({(int16_t)x, (int16_t)y, (int16_t)(right - x), (int16_t)ROW, e});
      } else if (draw && l.kind == 2) {
        text(x + 14, y + 30, &FreeSans12pt7b, T(S_CAL_NOTHING_ELSE_TODAY));
      }
      y += height(l);
    }
    pages = page + 1;
    calendarPage = constrain(calendarPage, 0, pages - 1);
  }
  calPages = pages;
  if (pages > 1) {
    char line[64];
    snprintf(line, sizeof line, T(S_PAGE_MORE), calendarPage + 1, pages);
    if (calendarPage == pages - 1) snprintf(line, sizeof line, T(S_PAGE_N), calendarPage + 1, pages);
    textRight(right, H - 10, &FreeSans9pt7b, line);
  }
}

static void drawCalendarView() {
  if (!timeKnown()) {
    textCentre(W / 2, H / 2 - 10, &FreeSansBold18pt7b, T(netUp() ? S_CLOCK_SETTING_TIME : S_CAL_NO_TIME));
    textCentre(W / 2, H / 2 + 40, &FreeSans12pt7b, T(S_CAL_NEEDS_DATE));
    return;
  }
  const CalList &all = events;
  if (TALL) {
    calCard(12, BODY_Y + 12, W - 24, 118, all);
    calStrip(12, BODY_Y + 142, W - 24, all);
    canvas->drawFastHLine(12, BODY_Y + 142 + CAL_STRIP_H + 6, W - 24, INK);
    calAgenda(20, W - 20, BODY_Y + 142 + CAL_STRIP_H + 10, H - 30, all);
  } else {
    const int panel = 300;
    calCard(12, BODY_Y + 12, panel - 12, 190, all);
    calStrip(12, BODY_Y + 216, panel - 12, all);
    canvas->drawFastVLine(panel + 14, BODY_Y + 12, H - BODY_Y - 24, INK);
    calAgenda(panel + 34, W - 20, BODY_Y + 2, H - 30, all);
  }
  if (calendarOk && calendarError.length()) {
    String why = TF(S_CAL_NOT_UPDATED, calendarError.c_str());
    if (TALL) {  // beside the page count, when there is one
      int room = W - 24;
      if (calPages > 1) room -= textW(&FreeSans9pt7b, TF(S_PAGE_MORE, 99, 99).c_str()) + 12;
      text(12, H - 10, &FreeSans9pt7b, fitted(&FreeSans9pt7b, why, room).c_str());
    } else {  // the left panel's foot, up to three lines
      std::vector<String> lines = wrapped(&FreeSans9pt7b, why, 300 - 24);
      int n = min(3, (int)lines.size());
      for (int i = 0; i < n; i++) {
        String l = i == n - 1 && (int)lines.size() > n ? fitted(&FreeSans9pt7b, lines[i] + "...", 300 - 24) : lines[i];
        text(12, H - 10 - (n - 1 - i) * 20, &FreeSans9pt7b, l.c_str());
      }
    }
  }
}

// ---- one event, full screen

static const int CAL_BUTTON_H = 64;

static void calDrawDetail() {
  const CalEvent &e = calOpen;
  int y = BODY_Y + 20, width = W - 48;
  std::vector<String> lines = wrapped(&FreeSansBold18pt7b, e.title[0] ? String(e.title) : String(T(S_CAL_NO_TITLE)), width);
  for (int i = 0; i < (int)lines.size() && i < 4; i++) {
    text(24, y + 34, &FreeSansBold18pt7b, i == 3 && lines.size() > 4 ? (lines[i] + "...").c_str() : lines[i].c_str());
    y += 44;
  }
  y += 16;
  char line[80], when[80];
  time_t s = e.start, en = e.allDay ? eventEnd(e) - 1 : e.end;
  struct tm st = *localtime(&s), et = *localtime(&en);
  tStrftime(line, sizeof line, T(S_FMT_DATE_LONG), &st);
  text(24, y + 26, &FreeSans12pt7b, line);
  y += 40;
  bool sameDay = st.tm_yday == et.tm_yday && st.tm_year == et.tm_year;
  char from[12], to[48];
  tStrftime(from, sizeof from, "%H:%M", &st);
  tStrftime(to, sizeof to, T(e.allDay ? S_FMT_DAY_DATE : S_FMT_DAY_DATE_HM), &et);
  if (sameDay) timeRange(e, when, sizeof when);
  else if (e.allDay) snprintf(when, sizeof when, T(S_CAL_ALL_DAY_UNTIL), to);
  else snprintf(when, sizeof when, T(S_CAL_TIME_UNTIL), from, to);
  text(24, y + 26, &FreeSansBold12pt7b, when);
  y += 40;
  if (e.where[0])
    for (const String &l : wrapped(&FreeSans12pt7b, String(e.where), width)) {
      if (y > H - CAL_BUTTON_H - 70) break;
      text(24, y + 26, &FreeSans12pt7b, l.c_str());
      y += 32;
    }
  String label = calLabel(e.src);  // which calendar, when the links have labels
  if (label.length() && y <= H - CAL_BUTTON_H - 70) text(24, y + 26, &FreeSans9pt7b, fitted(&FreeSans9pt7b, TF(S_CAL_WHICH, label.c_str()), width).c_str());
  pillButton(24, H - CAL_BUTTON_H - 16, W - 48, CAL_BUTTON_H, T(S_BACK), false, &FreeSansBold12pt7b);
}

// ---- taps, swipes and OK

static void drawCalendar() {
  calHits.clear();
  if (!calendarConfigured())
    return drawSetupHint(T(S_CAL_SETUP_TITLE), T(S_CAL_SETUP));
  if (calMode == CM_DETAIL) return calDrawDetail();
  drawCalendarView();
}

static void calendarTap(int x, int y) {
  if (calMode == CM_DETAIL) {  // the Back button
    if (y < H - CAL_BUTTON_H - 24) return;
    calMode = CM_VIEW;
    return render(false);
  }
  for (const CalHit &h : calHits)
    if (x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h) {
      calOpen = h.e;
      calMode = CM_DETAIL;
      return render(false);
    }
  if (y >= calStripY && y < calStripY + CAL_STRIP_H && x >= calStripX && x < calStripX + calStripW) {  // a day: its page
    int col = (x - calStripX) * 7 / calStripW;
    for (int c = col; c < 7; c++)  // nothing that day: the next day that has something
      if (calStripPage[c] >= 0) {
        if (calendarPage == calStripPage[c]) return;
        calendarPage = calStripPage[c];
        return render(false);
      }
  }
}

// Up and down turn the agenda's pages; any swipe closes an open event.
static bool calendarSwipe(int dx, int dy) {
  if (calMode == CM_DETAIL) {
    if (abs(dx) > abs(dy)) return false;  // sideways: the next app, as everywhere
    calMode = CM_VIEW;
    render(false);
    return true;
  }
  if (abs(dx) > abs(dy)) return false;
  int before = calendarPage;
  calendarPage = constrain(calendarPage + (dy < 0 ? 1 : -1), 0, max(0, calPages - 1));
  if (calendarPage != before) render(false);
  return true;
}

// OK: back to the first page (and out of an open event), and read the calendars again.
static void calendarAction() {
  calMode = CM_VIEW;
  calendarPage = 0;
  fetchFor(APP_CALENDAR, true);
  render(false);
}
