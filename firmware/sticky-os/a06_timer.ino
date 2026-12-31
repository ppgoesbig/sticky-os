// Part of sticky-os.ino, split out by the fork to keep files readable: The Timer app (with the fork's Focus cycle).
// Arduino joins the sketch's .ino files in name order after sticky-os.ino, so the
// a01_ ... a11_ prefixes keep the original order (and everything declared above).

// ---------------------------------------------------------------- timer

// Fork: with no timer running the app is a keypad for any length, in place of upstream's
// six lengths. It opens at 0:00, with three shortcuts under the digits: 5 min, 10 min and
// Focus (0 here), a Pomodoro cycle: 25 min of focus, a 5 min break, and after the fourth
// focus a 15 min one; Stop ends it.
static const int TIMER_QUICK[] = {5, 10, 0};
static char timerEntry[5];    // the digits typed, filling h:mm from the right ("130": 1 h 30 min)
static int timerEntryMin() {  // the typed length in minutes
  int n = atoi(timerEntry[0] ? timerEntry : "0");
  return n / 100 * 60 + n % 100;
}
static uint32_t timerDrawnAt;
static int timerDrawnLeft = -1;  // fork: the seconds left as last drawn: the screen ticks each second
static bool pomoOn;      // the Focus cycle is running
static int pomoRound;    // 1..4: which focus this is (or the break after it)
static bool pomoBreak;   // in a break
static const int POMO_FOCUS_MIN = 25, POMO_BREAK_MIN = 5, POMO_LONG_MIN = 15, POMO_ROUNDS = 4;
static int timerTotalS = 1;  // fork: the running timer's whole length, +1 and +5 included: its bar
static void timerSave();
static void pomoPhase(int minutes) {
  timerEntry[0] = 0;  // the keypad is back at 0:00 once this one ends
  timerMinutes = minutes;
  timerTotalS = minutes * 60;
  timerRingsAt = millis() + minutes * 60000UL;
  timerRunning = true;
  timerSay = "";
  timerSave();
}

// Fork: a running timer survives a restart. millis() starts again from 0 at
// every start, so the ring time is kept as clock time in NVS, written only
// when it changes (start, +1, +5, Stop, each Focus phase, the ring).
static void timerSave() {
  if (!timerRunning || !timeKnown()) {
    if (prefs.isKey("tmr_end")) prefs.remove("tmr_end");
    return;
  }
  prefs.putULong("tmr_end", (uint32_t)(time(nullptr) + timerSecondsLeft()));
  prefs.putInt("tmr_tot", timerTotalS);
  prefs.putInt("tmr_min", timerMinutes);
  prefs.putInt("tmr_pomo", pomoOn ? pomoRound * 2 + (pomoBreak ? 1 : 0) : 0);
}

// setup(), once the clock chip has given the time: a timer that was running
// carries on, on screen. One that ran out while the board was down rings now
// (if that was under an hour ago).
static void timerRestore() {
  if (!prefs.isKey("tmr_end")) return;
  long left = (long)prefs.getULong("tmr_end", 0) - (long)time(nullptr);
  if (!timeKnown() || left < -3600 || left > 100 * 3600L) {
    prefs.remove("tmr_end");
    return;
  }
  int pomo = prefs.getInt("tmr_pomo", 0);
  pomoOn = pomo > 0, pomoRound = constrain(pomo / 2, 1, POMO_ROUNDS), pomoBreak = pomo & 1;
  timerMinutes = prefs.getInt("tmr_min", timerMinutes);
  timerTotalS = max<int>(1, prefs.getInt("tmr_tot", 1));
  timerRunning = true;
  timerRingsAt = millis() + (uint32_t)max(0L, left) * 1000UL;  // 0 left: the loop rings it at once
  timerSay = "";
  screen = SCREEN_APP, app = APP_TIMER;
  Serial.printf("timer: carried on after a restart, %ld s left\n", left);
}

// The buttons while it runs: +1, +5, Stop.
static const char *timerButtonLabel(int i) { return T(i == 0 ? S_TIMER_PLUS1 : i == 1 ? S_TIMER_PLUS5 : S_TIMER_STOP); }

static void timerButton(int i, int &x, int &y, int &w, int &h) {
  int cols = TALL ? 1 : 3, rows = 3 / cols;
  h = 64, w = (W - 48 - (cols - 1) * 16) / cols;
  x = 24 + (i % cols) * (w + 16);
  y = H - 24 - rows * (h + 14) + 14 + (i / cols) * (h + 14);
}

// The keypad's keys: 0..8 the digits 1..9, 9 Del, 10 the digit 0, 11 Start, 12..14 TIMER_QUICK.
static const int TIMER_KEYS = 15;
static void timerKey(int i, int &x, int &y, int &w, int &h) {
  if (i >= 12) {  // under the digits
    int across = TALL ? W - 48 : 448;
    w = (across - 2 * 12) / 3, h = 56;
    x = 24 + (i - 12) * (w + 12);
    y = BODY_Y + (TALL ? 244 : 300);
    return;
  }
  int left = TALL ? 24 : 496, top = TALL ? BODY_Y + 320 : BODY_Y + 24, gap = 12;
  w = ((TALL ? W - 48 : W - 24 - left) - 2 * gap) / 3;
  h = TALL ? 92 : (H - 24 - top - 3 * gap) / 4;
  x = left + (i % 3) * (w + gap);
  y = top + (i / 3) * (h + gap);
}

static void drawTimerPad() {
  char line[16];
  int n = atoi(timerEntry[0] ? timerEntry : "0");
  snprintf(line, sizeof line, "%d:%02d", n / 100, n % 100);
  int cx = TALL ? W / 2 : 24 + 448 / 2, y = BODY_Y + (TALL ? 50 : 90);
  int below = y + bigTime(&ClockDigits120, line, cx, y);
  // "Time's up (14:32)" or "Stopped" until the next length is typed.
  bool say = timerSay.length();
  textCentre(cx, below + 44, say ? &FreeSansBold12pt7b : &FreeSans12pt7b, say ? timerSay.c_str() : T(S_TIMER_PAD_HINT));
  for (int i = 0; i < TIMER_KEYS; i++) {
    int bx, by, w, h;
    timerKey(i, bx, by, w, h);
    bool start = i == 11, live = !start || timerEntryMin() > 0;
    if (start && live) canvas->fillRoundRect(bx, by, w, h, 16, INK);
    else {
      canvas->drawRoundRect(bx, by, w, h, 16, INK);
      if (live) canvas->drawRoundRect(bx + 1, by + 1, w - 2, h - 2, 15, INK);
    }
    char d[2] = {(char)(i < 9 ? '1' + i : '0'), 0};
    char quick[40];
    if (i >= 12) snprintf(quick, sizeof quick, T(S_MIN_SHORT), TIMER_QUICK[i - 12]);
    const char *label = i == 9 ? T(S_TIMER_DEL) : i == 11 ? T(S_TIMER_START) : i < 12 ? d : TIMER_QUICK[i - 12] ? quick : T(S_TIMER_FOCUS);
    bool big = i < 9 || i == 10;
    canvas->setTextColor(start && live ? PAPER : INK);
    textCentre(bx + w / 2, by + h / 2 + (big ? 13 : 9), big ? &FreeSansBold18pt7b : &FreeSansBold12pt7b, label);
    canvas->setTextColor(INK);
  }
}

static void timerPadTap(int x, int y) {
  for (int i = 0; i < TIMER_KEYS; i++) {
    int bx, by, w, h;
    timerKey(i, bx, by, w, h);
    if (x < bx || x >= bx + w || y < by || y >= by + h) continue;
    size_t len = strlen(timerEntry);
    if (i >= 12) {
      int minutes = TIMER_QUICK[i - 12];
      pomoOn = !minutes;
      pomoRound = 1, pomoBreak = false;
      pomoPhase(pomoOn ? POMO_FOCUS_MIN : minutes);
      Serial.printf("timer: %s, %d min\n", pomoOn ? "focus" : "shortcut", timerMinutes);
    } else if (i == 9) {
      if (len) timerEntry[len - 1] = 0;
    } else if (i == 11) {
      int minutes = timerEntryMin();
      if (minutes <= 0) return;
      pomoOn = false;
      pomoPhase(minutes);
      Serial.printf("timer: typed, %d min\n", minutes);
    } else if (len < 4 && !(len == 0 && i == 10)) {  // no leading zero
      timerEntry[len] = i == 10 ? '0' : '1' + i;
      timerEntry[len + 1] = 0;
      timerSay = "";
    }
    beep(2600, 30);
    render(false);
    return;
  }
}

static void drawTimer() {
  timerDrawnAt = millis();
  if (!timerRunning) return drawTimerPad();
  int left = timerSecondsLeft();
  timerDrawnLeft = left;
  int hh = left / 3600, mm = left / 60, ss = left % 60;
  char line[64];
  // Fork: real digits, as big as the clock's across, and while it runs a bar
  // under them that empties as the time runs out. v1.16.2: an hour or more is
  // h:mm:ss, smaller (h:mm upright, where seconds don't fit across).
  const GFXfont *digits = TALL ? &ClockDigits120 : &ClockDigits178;
  if (hh && TALL) snprintf(line, sizeof line, "%d:%02d", hh, mm % 60);
  else if (hh) snprintf(line, sizeof line, "%d:%02d:%02d", hh, mm % 60, ss), digits = &ClockDigits120;
  else snprintf(line, sizeof line, "%02d:%02d", mm, ss);
  int y = BODY_Y + (TALL ? 70 : 24) + (digits == &ClockDigits120 && !TALL ? 29 : 0);
  int below = y + bigTime(digits, line, W / 2, y) + (digits == &ClockDigits120 && !TALL ? 29 : 0);
  int bw = TALL ? W - 80 : 600, bh = 18, bx = (W - bw) / 2, by = below + (TALL ? 30 : 22);
  canvas->drawRoundRect(bx, by, bw, bh, bh / 2, INK);
  canvas->drawRoundRect(bx + 1, by + 1, bw - 2, bh - 2, bh / 2 - 1, INK);
  int inner = bw - 10, fill = (int)((long)inner * min(left, timerTotalS) / max(timerTotalS, 1));
  if (fill > 0) canvas->fillRoundRect(bx + 5, by + 5, max(fill, bh - 10), bh - 10, (bh - 10) / 2, INK);
  below = by + bh;
  time_t end = time(nullptr) + left;
  tStrftime(line, sizeof line, T(timeKnown() ? S_TIMER_ENDS : S_TIMER_RUNNING), localtime(&end));
  if (pomoOn) {  // fork: "Focus 2 of 4   > 2:32 PM" / "Break   > 2:32 PM"
    String phase = pomoBreak ? String(T(S_POMO_BREAK)) : TF(S_POMO_FOCUS_N, pomoRound, POMO_ROUNDS);
    String all = phase + "   " + line;
    utf8Copy(line, all.c_str(), sizeof line);
  }
  const GFXfont *endFont = TALL ? &FreeSansBold18pt7b : &FreeSansBold12pt7b;
  int endY = below + (TALL ? 60 : 40), mark = settings.mute ? 40 : 0;  // fork: muted, a crossed-out speaker after it: it won't ring
  if (textW(endFont, line) + mark > W - 32) endFont = &FreeSansBold12pt7b;
  textCentre((W - mark) / 2, endY, endFont, line);
  if (mark) fdraw::iconSound(*canvas, (W - mark + textW(endFont, line)) / 2 + 26, endY - (endFont == &FreeSansBold12pt7b ? 8 : 12), 26, false, INK);

  for (int i = 0; i < 3; i++) {
    int bx, by, w, h;
    timerButton(i, bx, by, w, h);
    bool stop = i == 2;
    if (stop) canvas->fillRoundRect(bx, by, w, h, 16, INK);
    else {
      canvas->drawRoundRect(bx, by, w, h, 16, INK);
      canvas->drawRoundRect(bx + 1, by + 1, w - 2, h - 2, 15, INK);
    }
    canvas->setTextColor(stop ? PAPER : INK);
    textCentre(bx + w / 2, by + h / 2 + 9, &FreeSansBold12pt7b, timerButtonLabel(i));
    canvas->setTextColor(INK);
  }
}

static void timerTap(int x, int y) {
  if (!timerRunning) return timerPadTap(x, y);
  for (int i = 0; i < 3; i++) {
    int bx, by, w, h;
    timerButton(i, bx, by, w, h);
    if (x < bx || x >= bx + w || y < by || y >= by + h) continue;
    if (i < 2) {
      timerRingsAt += (i == 0 ? 1 : 5) * 60000UL;
      timerTotalS = max(timerTotalS + (i == 0 ? 1 : 5) * 60, timerSecondsLeft());
    } else timerRunning = false, pomoOn = false, timerSay = T(S_TIMER_STOPPED);
    timerSave();
    Serial.printf("timer: %s, %d s left\n", timerRunning ? "running" : "stopped", timerSecondsLeft());
    beep(2600, 30);
    render(false);
    return;
  }
}

// Fork: the whole screen the other way round, black for white.
static void flashFlip() {
  uint8_t *b = canvas->getBuffer();
  for (size_t i = 0, n = (W + 7) / 8 * H; i < n; i++) b[i] ^= 0xFF;
  catchTaps = true;   // a tap during the refresh counts (fork_taps.ino)
  showMoving = true;  // never the slow, clean refresh half way
  show(false);
}

// Fork: the picture on screen flashes, `flashes` times black and back, about one a
// second, with `beeps` beeps each time unless muted. A button or a tap stops it, and does
// nothing else. A clean refresh at the end takes off the ghosts.
static void timerAlert(int flashes, int beeps, int beepMs, int everyMs) {
  upPresses = downPresses = okPresses = 0;  // counted by their interrupts, also during a refresh
  GTPoint points[GT911::kMaxTouchPoints];
  auto stopped = [&] {
    return upPresses || downPresses || okPresses || tapCatch.count || tapCatch.down || (touchOk && touch.read_points(points) > 0);
  };
  bool stop = false;
  for (int i = 0; i < flashes && !stop; i++) {
    flashFlip();
    stop = stopped();
    for (int k = 0; k < beeps && !stop; k++) {
      if (!settings.mute) tone(PIN_BUZZER, 2800, beepMs);
      delay(everyMs);
      stop = stopped();
    }
    noTone(PIN_BUZZER);
    flashFlip();
    stop = stop || stopped();
  }
  if (stop) {  // let go first, so that it isn't also a press or a tap
    for (uint32_t t = millis(); millis() - t < 1500 &&
         (digitalRead(PIN_BTN_OK) == LOW || digitalRead(PIN_BTN_UP) == LOW || digitalRead(PIN_BTN_DOWN) == LOW);) delay(20);
    if (touchOk) waitForLift();
  }
  tapCatch.count = 0, tapCatch.down = false;
  render(true);
  upPresses = downPresses = okPresses = 0;
  lastActivity = millis();
}

// The time is up: show the timer whatever is on screen, flash it (fork: muted or not)
// and ring (even with button sounds off, but not when muted).
static void timerRing() {
  bool focus = pomoOn;
  if (focus) {  // fork: the Focus cycle goes on by itself, with a short ring
    if (pomoBreak) {
      if (pomoRound >= POMO_ROUNDS) pomoRound = 0;
      pomoRound++;
      pomoBreak = false;
      pomoPhase(POMO_FOCUS_MIN);
    } else {
      pomoBreak = true;
      pomoPhase(pomoRound >= POMO_ROUNDS ? POMO_LONG_MIN : POMO_BREAK_MIN);
    }
    Serial.printf("timer: focus cycle, %s %d\n", pomoBreak ? "break after" : "focus", pomoRound);
  } else {
    timerRunning = false;
    timerSave();
    time_t t = time(nullptr);
    char line[64];
    tStrftime(line, sizeof line, T(timeKnown() ? S_TIMER_UP_AT : S_TIMER_UP), localtime(&t));
    timerSay = line;
    Serial.println("timer: ringing");
  }
  screen = SCREEN_APP;
  app = APP_TIMER;
  noteOpen = -1;
  render(false);
  if (focus) timerAlert(2, pomoBreak ? 2 : 3, 120, 220);
  else timerAlert(4, 3, 90, 160);
}
