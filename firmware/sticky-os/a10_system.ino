// Part of sticky-os.ino, split out by the fork to keep files readable: Software update, the boot, welcome and setup screens, and sleep.
// Arduino joins the sketch's .ino files in name order after sticky-os.ino, so the
// a01_ ... a11_ prefixes keep the original order (and everything declared above).

// ---------------------------------------------------------------- software update

// An install in progress, full screen: what it installs, a bar that moves
// in tens of percent (each step a partial refresh), and that it restarts by itself.
static void drawUpdating() {
  UpdInfo u = updInfo();
  bool restarting = u.state == UPD_RESTARTING;
  int cy = BODY_Y + BODY_H / 2, bx = 40, bw = W - 80, bh = 40, by = cy - bh / 2;
  String title = restarting ? String(T(S_N_UPD_RESTARTING)) : TF(S_N_UPD_UPDATING, u.latest.c_str());
  textCentre(W / 2, by - 60, &FreeSansBold18pt7b, fitted(&FreeSansBold18pt7b, title, W - 40).c_str());
  canvas->drawRoundRect(bx, by, bw, bh, bh / 2, INK);
  canvas->drawRoundRect(bx + 1, by + 1, bw - 2, bh - 2, bh / 2 - 1, INK);
  canvas->drawRoundRect(bx + 2, by + 2, bw - 4, bh - 4, bh / 2 - 2, INK);
  int pct = restarting ? 100 : updDrawnTenth * 10, inner = bw - 14;
  if (pct > 0) canvas->fillRoundRect(bx + 7, by + 7, max(bh - 14, inner * pct / 100), bh - 14, (bh - 14) / 2, INK);
  char line[24];
  snprintf(line, sizeof line, "%d%%", pct);
  textCentre(W / 2, by + bh + 44, &FreeSansBold12pt7b, line);
  // Fork: no "Don't unplug" warning; the title says it is updating, which is enough.
  if (restarting) textCentre(W / 2, by + bh + 110, &FreeSansBold18pt7b, T(S_UPD_START_NEW));
  else textCentre(W / 2, by + bh + 110, &FreeSans12pt7b, T(S_UPD_RESTARTS));
}

// Draws the current app. Photos use the four-grey refresh; the rest are black and white.
static bool sleepFaceOn();               // fork_sleep.ino
static void sleepFaceRender(bool full);

static void render(bool full) {
  typingOn = keyboardShown, catchTaps = false, pictures++;  // fork
  keyboardShown = redrawDue = false;  // drawing the keyboard sets the first again
  canvas->fillScreen(PAPER);
  canvas->setTextColor(INK);
  canvas->setTextSize(1);
  if (sleepFaceOn() && !setupMode && !updScreen) return sleepFaceRender(full);  // fork (v1.16): the sleep screen, no status bar
  bool fs = fullScreenOn();
  if (!fs) drawBar();
  if (updScreen) {
    drawUpdating();
    show(full);
    return;
  }
  if (setupMode || screen == SCREEN_WELCOME) {
    if (setupMode) drawSetupMode();
    else drawWelcome();
    show(full);
    return;
  }
  if (revertNotice) {
    drawSetupCard(T(S_REVERT_TITLE), {T(S_REVERT_1), "", T(S_REVERT_2)});
    show(full);
    return;
  }
  if (screen != SCREEN_APP) {
    xSemaphoreTake(dataLock, portMAX_DELAY);  // the widget and the live icons read the fetched data
    if (screen == SCREEN_HOME) drawHome();
    else drawQuick();
    xSemaphoreGive(dataLock);
    show(full);
    return;
  }
  switch (app) {
    case APP_CLOCK: drawClock(); break;
    case APP_WEATHER:
      xSemaphoreTake(dataLock, portMAX_DELAY);
      if (hourlyDate) drawHourly();
      else drawWeather();
      xSemaphoreGive(dataLock);
      break;
    case APP_QUOTE: drawQuote(); break;
    case APP_RECIPES: drawRecipes(); break;
    case APP_GAMES: drawGames(); break;
    case APP_BOOKS:
      if (booksDraw(fs)) return;  // the cover went up in greys by itself
      break;
    case APP_CLAUDE: xSemaphoreTake(dataLock, portMAX_DELAY); drawClaude(); xSemaphoreGive(dataLock); break;
    case APP_SUBWAY: xSemaphoreTake(dataLock, portMAX_DELAY); drawSubway(); xSemaphoreGive(dataLock); break;  // fork (v1.16)
    case APP_HABITS: drawHabits(); break;
    case APP_HASS: xSemaphoreTake(dataLock, portMAX_DELAY); drawHass(); xSemaphoreGive(dataLock); break;
    case APP_ASK: drawAsk(); break;
    case APP_TODAY: xSemaphoreTake(dataLock, portMAX_DELAY); drawToday(); xSemaphoreGive(dataLock); break;
    case APP_CALENDAR: xSemaphoreTake(dataLock, portMAX_DELAY); drawCalendar(); xSemaphoreGive(dataLock); break;
    case APP_NOTES: drawNotes(); break;
    case APP_SETTINGS: drawSettings(); break;
    case APP_TIMER: drawTimer(); break;
    case APP_ABOUT: xSemaphoreTake(dataLock, portMAX_DELAY); drawAbout(); xSemaphoreGive(dataLock); break;
    case APP_PHOTOS: {
      if (!photosReady) photosReady = photosMount();
      int total = photoTotal(), onBoard = photoStoreCount();
      if (!total) {
        if (fs) drawBar();  // nothing to show full screen
        drawSetupCard(T(S_PHOTOS_NONE), {T(S_PHOTOS_SEND), "", T(photosCardIn() ? S_PHOTOS_CARD_IN : S_PHOTOS_CARD)});
        break;
      }
      photoIndex = (photoIndex % total + total) % total;
      char name[64];
      const char *why = "";
      uint32_t t = millis();
      if (!photoBuffer) photoBuffer = (uint8_t *)heap_caps_malloc(NW / 4 * NW, MALLOC_CAP_SPIRAM);  // room for either way up, full screen too
      bool drawn = false;
      int top = fs ? 0 : BODY_Y;  // full screen: the whole of it, no status bar
      if (photoBuffer && photoIndex < onBoard) {
        strlcpy(name, photoStoreAt(photoIndex)->title[0] ? photoStoreAt(photoIndex)->title : photoStoreAt(photoIndex)->id, sizeof name);
        drawn = photoStoreRender(photoIndex, photoBuffer, W, H - top, fs, &why);
      } else if (photoBuffer) {
        drawn = photoRender(photoIndex - onBoard, photoBuffer, W, H - top, name, sizeof name, &why);
      } else {
        strlcpy(name, "", sizeof name), why = T(S_OUT_OF_MEMORY);
      }
      if (drawn) {
        Serial.printf("photos: %s drawn%s in %lu ms\n", name, fs ? " full screen" : "", (unsigned long)(millis() - t));
        if (!fs) drawBar();  // the count may have changed
        showGrey(photoBuffer, top);
        return;
      }
      if (fs) drawBar();
      Serial.printf("photos: %s: %s\n", name, why);
      textCentre(W / 2, H / 2 - 10, &FreeSansBold18pt7b, T(S_PHOTO_CANT));
      textCentre(W / 2, H / 2 + 40, &FreeSans12pt7b, name);
      textCentre(W / 2, H / 2 + 80, &FreeSans12pt7b, why);
      break;
    }
  }
  show(full);
}

// ---------------------------------------------------------------- the boot screen

// Fork: the Reading Lines S in white on black, so large it
// runs off the right edge; "Sticky OS", "Starting..." and the version at the bottom left.
// Shown after a start from off or a restart (not a wake from sleep) while the rest gets
// ready. No status bar: nothing in it is known yet.

// Half of the S's bend: from radius ri to ro around cx, cy, to its left (side -1) or right.
static void bootBend(int cx, float cy, float ri, float ro, int side) {
  for (int y = ceilf(cy - ro); y <= cy + ro; y++) {
    float dy = y - cy;
    int xo = lroundf(sqrtf(ro * ro - dy * dy)), xi = fabsf(dy) < ri ? lroundf(sqrtf(ri * ri - dy * dy)) : 0;
    canvas->drawFastHLine(side < 0 ? cx - xo : cx + xi, y, xo - xi, PAPER);
  }
}

// The brand's mark (sticky-os-mark-1bit.svg, a 64-unit grid), its middle at cx, cy, k px a unit.
static void bootMark(int cx, int cy, float k) {
  auto X = [&](float u) { return cx + (int)lroundf((u - 32) * k); };
  auto Y = [&](float u) { return cy + (int)lroundf((u - 32) * k); };
  const int half = lroundf(4 * k);
  auto bar = [&](float u0, float u1, float v) { canvas->fillRect(X(u0), Y(v) - half, X(u1) - X(u0), 2 * half + 1, PAPER); };
  bar(23.5f, 50, 13), bar(23.5f, 40.5f, 32), bar(15, 40.5f, 51);
  auto bend = [&](float u, int top, int bottom, int side) {  // from one bar to the next
    float r = (bottom - top) / 2.0f;
    bootBend(X(u), top + r, r - half - 0.5f, r + half + 0.5f, side);
  };
  bend(23.5f, Y(13), Y(32), -1), bend(40.5f, Y(32), Y(51), 1);
  canvas->fillCircle(X(50), Y(13), half, PAPER);
  canvas->fillCircle(X(15), Y(51), half, PAPER);
}

static void drawBoot() {
  canvas->fillScreen(INK);
  if (TALL) bootMark(334, 330, 13.5f);
  else bootMark(590, 250, 11.5f);
  int y = H - (TALL ? 110 : 114);
  canvas->drawBitmap(28, y, BRAND_WORD_BOOT.bits, BRAND_WORD_BOOT.w, BRAND_WORD_BOOT.h, PAPER);
  canvas->setTextColor(PAPER);
  text(32, H - 21, &FreeSans9pt7b, (String(T(S_BOOT_STARTING)) + "   " + updVersion()).c_str());
  canvas->setTextColor(INK);
}

// ---------------------------------------------------------------- welcome and setup mode

// The first start of a board with no WiFi saved: what it is and how to set
// it up. The apps work without WiFi too, so Start goes home.
static int welcomeButtonsY, welcomeButtonsX;
static void drawWelcome() {
  String title = TF(S_WELCOME_HELLO, deviceName().c_str());
  int bh = 64, by = H - bh - 18;
  drawSetupCard(title.c_str(), {T(S_WELCOME_1), T(S_WELCOME_2)}, bh + 30);
  int bw = TALL ? (W - 60) / 2 : 200, bx = TALL ? 20 : 28;
  welcomeButtonsY = by, welcomeButtonsX = bx;
  pillButton(bx, by, bw, bh, fitted(&FreeSansBold12pt7b, T(S_WELCOME_WIFI), bw - 16).c_str(), false, &FreeSansBold12pt7b);
  pillButton(bx + bw + 20, by, bw, bh, fitted(&FreeSansBold12pt7b, T(S_WELCOME_START), bw - 16).c_str(), true, &FreeSansBold12pt7b);
}

static void welcomeWifi() {
  screen = SCREEN_APP;
  app = APP_SETTINGS;
  settingsPage = SP_WIFI, listPage = 0;
  render(false);
}

static void welcomeTap(int x, int y) {
  if (y < welcomeButtonsY - 10) return;
  int bw = TALL ? (W - 60) / 2 : 200;
  if (x < welcomeButtonsX + bw + 10) return welcomeWifi();
  goHome();
}

// Bluetooth setup mode: what to open, the name to choose, the code to type.
static int setupLeaveY;
static void drawSetupMode() {
  if (setupEnding) {
    textCentre(W / 2, H / 2 - 20, &FreeSansBold24pt7b, setupEnding);
    textCentre(W / 2, H / 2 + 30, &FreeSans12pt7b, T(S_N_UPD_RESTARTING));
    return;
  }
  String name = bluetoothName();
  const GFXfont *body = &FreeSans12pt7b;
  int x = 28, tw = TALL ? W - 56 : W - 330, y = BODY_Y + 50;
  text(x, y, &FreeSansBold18pt7b, T(S_SETUP_BLUETOOTH));
  y += 40;
  for (const String &l : wrapped(body, TF(S_SETUP_OPEN, SETUP_URL_SHORT), tw)) {
    text(x, y, body, l.c_str());
    y += 30;
  }
  y += 14;
  text(x, y + 10, &FreeSansBold18pt7b, fitted(&FreeSansBold18pt7b, name, tw).c_str());
  y += 56;
  char code[8], line[64];
  snprintf(code, sizeof code, "%06u", (unsigned)setupPasskey);
  if (setupState == PROV_PAIRED) {
    text(x, y, &FreeSansBold12pt7b, T(S_SETUP_PAIRED));
    y += 30;
    for (const String &l : wrapped(body, T(S_SETUP_CHANGE), tw)) {
      text(x, y, body, l.c_str());
      y += 30;
    }
  } else {
    text(x, y, body, T(S_SETUP_CODE));
    y += 66;
    char spaced[10];
    snprintf(spaced, sizeof spaced, "%.3s %.3s", code, code + 3);
    text(x, y, &FreeSansBold24pt7b, spaced);
    y += 30;
    if (setupState == PROV_CONNECTED) text(x, y + 6, body, T(S_SETUP_CONNECTED)), y += 34;
  }
  int qr = TALL ? min(220, H - y - 140) : 270;
  if (qr >= 120) {
    int qx = TALL ? (W - qr) / 2 : W - qr - 30, qy = TALL ? y + 10 : BODY_Y + 30;
    drawQr(qx, qy, qr, SETUP_URL);
  }
  snprintf(line, sizeof line, T(S_SETUP_CLOSES), (unsigned)((setupSecondsLeft + 59) / 60));
  int bh = 60, by = H - bh - 16;
  text(x, by - 16, &FreeSans9pt7b, line);
  setupLeaveY = by;
  pillButton(x, by, TALL ? W - 2 * x : 330, bh, fitted(&FreeSansBold12pt7b, T(S_SETUP_LEAVE), (TALL ? W - 2 * x : 330) - 16).c_str(), false, &FreeSansBold12pt7b);
}

// bleprov's hooks: the screen on a change (and once a minute), and the end.
static void setupShow(uint32_t passkey, BleProvState state, uint32_t secondsLeft) {
  setupPasskey = passkey;
  setupState = state;
  setupSecondsLeft = secondsLeft;
  render(false);
}

static void setupEnd(BleProvEnd why) {
  static const StrId WHY[] = {S_SETUP_TIMED_OUT, S_SETUP_SAVED, S_SETUP_ERASED, S_SETUP_TOO_MANY, S_SETUP_LEAVING};
  setupEnding = T(WHY[why]);
  render(false);
  delay(300);
  updMarkGood("restart from setup mode");  // a restart on purpose: no reason to go back to the old firmware
  ESP.restart();  // a normal start: the flag that asked for setup mode is already cleared
}

static void setupTap(int x, int y) {
  if (y >= setupLeaveY - 10) bleProvStop();  // ends in setupEnd()
}

// Settings -> Connect to the setup app: Bluetooth needs RAM that WiFi and
// TLS hold, so the board restarts into setup mode (a flag in NVS, read and
// cleared once at the next start).
static void startSetupMode() {
  prefs.putBool("setup_next", true);
  canvas->fillScreen(PAPER);
  drawBar();
  textCentre(W / 2, H / 2 - 10, &FreeSansBold18pt7b, T(S_SETUP_RESTARTING_INTO));
  show(false);
  Serial.println("setup: restarting into Bluetooth setup mode");
  delay(300);
  updMarkGood("restart into setup mode");
  ESP.restart();
}

// Over the cable: after the setup app saved (or erased) the settings.
static void serialSetupDone(ProvAfter what) {
  canvas->fillScreen(PAPER);
  drawBar();
  textCentre(W / 2, H / 2 - 10, &FreeSansBold18pt7b, T(what == PROV_AFTER_RESET ? S_SETUP_ERASED : S_SETTINGS_SAVED));
  textCentre(W / 2, H / 2 + 36, &FreeSans12pt7b, T(S_N_UPD_RESTARTING));
  show(false);
  updMarkGood("restart after the setup app saved");
  ESP.restart();
}

static void logHeap(const char *step) {
  Serial.printf("heap: %s, internal free %u, largest block %u, lowest %u, psram free %u\n", step,
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

// ---------------------------------------------------------------- sleep

static void deepSleep() {
  updMarkGood("deep sleep");  // waking is a restart: it mustn't go back to the old firmware
  booksSync();  // the place in the book, onto the card
  // The screen stays as it was (e-paper keeps a picture with no power), drawn
  // once more with a full refresh and the moon that says it's asleep.
  sleepingNow = true;
  sleepFaceSwap();  // fork: the clock as the sleep screen
  render(true);
  readSensors();  // fork: the battery as it goes to sleep, for Settings > Battery
  batteryLog('s');
  sleepHardware();
}

// The board off but for the button (and, fork, the timer): the screen keeps its picture.
static void sleepHardware() {
  seeed_epaper_panel_sleep(panel);
  while (digitalRead(PIN_BTN_OK) == LOW) delay(20);  // or the held button wakes it at once
  delay(60);

  holdAt(PIN_POWER_HOLD, 1);
  holdAt(PIN_POWER_LOCK, 1);
  holdAt(PIN_BAT_CHG_EN, 0);  // keep charging while asleep, if USB power is there
  for (int pin : {PIN_EPD_EN, PIN_TOUCH_EN, PIN_TOUCH_RST, PIN_SD_EN, PIN_BUZZER}) holdAt(pin, 0);
  // The panel's supply is off now: a reset, data/command or select line left
  // high would power it through its protection diodes (FreeInk's PowerManager
  // notes this on the Sticky). Hold them low, and the microphone's switch off.
  // CS belongs to the SPI driver: make it a plain pin first, with no pull-up
  // working against the low. powerLatch() lets go of them all at boot.
  gpio_reset_pin((gpio_num_t)PIN_EPD_CS);
  gpio_pullup_dis((gpio_num_t)PIN_EPD_CS);
  for (int pin : {PIN_EPD_RST, PIN_EPD_DC, PIN_EPD_CS, PIN_MIC_EN}) holdAt(pin, 0);
  gpio_hold_dis((gpio_num_t)PIN_BTN_OK);
  gpio_set_direction((gpio_num_t)PIN_BTN_OK, GPIO_MODE_INPUT);
  gpio_pullup_en((gpio_num_t)PIN_BTN_OK);
  gpio_hold_en((gpio_num_t)PIN_BTN_OK);
  esp_sleep_enable_ext1_wakeup_io(1ULL << PIN_BTN_OK, ESP_EXT1_WAKEUP_ANY_LOW);
  ambientArm();  // fork: and the timer, to redraw the clock
  gpio_deep_sleep_hold_en();
  Serial.println("power: deep sleep, OK wakes");
  Serial.flush();
  esp_deep_sleep_start();
}
