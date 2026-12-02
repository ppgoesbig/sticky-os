// Fork: what the board does while it sleeps.
//
// - The sleep screen (Settings > Sleep screen): upstream leaves the screen as
//   it was, with a moon. "Clock" puts the Clock app up instead, and the board
//   goes back to where it was when OK wakes it.
// - Refresh while asleep (Settings > Refresh while asleep): with the Clock
//   sleep screen, the board wakes by itself every 15, 30 or 60 minutes,
//   redraws the clock, the date and the room's temperature, and sleeps
//   again, without WiFi, in about two seconds. OK still wakes it properly.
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

// The timer to wake by, as the board goes to sleep: only with the clock up.
static void ambientArm() {
  int minutes = AMBIENT_MIN[settings.ambientChoice];
  if (settings.sleepFace != 1 || !minutes) return;
  // On the minute, a few seconds after it, so the clock is right as it's drawn.
  time_t t = time(nullptr);
  int toMinute = timeKnown() ? 60 - (int)(t % 60) + 2 : 0;
  uint64_t us = ((uint64_t)minutes * 60 - (toMinute ? 60 : 0) + toMinute) * 1000000ULL;
  esp_sleep_enable_timer_wakeup(us);
  Serial.printf("power: wakes by itself in %llu s to redraw the clock\n", us / 1000000ULL);
}

// setup(), on a wake by the timer: redraw the clock and sleep again, no WiFi (fork's P2).
static void ambientWake() {
  Serial.println("power: woke by the timer, redrawing the clock");
  sleepingNow = true;
  readSensors();
  batteryLog('t');  // Settings > Battery
  render(true);
  sleepHardware();
}
