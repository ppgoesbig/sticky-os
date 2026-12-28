// Fork: the Today app: what's on now in Today Timer, how many minutes are left, and the day as a bar.
// today.h asks its screens server; todayplan.h (plain C++, tested on a computer) works out what's on from the board's
// own clock, so the minutes go on counting without WiFi; today_draw.h draws it.
//
// The day is read every TODAY_EVERY_S while the app is on screen. The first time, it shows a code: typed into Today
// Timer (its screen button), it links the board. Unlinked there, the board shows a new one.
//
//   tap Done, then again        marks the block on now as done, on every device
//   tap anywhere else, or OK    read it again now
//   UP / DOWN, sideways swipes  the next app, as everywhere

static const int TODAY_EVERY_S = 60;
static const int TODAY_CODE_EVERY_S = 5;       // with a code on screen: has it been typed in?
static const uint32_t TODAY_ARMED_MS = 6000;   // how long Done waits for its second tap

static dayplan::Day *todayDay;  // PSRAM: [0] the day on screen, under dataLock; [1] the network task's own
static time_t todayAt;          // when the server last answered, 0 for not yet; under dataLock
static String todayError;       // why the last try failed, "" when it worked; under dataLock
static TodayLink todayLink;     // the code on screen; under dataLock
static char todayFinish[40];    // the block Done was pressed for, until the server has answered; under dataLock
static uint32_t todayArmed;     // millis() of Done's first tap, 0 for none
static bool todayDemoOn;

static void todayBegin() {
  todayDay = (dayplan::Day *)heap_caps_calloc(2, sizeof(dayplan::Day), MALLOC_CAP_SPIRAM);
  if (!todayDay) todayDay = (dayplan::Day *)calloc(2, sizeof(dayplan::Day));
}

static bool todayFresh() {
  if (todayDemoOn || !todayDay) return true;
  xSemaphoreTake(dataLock, portMAX_DELAY);
  bool fresh = todayLinked() ? todayAt && time(nullptr) - todayAt < TODAY_EVERY_S : todayLink.code[0] && (int32_t)(todayLink.until - millis()) > 0;
  xSemaphoreGive(dataLock);
  return fresh;
}

// The board's clock as the day counts it: the date, and the minutes since midnight.
static double todayMinute(char date[12]) {
  time_t t = time(nullptr);
  struct tm tm = *localtime(&t);
  strftime(date, 12, "%Y-%m-%d", &tm);
  return tm.tm_hour * 60 + tm.tm_min + tm.tm_sec / 60.0;
}

// On the network task: a code asked for, or looked up. True when something on screen changed.
static bool todayLinkTick() {
  TodayLink link;
  String error, before;
  xSemaphoreTake(dataLock, portMAX_DELAY);
  link = todayLink;
  before = todayError;
  xSemaphoreGive(dataLock);
  bool changed = false;
  TodayAnswer answer = TODAY_UNLINKED;
  if (link.code[0] && (int32_t)(link.until - millis()) > 0) answer = todayLinkCheck(link, error);
  if (answer == TODAY_NEW) memset(&link, 0, sizeof link), changed = true;
  else if (answer == TODAY_UNLINKED) todayLinkStart(link, error), changed = true;
  xSemaphoreTake(dataLock, portMAX_DELAY);
  todayLink = link;
  todayError = error;
  if (answer == TODAY_NEW) todayAt = 0;
  xSemaphoreGive(dataLock);
  return changed || before != error;
}

// On the network task: Done pressed, or the day when it's due (only while on screen).
static void todayNetTick() {
  static uint32_t nextAt;
  static uint8_t fails;
  if (!todayDay || todayDemoOn) {
    fetchAsk[APP_TODAY] = false;
    return;
  }
  bool asked = fetchAsk[APP_TODAY];
  if (!asked) {
    if (!(screen == SCREEN_APP && app == APP_TODAY)) return;
    if (nextAt && (int32_t)(millis() - nextAt) < 0) return;
    if (aiOnNetwork()) return;  // one TLS session at a time; asked for, it goes ahead
  }
  fetchAsk[APP_TODAY] = false;
  NetFast fast;
  auto next = [&](uint32_t ms) {
    nextAt = millis() + ms;
    if (!nextAt) nextAt = 1;
  };
  if (!todayLinked()) {
    if (todayLinkTick()) fetchDone[APP_TODAY] = true;
    if (!todayLinked()) {
      bool waiting = todayLink.code[0];
      fails = waiting ? 0 : min<uint8_t>(fails + 1, 6);
      return next(waiting ? TODAY_CODE_EVERY_S * 1000UL : min<uint32_t>(backoffMs(fails), 5 * 60000UL));
    }
  }
  char since[24], finish[40], date[12];
  xSemaphoreTake(dataLock, portMAX_DELAY);
  strlcpy(since, todayAt ? todayDay[0].at : "", sizeof since);
  strlcpy(finish, todayFinish, sizeof finish);
  xSemaphoreGive(dataLock);
  dayplan::Day &fresh = todayDay[1];
  String error;
  TodayAnswer answer = TODAY_LATE;
  if (finish[0]) {
    double minute = todayMinute(date);
    answer = todayDone(finish, date, minute, fresh, error);
  }
  if (answer == TODAY_LATE) answer = todayFetch(since, fresh, error);  // no Done, or it isn't on any more: see what is
  if (answer == TODAY_UNLINKED) todayForget();
  bool ok = answer == TODAY_SAME || answer == TODAY_NEW;
  xSemaphoreTake(dataLock, portMAX_DELAY);
  bool redraw = answer == TODAY_NEW || answer == TODAY_UNLINKED || error != todayError || finish[0];
  if (answer == TODAY_NEW) todayDay[0] = fresh;
  if (ok) todayAt = time(nullptr);
  if (answer == TODAY_UNLINKED) todayAt = 0, memset(&todayLink, 0, sizeof todayLink);
  todayError = error;
  if (finish[0]) todayFinish[0] = 0;
  xSemaphoreGive(dataLock);
  fails = ok ? 0 : min<uint8_t>(fails + 1, 6);
  next(answer == TODAY_UNLINKED ? 1 : ok ? TODAY_EVERY_S * 1000UL : min<uint32_t>(backoffMs(fails), 5 * 60000UL));
  if (redraw) fetchDone[APP_TODAY] = true;  // the minutes change by themselves, with the clock
}

// ---------------------------------------------------------------- drawing

// The view for the day at this moment. Under dataLock.
static void todayFill(fdraw::TodayView &v) {
  using fdraw::TodayView;
  memset(&v, 0, sizeof v);
  v.clock12 = settings.clock12;
  v.kind = TodayView::MESSAGE;
  bool linked = todayDemoOn || todayLinked();
  if (!linked && todayLink.code[0]) {
    v.kind = TodayView::CODE;
    strlcpy(v.code, todayLink.code, sizeof v.code);
    v.title = T(S_TODAY_CODE), v.line = T(S_TODAY_CODE_HOW);
    return;
  }
  if (!linked || !todayAt || !timeKnown()) {
    static String why;
    why = todayError.length() ? todayError : netUp() ? String() : String(T(S_N_NO_WIFI));
    v.title = T(why.length() ? S_TODAY_CANT : linked ? S_TODAY_GETTING : S_TODAY_GETTING_CODE);
    v.line = why.c_str();
    return;
  }

  char date[12], clock[16];
  const dayplan::Day &d = todayDay[0];
  double minute = todayMinute(date);
  dayplan::Now on = dayplan::glance(d, date, minute, time(nullptr));
  auto at = [&](float m) { return dayplan::clockText(clock, sizeof clock, m, settings.clock12), clock; };
  bool stale = false;
  String updated = updatedText(todayAt, 2, &stale);
  if (stale) strlcpy(v.foot, updated.c_str(), sizeof v.foot);
  else if (todayError.length()) strlcpy(v.foot, todayError.c_str(), sizeof v.foot);
  if (on.state == dayplan::NO_PLAN || on.state == dayplan::EMPTY) {
    v.title = T(S_TODAY_NONE), v.line = T(S_TODAY_NONE_HOW);
    return;
  }
  v.now = minute;
  v.n = min(d.n, (int)(sizeof v.parts / sizeof v.parts[0]));
  for (int i = 0; i < v.n; i++) v.parts[i] = {d.b[i].from, d.b[i].to, (uint8_t)(d.b[i].done ? TodayView::DONE : i == on.block ? TodayView::ON_NOW : TodayView::TO_COME), d.b[i].name};
  if (on.variance) strlcpy(v.pace, TF(on.variance > 0 ? S_TODAY_AHEAD : S_TODAY_BEHIND, abs(on.variance)).c_str(), sizeof v.pace);
  if (on.state == dayplan::COMPLETE) {
    static char pace[sizeof v.pace];
    strlcpy(pace, v.pace, sizeof pace);
    v.title = T(S_TODAY_COMPLETE), v.line = pace;
    return;
  }

  v.kind = TodayView::BLOCK;
  bool waiting = !isnan(on.startsAt), over = on.running && on.seconds < 0;
  snprintf(v.number, sizeof v.number, "%d", dayplan::minutesOf(waiting ? (on.startsAt - minute) * 60 : on.seconds));
  v.unit = T(waiting ? S_TODAY_MIN_TO_GO : over ? S_TODAY_MIN_OVER : S_TODAY_MIN_LEFT);
  strlcpy(v.name, d.b[on.block].name, sizeof v.name);
  if (!on.running) strlcpy(v.until, T(S_TODAY_PAUSED), sizeof v.until);
  else strlcpy(v.until, TF(waiting ? S_TODAY_STARTS : over ? S_TODAY_WAS_DUE : S_TODAY_UNTIL, at(waiting ? on.startsAt : on.until)).c_str(), sizeof v.until);
  v.nextLabel = T(on.next < 0 ? S_TODAY_LAST : S_TODAY_NEXT);
  if (on.next >= 0) strlcpy(v.next, d.b[on.next].name, sizeof v.next);
  if (!isnan(on.nextAt)) strlcpy(v.nextAt, at(on.nextAt), sizeof v.nextAt);
  v.pressed = todayFinish[0] || todayArmed;
  v.button = T(todayFinish[0] ? S_TODAY_FINISHING : todayArmed ? S_TODAY_DONE_SURE : S_TODAY_DONE);
}

static void drawToday() {
  static const fdraw::TodayFonts FONTS = {{&ClockDigits240, &ClockDigits200, &ClockDigits178, &ClockDigits120}, &CodeLetters80, &FreeSansBold24pt7b,
                                          &FreeSansBold18pt7b, &FreeSans18pt7b, &FreeSans12pt7b, &FreeSansBold12pt7b, &FreeSans9pt7b};
  static fdraw::TodayView *v;  // about 1.5 KB: not on the loop's stack
  if (!v) v = (fdraw::TodayView *)heap_caps_malloc(sizeof *v, MALLOC_CAP_SPIRAM);
  if (!v || !todayDay) return;
  fdraw::measure = textW;
  todayFill(*v);
  fdraw::todayScreen(*canvas, W, H, BODY_Y, *v, FONTS);
}

static void todayAppIcon(int cx, int cy, int s, int t) { fdraw::todayIcon(*canvas, cx, cy, s, t); }

// ---------------------------------------------------------------- taps

// The block on now, "" when there's none to finish. Under dataLock.
static String todayBlockNow() {
  if (!todayDay || !todayAt || !timeKnown() || !(todayDemoOn || todayLinked())) return "";
  char date[12];
  double minute = todayMinute(date);
  dayplan::Now on = dayplan::glance(todayDay[0], date, minute, time(nullptr));
  return on.state == dayplan::ON ? String(todayDay[0].b[on.block].id) : String();
}

static void todayTap(int x, int y) {
  fdraw::TodayBox b = fdraw::todayButton(W, H);
  const int NEAR = 14;  // a finger's edge
  bool hit = x >= b.x - NEAR && x < b.x + b.w + NEAR && y >= b.y - NEAR && y < b.y + b.h + NEAR;
  xSemaphoreTake(dataLock, portMAX_DELAY);
  String id = todayBlockNow();
  bool busy = todayFinish[0];
  if (hit && id.length() && !busy && todayArmed) strlcpy(todayFinish, id.c_str(), sizeof todayFinish);
  xSemaphoreGive(dataLock);
  if (busy) return;
  bool armed = todayArmed;
  todayArmed = 0;
  if (hit && id.length()) {
    beep(2600, 30);
    if (!armed) todayArmed = max<uint32_t>(millis(), 1);
    else if (todayDemoOn) todayFinish[0] = 0;
    else fetchAsk[APP_TODAY] = true;
    return render(false);
  }
  if (armed) return render(false);  // anywhere else: not done after all
  fetchFor(APP_TODAY, true);
}

// On the loop: Done's second tap didn't come.
static void todayTick() {
  if (!todayArmed || millis() - todayArmed < TODAY_ARMED_MS) return;
  todayArmed = 0;
  if (screen == SCREEN_APP && app == APP_TODAY) render(false);
}

// Demo mode: a made-up day around now, on time.
static void todayDemo(bool on) {
  if (!todayDay) return;
  static const struct { int minutes; const char *name; } DEMO[] = {{30, "Breakfast"}, {60, "Clean the kitchen"}, {30, "Measure the shelves"}, {60, "Lunch"},
                                                                  {75, "Park with Sam"}, {60, "Rest"}, {90, "Dinner with friends"}};
  char date[12];
  int m = max(0, (int)todayMinute(date) - 55);
  String text = String("today 1\nat 1\ndate ") + date + "\nlive 1\n";
  for (int i = 0; i < 7; i++) {
    int to = m + DEMO[i].minutes;
    text += "b " + String(m) + " " + String(to) + " " + String(to) + " " + String(DEMO[i].minutes) + (i ? " - " : " d ") + "78dfb2 demo-" + String(i) + " " + DEMO[i].name + "\n";
    m = to;
  }
  xSemaphoreTake(dataLock, portMAX_DELAY);
  todayDemoOn = on;
  todayAt = 0, todayError = "", todayFinish[0] = 0;  // off: read again
  if (on && dayplan::parse(text.c_str(), todayDay[0])) todayAt = time(nullptr) + 86400;
  else memset(&todayDay[0], 0, sizeof todayDay[0]);
  xSemaphoreGive(dataLock);
  todayArmed = 0;
}

// The serial "today" command: linked or not, and what's on.
static void todayCommand() {
  char date[12];
  double minute = todayMinute(date);
  xSemaphoreTake(dataLock, portMAX_DELAY);
  Serial.printf("today: %s, last read %s, %s\n", todayLinked() ? "linked" : todayLink.code[0] ? "a code is on screen" : "not linked",
                todayAt ? (String((long)(time(nullptr) - todayAt)) + " s ago").c_str() : "never", todayError.length() ? todayError.c_str() : "no error");
  if (todayDay && todayAt) {
    const dayplan::Day &d = todayDay[0];
    dayplan::Now on = dayplan::glance(d, date, minute, time(nullptr));
    Serial.printf("today: %s, %d blocks, state %d, block %d, next %d, %.0f s left, %s\n", d.date, d.n, on.state, on.block, on.next, on.seconds, on.running ? "running" : "paused");
  }
  xSemaphoreGive(dataLock);
}
