// Fork: what the board does while it sleeps.
//
// - The sleep screen (Settings > Sleep screen): upstream leaves the screen as
//   it was, with a moon. "Clock" puts the Clock app up instead, and the board
//   goes back to where it was when OK wakes it.
// - Refresh while asleep (Settings > Refresh while asleep): with the Clock
//   sleep screen, the board wakes by itself every minute (v1.16; or 15, 30,
//   60), redraws the clock, the date and the room's temperature with a
//   partial refresh, and sleeps again, without WiFi, in about a second.
//   From 10 PM to 6 AM it shows a night sky instead and sleeps until 6.
//   OK still wakes it properly.
// - The clock chip (PCF8563): the ESP32's own clock drifts in deep sleep, so
//   the time is kept in the board's clock chip once NTP has set it, and read
//   back at every start.

// AMBIENT_MIN, the choices, is with the settings in sticky-os.ino.

static uint8_t bcd(int v) { return ((v / 10) << 4) | (v % 10); }
static int unbcd(uint8_t v) { return (v >> 4) * 10 + (v & 0x0f); }

// Days since 1970-01-01 of a civil date (Howard Hinnant's days_from_civil).
static long daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  long era = (y >= 0 ? y : y - 399) / 400;
  unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (long)doe - 719468;
}

static i2c_master_dev_handle_t rtcChip() {
  static i2c_master_dev_handle_t dev;
  if (!dev && sensorBus) dev = i2cDevice(sensorBus, ADDR_PCF8563);
  return dev;
}

// The chip's time (UTC) into the system clock. False when the chip says it lost power.
static bool rtcChipLoad() {
  i2c_master_dev_handle_t dev = rtcChip();
  uint8_t reg = 0x02, r[7];
  if (!dev || i2c_master_transmit_receive(dev, &reg, 1, r, 7, 100) != ESP_OK) return false;
  if (r[0] & 0x80) return false;  // VL: the time isn't to be trusted
  int sec = unbcd(r[0] & 0x7f), min = unbcd(r[1] & 0x7f), hour = unbcd(r[2] & 0x3f), day = unbcd(r[3] & 0x3f);
  int month = unbcd(r[5] & 0x1f), year = 2000 + unbcd(r[6]);
  if (year < 2024 || month < 1 || month > 12 || day < 1) return false;
  time_t t = (time_t)daysFromCivil(year, month, day) * 86400 + hour * 3600 + min * 60 + sec;
  struct timeval tv = {t, 0};
  settimeofday(&tv, nullptr);
  Serial.printf("clock chip: %04d-%02d-%02d %02d:%02d:%02d UTC\n", year, month, day, hour, min, sec);
  return true;
}

static void rtcChipSave() {
  i2c_master_dev_handle_t dev = rtcChip();
  if (!dev || !timeKnown()) return;
  time_t t = time(nullptr);
  struct tm u;
  gmtime_r(&t, &u);
  uint8_t w[8] = {0x02, bcd(u.tm_sec), bcd(u.tm_min), bcd(u.tm_hour), bcd(u.tm_mday), (uint8_t)u.tm_wday,
                  bcd(u.tm_mon + 1), bcd(u.tm_year % 100)};
  bool ok = i2c_master_transmit(dev, w, sizeof w, 100) == ESP_OK;
  Serial.printf("clock chip: %s\n", ok ? "set from NTP" : "can't be written");
}

// The loop, once a minute: once NTP has the time (on WiFi), into the chip, then once every 6 hours.
static void rtcChipTick() {
  static uint32_t savedAt;
  static bool saved;
  if (!netUp() || !timeKnown()) return;
  if (saved && millis() - savedAt < 6 * 3600000UL) return;
  saved = true, savedAt = millis();
  rtcChipSave();
}

// deepSleep(), before the last screen: the clock as the sleep screen, remembering where the board was.
static void sleepFaceSwap() {
  if (settings.sleepFace != 1 || sleepSwapApp >= 0) return;
  sleepSwapApp = app, sleepSwapScreen = screen;
  screen = SCREEN_APP, app = APP_CLOCK;
}

// setup(), after the settings: OK woke the board, so back to where it was.
static void sleepFaceRestore() {
  if (sleepSwapApp < 0) return;
  app = sleepSwapApp, screen = sleepSwapScreen;
  sleepSwapApp = -1;
}

// ---------------------------------------------------------------- v1.16: the face, every minute

// What the sleep screen showed last, kept in RTC memory: the next minute's
// partial refresh draws it again as its "before", so only what changed is
// driven (the panel itself forgets it in deep sleep).
RTC_DATA_ATTR static fdraw::SleepFace faceShown;
RTC_DATA_ATTR static bool faceValid, faceNight;
RTC_DATA_ATTR static int8_t faceRotation = -1;
RTC_DATA_ATTR static uint8_t facePartials;  // since the last full refresh: one an hour clears the ghosts

static const int NIGHT_FROM = 22, NIGHT_UNTIL = 6;  // 10 PM to 6 AM: the night sky, nothing redrawn

static bool sleepFaceOn() { return sleepingNow && settings.sleepFace == 1 && sleepSwapApp >= 0; }

static bool nightNow() {
  if (!timeKnown()) return false;
  time_t t = time(nullptr);
  int h = localtime(&t)->tm_hour;
  return h >= NIGHT_FROM || h < NIGHT_UNTIL;
}

// Only with Refresh while asleep on: a face that's never redrawn would show 10 PM all night.
static bool nightFace() { return AMBIENT_MIN[settings.ambientChoice] && nightNow(); }

static void sleepFaceFill(fdraw::SleepFace &f) {
  memset(&f, 0, sizeof f);
  time_t t = time(nullptr);
  struct tm tm = *localtime(&t);
  if (!timeKnown()) strlcpy(f.time, "--:--", sizeof f.time);
  else {
    int hour = tm.tm_hour;
    if (settings.clock12) hour = hour % 12 ? hour % 12 : 12;
    snprintf(f.time, sizeof f.time, settings.clock12 ? "%d:%02d" : "%02d:%02d", hour, tm.tm_min);
    char day[20], date[24];
    tStrftime(day, sizeof day, T(S_FMT_WEEKDAY), &tm);
    tStrftime(date, sizeof date, "%e %B", &tm);
    const char *d = date[0] == ' ' ? date + 1 : date;
    snprintf(f.date, sizeof f.date, "%s %s", day, d);
  }
  if (now.climate) {
    char number[12];
    snprintf(number, sizeof number, "%.1f", shownTemp(now.tempC));
    decimalFix(number);
    snprintf(f.room, sizeof f.room, T(S_SLEEP_ROOM), number, tempUnit(), now.humidity);
  }
  f.battery = now.battery && !now.usb && now.percent <= 15 ? now.percent : -1;
}

static void sleepFaceDraw(const fdraw::SleepFace &f, bool night) {
  fdraw::measure = textW;
  if (night) fdraw::nightSky(*canvas, W, H, 0x5717C4u);
  else fdraw::dayFace(*canvas, W, H, f, &ClockDigits200, &ClockDigits240, &FreeSansBold18pt7b, TALL ? &FreeSans12pt7b : &FreeSans18pt7b);
}

// render(), while asleep with the Clock sleep screen: the face, full screen (no status bar).
// The first one (going to sleep) is a full refresh; the minutes after it partial ones.
static void sleepFaceRender(bool full) {
  fdraw::SleepFace f;
  sleepFaceFill(f);
  bool night = nightFace();
  sleepFaceDraw(f, night);
  faceShown = f, faceNight = night, faceValid = true, faceRotation = rotation, facePartials = 0;
  show(true);
  (void)full;
}

// The time to wake by, as the board goes to sleep: the next minute (or 15,
// 30, 60), or 6 AM at night. And when the lock is due, if that comes first.
static void ambientArm() {
  int minutes = AMBIENT_MIN[settings.ambientChoice];
  uint64_t s = 0;  // 0: no wake for the clock
  time_t t = time(nullptr);
  if (settings.sleepFace != 1 || !minutes) s = 0;
  else if (!timeKnown()) s = (uint64_t)minutes * 60;
  else if (faceNight) {
    struct tm m = *localtime(&t);
    if (m.tm_hour >= NIGHT_FROM) m.tm_mday++;  // mktime carries it into the next month
    m.tm_hour = NIGHT_UNTIL, m.tm_min = 0, m.tm_sec = 1, m.tm_isdst = -1;
    s = max<long>(60, (long)(mktime(&m) - t));
  } else {
    // A second after the minute turns (the wake takes about one), so the clock is right as it shows.
    int toMinute = 60 - (int)(t % 60) + 1;
    s = (uint64_t)(minutes - 1) * 60 + toMinute;
  }
  bool forClock = s > 0;
  if (boardlock::on() && boardlock::open()) {  // and when the PIN is due, to look for a trusted network or lock
    uint64_t due = boardlock::secondsLeft() + 2;
    if (!s || due < s) s = due, forClock = false;
  }
  if (!s) return;
  esp_sleep_enable_timer_wakeup(s * 1000000ULL);
  Serial.printf("power: wakes by itself in %llu s to %s\n", (unsigned long long)s, forClock ? "redraw the clock" : "see to the lock");
}

// setup(), on a wake by the timer: redraw what changed and sleep again, no
// WiFi, nothing else started (setup() calls this early). Partial refreshes
// against the face drawn last time; a full one each hour, after a turn, and
// for the night sky (and the morning after it).
static void ambientWake() {
  uint32_t t0 = millis();
  sleepingNow = true;
  readSensors();
  // Settings > Battery: every 10 minutes, as when awake (each wake writing the flash would wear it).
  time_t now_t = time(nullptr);
  if ((AMBIENT_MIN[settings.ambientChoice] >= 10 || localtime(&now_t)->tm_min % 10 == 0) && LittleFS.begin(false)) batteryLog('t');
  fdraw::SleepFace f;
  sleepFaceFill(f);
  bool night = nightFace();
  if (night && faceNight && faceValid && faceRotation == rotation) {
    Serial.println("power: night, the sky stays");
  } else if (!night && faceValid && !faceNight && faceRotation == rotation && facePartials < 60 && !memcmp(&f, &faceShown, sizeof f)) {
    Serial.println("power: nothing changed on the clock");
  } else {
    bool full = night || faceNight || !faceValid || faceRotation != rotation || facePartials >= 60 || !panel;
    canvas->fillScreen(PAPER);
    canvas->setTextColor(INK);
    esp_err_t err = ESP_FAIL;
    if (!full) {
      // The "before": last minute's face, drawn again, turned as the panel wants it, kept in `grey`.
      sleepFaceDraw(faceShown, false);
      rotateCanvas();
      memcpy(grey, rotated, NW / 8 * NH);
      canvas->fillScreen(PAPER);
      sleepFaceDraw(f, false);
      rotateCanvas();
      err = seeed_epaper_panel_write_bitmap_diff(panel, &FULL, grey, rotated, NW / 8, SEEED_EPAPER_PIXEL_FORMAT_MONO1_MSB,
                                                 SEEED_EPAPER_REFRESH_PARTIAL);
      if (err == ESP_OK) err = seeed_epaper_panel_commit(panel, &FULL, SEEED_EPAPER_REFRESH_PARTIAL);
      if (err == ESP_OK) facePartials++, partialRefreshes++;
      Serial.printf("screen: sleep face, partial: %s\n", esp_err_to_name(err));
    }
    if (err != ESP_OK) {
      canvas->fillScreen(PAPER);
      sleepFaceDraw(f, night);
      show(true);
      facePartials = 0;
    }
    faceShown = f, faceNight = night, faceValid = true, faceRotation = rotation;
  }
  Serial.printf("power: awake %lu ms for the clock\n", (unsigned long)(millis() - t0));
  sleepHardware();
}
