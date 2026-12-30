// Fork: the lock on the screen (Settings > Lock): the PIN pad, setting a PIN,
// the lock screen at a start, and when it's due. boardlock.h has what's
// behind it and lockrule.h when the PIN is asked for.
//
// Locked, setup() stops at the lock screen: no app, no network, no answer on
// the USB port and no Bluetooth until the PIN is right. Locking while the
// board is awake is a restart, so nothing read before it stays in memory.

enum { LM_PAD, LM_CHIP, LM_FORGOT };                          // what the page shows
enum { LA_NONE, LA_UNLOCK, LA_CHECK, LA_SET, LA_AGAIN };       // what the digits are for
enum { LT_NONE, LT_TRUST, LT_CHANGE, LT_OFF };                 // what a right PIN lets through
static int lockMode, lockFor, lockThen;
static char lockPin[lockdraw::DIGITS + 1], lockFirst[lockdraw::DIGITS + 1];
static String lockSay, lockWaitShown, lockTrustSsid;
static bool lockArmed;                    // Erase was tapped once
static bool lockScreenOn, lockDone;       // the lock screen (setup()), and that it's over
static uint32_t lockScene;                // counts up when taps already made were for keys that are gone
static int lockYesX, lockNoX, lockButtonsY, lockButtonW;

static lockdraw::Fonts lockFonts() { return {&FreeSansBold18pt7b, &FreeSansBold12pt7b, &FreeSansBold9pt7b}; }

static String lockWaitText() {
  uint32_t s = boardlock::waitSeconds();
  if (!s) return "";
  return s < 60 ? String(T(S_LOCK_WAIT_SOON)) : TF(S_LOCK_WAIT, (int)((s + 59) / 60));
}

// ---- drawing

static void lockQuestion(StrId title, StrId body, StrId no, StrId yes) {
  int x = 28, y = BODY_Y + 52, width = W - 2 * x, bh = 64;
  for (const String &l : wrapped(&FreeSansBold18pt7b, T(title), width)) text(x, y, &FreeSansBold18pt7b, l.c_str()), y += 40;
  y += 4;
  for (const String &l : wrapped(&FreeSans12pt7b, T(body), width)) text(x, y, &FreeSans12pt7b, l.c_str()), y += 30;
  lockButtonsY = H - bh - 20, lockButtonW = TALL ? (W - 60) / 2 : 260, lockNoX = TALL ? 20 : x, lockYesX = lockNoX + lockButtonW + 20;
  pillButton(lockNoX, lockButtonsY, lockButtonW, bh, fitted(&FreeSansBold12pt7b, T(no), lockButtonW - 16).c_str(), false, &FreeSansBold12pt7b);
  pillButton(lockYesX, lockButtonsY, lockButtonW, bh, fitted(&FreeSansBold12pt7b, T(yes), lockButtonW - 16).c_str(), true, &FreeSansBold12pt7b);
}

// The pad or a question, on the canvas (render() has cleared it).
static void lockDraw() {
  if (lockMode == LM_CHIP) return lockQuestion(S_LOCK_CHIP, S_LOCK_CHIP_BODY, S_KB_CANCEL, S_LOCK_CHIP_YES);
  if (lockMode == LM_FORGOT) return lockQuestion(S_LOCK_FORGOT, S_LOCK_FORGOT_BODY, S_KB_CANCEL, lockArmed ? S_LOCK_ERASE_SURE : S_LOCK_ERASE);
  fdraw::measure = textW;
  bool old = lockFor == LA_UNLOCK || lockFor == LA_CHECK;
  lockWaitShown = old ? lockWaitText() : String();
  auto lines = wrapped(&FreeSansBold12pt7b, lockWaitShown.length() ? lockWaitShown : lockSay, lockdraw::TEXT_W);
  StrId title = lockFor == LA_SET ? S_LOCK_NEW : lockFor == LA_AGAIN ? S_LOCK_AGAIN : S_LOCK_ENTER;
  lockdraw::pad(*canvas, W, H, lockFonts(), T(title), strlen(lockPin), lines.size() ? lines[0].c_str() : "",
                lines.size() > 1 ? lines[1].c_str() : "", T(lockFor == LA_UNLOCK ? S_LOCK_FORGOT_KEY : S_KB_CANCEL), T(S_TIMER_DEL));
  keyboardShown = true;    // taps may come quickly,
  catchTaps = typingOn;    // and during a refresh from one picture of the pad to the next
}

static void lockShow(bool full) {
  if (!lockScreenOn) return render(full);
  typingOn = keyboardShown, keyboardShown = redrawDue = false;
  canvas->fillScreen(PAPER);
  canvas->setTextColor(INK);
  canvas->setTextSize(1);
  lockDraw();
  show(full);
}

// A line in the middle of an empty screen, while something takes a moment.
static void lockNotice(StrId title, StrId line) {
  canvas->fillScreen(PAPER);
  canvas->setTextColor(INK);
  textCentre(W / 2, H / 2 - 10, &FreeSansBold18pt7b, T(title));
  textCentre(W / 2, H / 2 + 36, &FreeSans12pt7b, T(line));
  show(false);
}

// ---- what the digits do

static void lockAsk(int what, int then) {
  lockFor = what, lockThen = then, lockMode = LM_PAD;
  lockPin[0] = 0, lockSay = "", lockArmed = false;
  lockScene++;
}

static void lockOpenPad(int what, int then) {  // from Settings
  lockAsk(what, then);
  settingsOpenPage(SP_PIN);
}

static void lockRestart(StrId title) {
  lockNotice(title, S_N_UPD_RESTARTING);
  booksSync();
  gamesSave();
  updMarkGood("restart for the lock");  // on purpose: no reason to go back to the old firmware
  delay(200);
  ESP.restart();
}

// Locked now, whatever is on. The restart comes up at the lock screen.
static void lockNow() {
  booksSync();  // these write what's private: before the key goes
  gamesSave();
  boardlock::lock();
  lockRestart(S_LOCK_LOCKED);
}

static bool lockWeak(const char *pin) {  // 777777, 123456, 654321
  bool same = true, up = true, down = true;
  for (int i = 1; pin[i]; i++) {
    int step = pin[i] - pin[i - 1];
    same &= step == 0, up &= step == 1, down &= step == -1;
  }
  return same || up || down;
}

static void lockPassed() {  // the PIN was right, for something in Settings
  if (lockThen == LT_CHANGE) {
    lockAsk(LA_SET, LT_CHANGE);
    return lockShow(false);
  }
  if (lockThen == LT_OFF) {
    boardlock::turnOff();
    return lockRestart(S_LOCK_TURNING_OFF);
  }
  bool ok = false;
  std::vector<WifiCred> nets = cfg::wifiNetworks();
  for (size_t i = 0; i < nets.size(); i++)
    if (nets[i].ssid == lockTrustSsid) ok = boardlock::setTrusted(nets[i].ssid, nets[i].pass, true), wifiNetOpen = i;
  Serial.printf("lock: network trusted: %s\n", ok ? "yes" : "couldn't be saved");
  lockFor = LA_NONE;
  settingsOpenPage(SP_WIFI_NET);
}

static void lockSubmit() {
  lockScene++;
  lockSay = T(S_LOCK_CHECKING);
  lastActivity = millis();
  powerTick();  // full speed
  if (lockFor != LA_SET) lockShow(false);
  lockSay = "";
  if (lockFor == LA_UNLOCK || lockFor == LA_CHECK) {
    boardlock::PinAnswer a = boardlock::tryPin(lockPin);
    lockPin[0] = 0;
    if (a == boardlock::PIN_RIGHT) {
      beep(2600, 40);
      if (lockFor == LA_UNLOCK) return void(lockDone = true);
      return lockPassed();
    }
    beep(900, 150);
    lockSay = T(a == boardlock::PIN_BROKEN ? S_LOCK_BROKEN : S_LOCK_WRONG);
  } else if (lockFor == LA_SET) {
    if (lockWeak(lockPin)) lockSay = T(S_LOCK_WEAK);
    else strcpy(lockFirst, lockPin), lockFor = LA_AGAIN;
  } else if (lockFor == LA_AGAIN) {
    bool same = !strcmp(lockFirst, lockPin), was = boardlock::on();
    String why;
    bool ok = same && (was ? boardlock::changePin(lockPin, why) : boardlock::enable(lockPin, why));
    memset(lockFirst, 0, sizeof lockFirst);
    if (ok) {
      memset(lockPin, 0, sizeof lockPin);
      lockFor = LA_NONE;
      beep(2600, 40);
      if (!was) return lockRestart(S_LOCK_TURNING_ON);
      return settingsOpenPage(SP_LOCK);
    }
    if (!same) lockSay = T(S_LOCK_DIFFERENT);
    else {
      Serial.printf("lock: couldn't set the PIN: %s\n", why.c_str());
      lockSay = TF(S_LOCK_CANT, why.c_str());
    }
    lockFor = LA_SET;
  }
  memset(lockPin, 0, sizeof lockPin);
  lockShow(false);
}

static void lockErase() {
  lockNotice(S_LOCK_ERASING, S_N_UPD_RESTARTING);
  boardlock::eraseAll();
  cfg::factoryReset(RESET_ERASES, sizeof RESET_ERASES / sizeof RESET_ERASES[0]);
  updMarkGood("restart after the erase");
  ESP.restart();
}

static void lockTap(int x, int y) {
  if (lockMode != LM_PAD) {
    if (y < lockButtonsY - 10) return;
    bool yes = x >= lockYesX - 10 && x < lockYesX + lockButtonW, no = x < lockYesX - 10;
    if (!yes && !no) return;
    beep(2600, 30);
    lockScene++;
    if (no && lockMode == LM_CHIP) return settingsOpenPage(SP_LOCK);
    if (no) return lockAsk(LA_UNLOCK, LT_NONE), lockShow(false);
    if (lockMode == LM_CHIP) return lockAsk(LA_SET, LT_NONE), lockShow(false);
    if (lockArmed) return lockErase();
    lockArmed = true;
    return lockShow(false);
  }
  int k = lockdraw::keyAt(x, y, W, H);
  if (k < 0) return;
  size_t n = strlen(lockPin);
  if (k == 9) {
    beep(2600, 30);
    lockScene++;
    if (lockFor == LA_UNLOCK) {
      lockMode = LM_FORGOT, lockArmed = false;
      return lockShow(false);
    }
    memset(lockPin, 0, sizeof lockPin), memset(lockFirst, 0, sizeof lockFirst);
    bool net = lockThen == LT_TRUST;
    lockFor = LA_NONE;
    return settingsOpenPage(net ? SP_WIFI_NET : SP_LOCK);
  }
  if ((lockFor == LA_UNLOCK || lockFor == LA_CHECK) && boardlock::waitSeconds()) return;  // the screen says how long
  if (k == 11) {
    if (n) lockPin[n - 1] = 0;
  } else if (n < lockdraw::DIGITS) {
    lockPin[n] = k == 10 ? '0' : '1' + k, lockPin[n + 1] = 0;
  }
  lockSay = "";
  beep(2600, 30);
  if (strlen(lockPin) == lockdraw::DIGITS) return lockSubmit();
  redrawSoon();  // once the taps pause
}

// ---- Settings

static String lockAfterText() { return TF(S_LOCK_AFTER_V, lockrule::IDLE_HOURS[boardlock::idleChoice()]); }

static void lockRows(std::vector<ListRow> &rows) {  // Settings > Lock
  auto add = [&](int kind, int id, int icon, String title, String summary) { rows.push_back({kind, id, icon, title, summary, false}); };
  add(ROW_BACK, -1, -1, T(S_SET_LOCK), "");
  if (!boardlock::on()) {
    add(ROW_INFO, -1, -1, "", T(S_LOCK_WHAT));
    add(ROW_HEADER, -1, -1, "", "");
    add(ROW_LINK, 800, SI_LOCK, T(S_LOCK_SET), T(S_LOCK_SET_HINT));
    return;
  }
  int n = boardlock::trustedCount();
  add(ROW_LINK, SP_LOCK_AFTER, SI_CLOCK12, T(S_LOCK_AFTER), lockAfterText());
  add(ROW_LINK, SP_WIFI, SI_WIFI, T(S_LOCK_TRUSTED), n ? TF(S_LOCK_TRUSTED_N, n) : String(T(S_LOCK_TRUSTED_NONE)));
  if (boardlock::changing()) add(ROW_LINK, 804, SI_CHECK, T(S_LOCK_PARTLY), T(S_LOCK_PARTLY_HINT));
  add(ROW_HEADER, -1, -1, "", "");
  add(ROW_LINK, 803, SI_LOCK, T(S_LOCK_NOW), "");
  add(ROW_LINK, 801, -1, T(S_LOCK_CHANGE), "");
  add(ROW_LINK, 802, -1, T(S_LOCK_OFF), T(S_LOCK_OFF_HINT));
}

static void lockAfterRows(std::vector<ListRow> &rows) {
  rows.push_back({ROW_BACK, -1, -1, T(S_LOCK_AFTER), "", false});
  for (int i = 0; i < lockrule::IDLE_CHOICES; i++)
    rows.push_back({ROW_RADIO, i, -1, TF(S_LOCK_AFTER_V, lockrule::IDLE_HOURS[i]), "", boardlock::idleChoice() == i});
  rows.push_back({ROW_INFO, -1, -1, "", TF(S_LOCK_CAP, lockrule::PROOF_HOURS / 24), false});
}

static void lockSettingsTap(int id) {  // 800..804
  if (id == 803) return lockNow();
  if (id == 804) return lockRestart(S_LOCK_TURNING_ON);
  if (id == 801) return lockOpenPad(LA_CHECK, LT_CHANGE);
  if (id == 802) return lockOpenPad(LA_CHECK, LT_OFF);
  lockAsk(LA_SET, LT_NONE);
  if (!boardlock::chipHasKey()) lockMode = LM_CHIP;  // the permanent step: asked first
  settingsOpenPage(SP_PIN);
}

static void lockTrustTap() {  // a network's page: Trusted
  std::vector<WifiCred> nets = cfg::wifiNetworks();
  if (wifiNetOpen < 0 || wifiNetOpen >= (int)nets.size()) return;
  const WifiCred &n = nets[wifiNetOpen];
  if (boardlock::trusted(n.ssid, n.pass)) {
    boardlock::setTrusted(n.ssid, n.pass, false);
    return render(false);
  }
  lockTrustSsid = n.ssid;
  lockOpenPad(LA_CHECK, LT_TRUST);
}

// ---- when it's due

static bool lockOnTrusted() {
  if (!netUp()) return false;
  String on = netName();
  for (const WifiCred &w : cfg::wifiNetworks())
    if (w.ssid == on && boardlock::trusted(w.ssid, w.pass)) return true;
  return false;
}

// The loop.
static void lockTick() {
  static uint32_t at, renewedAt;
  if (!boardlock::on() || setupMode || millis() - at < 1000) return;
  at = millis();
  int32_t quiet = (int32_t)(at - lastActivity);
  boardlock::used(quiet > 0 ? quiet : 0);
  if (!renewedAt || at - renewedAt > 60000) {
    renewedAt = at;
    if (lockOnTrusted()) boardlock::proved();
  }
  if (screen == SCREEN_APP && app == APP_SETTINGS && settingsPage == SP_PIN && lockMode == LM_PAD && lockFor == LA_CHECK &&
      lockWaitText() != lockWaitShown)
    render(false);
  if (quiet < 20000 || voiceBusy || notesPending() || wifiJoining || photoStoreBusy()) return;
  if (boardlock::due()) return lockNow();
  boardlock::clearTick();
}

// Old copies are still being written over (a few minutes, once): no sleep by itself until then.
static bool lockClearing() { return boardlock::clearing() && (now.usb || now.percent > 20); }

// setup(), a wake with the PIN due: is a trusted network here? Joining it is
// the proof: it takes the right password on both sides, so a network that
// only has the name doesn't count.
static bool lockRenew() {
  std::vector<WifiCred> nets;
  for (const WifiCred &w : cfg::wifiNetworks())
    if (boardlock::trusted(w.ssid, w.pass)) nets.push_back(w);
  if (nets.empty()) return false;
  setCpuFrequencyMhz(240);
  std::vector<NetSeen> seen;
  String why;
  if (!netScan(seen, why)) return false;
  for (const NetSeen &s : seen)
    for (const WifiCred &w : nets)
      if (s.secure && s.ssid == w.ssid && netJoin(w.ssid, w.pass, why, 10000)) {
        boardlock::proved();
        Serial.println("lock: on a trusted network, the countdown starts again");
        return true;
      }
  return false;
}

// The sleep screen of a locked board: the clock, or a padlock in place of what was there.
static void lockSleepScreen() {
  sleepingNow = true;
  sleepFaceSwap();
  canvas->fillScreen(PAPER);
  canvas->setTextColor(INK);
  if (sleepFaceOn()) return sleepFaceRender(true);
  fdraw::measure = textW;
  lockdraw::asleep(*canvas, W, H, lockFonts(), T(S_LOCK_LOCKED), T(S_LOCK_ASLEEP));
  show(true);
}

// setup(), before anything private is read. A wake by the timer that wasn't
// for the clock goes back to sleep from here.
static void lockWake(bool byTimer, bool clock) {
  bool locking = boardlock::on() && boardlock::open() && boardlock::due() && !lockRenew();
  if (locking) boardlock::lock();
  if (!byTimer || clock) return;
  if (locking) lockSleepScreen();
  sleepHardware();
}

// ---- the lock screen: setup() stays here until the PIN is right

static void lockRun() {
  lockScreenOn = true, lockDone = false;
  lockAsk(LA_UNLOCK, LT_NONE);
  keyboardShown = false;
  tapCatch.begin();
  lockShow(true);
  lastActivity = millis();
  bool okUp = false;
  int turnSeen = -1;
  uint32_t turnAt = 0, second = 0;
  while (!lockDone) {
    powerTick();
    while (Serial.available()) Serial.read();  // what the port is sent while locked is never acted on
    if (updPendingVerify() && millis() > 60000) updMarkGood("a minute at the lock screen");
    if (touchOk) {
      GTPoint points[GT911::kMaxTouchPoints];
      int8_t fingers = touch.read_points(points);
      int x = 0, y = 0;
      if (fingers > 0) touchToScreen(points[0], x, y), lastActivity = millis();
      tapCatch.report(fingers, x, y, millis());
    }
    if (tapCatch.count) {
      tapcatch::Point taps[tapcatch::MOST];
      int n = tapCatch.count;
      for (int i = 0; i < n; i++) taps[i] = tapCatch.taps[i];
      tapCatch.count = 0;
      const uint32_t scene = lockScene;
      for (int i = 0; i < n && scene == lockScene; i++) lockTap(taps[i].x, taps[i].y);
      lastActivity = millis();
      continue;
    }
    if (redrawDue && !tapCatch.down && millis() - redrawAskedAt > REDRAW_AFTER_MS) lockShow(false);
    bool ok = digitalRead(PIN_BTN_OK) == LOW;
    if (!ok) okUp = true;
    if ((ok && okUp) || (!timerRunning && millis() - lastActivity > 60000)) {  // OK, or a minute untouched: asleep
      updMarkGood("deep sleep");
      lockSleepScreen();
      sleepHardware();
    }
    if (millis() - turnAt > 500) {
      turnAt = millis();
      int wanted = wantedRotation();
      if (wanted != rotation && wanted == turnSeen) {
        setRotation(wanted);
        lockScene++;
        lockShow(true);
      }
      turnSeen = wanted;
    }
    if (millis() - second > 1000) {
      second = millis();
      if (lockMode == LM_PAD && lockWaitText() != lockWaitShown) lockShow(false);
      if (timerRunning && (long)(timerRingsAt - millis()) <= 0) {  // a timer from before rings here too
        timerRunning = pomoOn = false;
        timerSave();
        for (int k = 0; k < 12; k++) tone(PIN_BUZZER, 2800, 90), delay(k % 3 == 2 ? 500 : 160);
        noTone(PIN_BUZZER);
      }
    }
    delay(10);
  }
  while (Serial.available()) Serial.read();
  lockScreenOn = keyboardShown = redrawDue = false;
  lockFor = LA_NONE;
  tapCatch.begin();
  cfg::unlocked();
}

// setup(), once open: the lock was just turned on or off, so what's private changes over.
static void lockConvert() {
  if (!boardlock::changing() || !boardlock::open()) return;
  bool on = boardlock::sealing();
  setCpuFrequencyMhz(240);
  lockNotice(on ? S_LOCK_TURNING_ON : S_LOCK_TURNING_OFF, S_LOCK_MOMENT);
  if (LittleFS.begin(true)) boardlock::convert();
}
