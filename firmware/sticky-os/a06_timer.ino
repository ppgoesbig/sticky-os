// Part of sticky-os.ino, split out by the fork to keep files readable: The Timer app (with the fork's Focus cycle).
// Arduino joins the sketch's .ino files in name order after sticky-os.ino, so the
// a01_ ... a11_ prefixes keep the original order (and everything declared above).

// ---------------------------------------------------------------- timer

// Fork: the last button is Focus (0 here), a Pomodoro cycle, in place of upstream's 60 min:
// 25 min of focus, a 5 min break, and after the fourth focus a 15 min one; Stop ends it.
// v1.16.2: the first is Custom (-1), in 1 min's place: a keypad for any length.
static const int TIMER_PRESETS[] = {-1, 3, 5, 10, 25, 0};
static bool timerTyping;      // fork (v1.16.2): the keypad is up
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

static int timerButtonCount() { return timerRunning ? 3 : 6; }
static const char *timerButtonLabel(int i) {
  static char label[40];
  if (timerRunning) return T(i == 0 ? S_TIMER_PLUS1 : i == 1 ? S_TIMER_PLUS5 : S_TIMER_STOP);
  if (!TIMER_PRESETS[i]) return T(S_TIMER_FOCUS);
  if (TIMER_PRESETS[i] < 0) return T(S_TIMER_CUSTOM);
  snprintf(label, sizeof label, T(TIMER_PRESETS[i] == 60 ? S_TIMER_HOUR : S_MIN_SHORT), TIMER_PRESETS[i]);
  return label;
}

static void timerButton(int i, int &x, int &y, int &w, int &h) {
  int count = timerButtonCount(), cols = TALL ? (timerRunning ? 1 : 2) : 3;
  int rows = (count + cols - 1) / cols;
  h = 64, w = (W - 48 - (cols - 1) * 16) / cols;
  x = 24 + (i % cols) * (w + 16);
  y = H - 24 - rows * (h + 14) + 14 + (i / cols) * (h + 14);
}

// v1.16.2: the keypad's keys: 0..8 the digits 1..9, 9 Del, 10 the digit 0, 11 Start, 12 Cancel.
static void timerKey(int i, int &x, int &y, int &w, int &h) {
  if (i == 12) {  // under the digits
    w = 200, h = 56;
    x = (TALL ? W / 2 : 24 + 448 / 2) - w / 2;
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
  textCentre(cx, below + 44, &FreeSans12pt7b, T(S_TIMER_PAD_HINT));
  for (int i = 0; i < 13; i++) {
    int bx, by, w, h;
    timerKey(i, bx, by, w, h);
    bool start = i == 11, live = !start || timerEntryMin() > 0;
    if (start && live) canvas->fillRoundRect(bx, by, w, h, 16, INK);
    else {
      canvas->drawRoundRect(bx, by, w, h, 16, INK);
      if (live) canvas->drawRoundRect(bx + 1, by + 1, w - 2, h - 2, 15, INK);
    }
    char d[2] = {(char)(i < 9 ? '1' + i : '0'), 0};
    const char *label = i == 9 ? T(S_TIMER_DEL) : i == 11 ? T(S_TIMER_START) : i == 12 ? T(S_TIMER_CANCEL) : d;
    bool big = i < 9 || i == 10;
    canvas->setTextColor(start && live ? PAPER : INK);
    textCentre(bx + w / 2, by + h / 2 + (big ? 13 : 9), big ? &FreeSansBold18pt7b : &FreeSansBold12pt7b, label);
    canvas->setTextColor(INK);
  }
}

static void timerPadTap(int x, int y) {
  for (int i = 0; i < 13; i++) {
    int bx, by, w, h;
    timerKey(i, bx, by, w, h);
    if (x < bx || x >= bx + w || y < by || y >= by + h) continue;
    size_t len = strlen(timerEntry);
    if (i == 12) timerTyping = false;
    else if (i == 9) { if (len) timerEntry[len - 1] = 0; }
    else if (i == 11) {
      int minutes = timerEntryMin();
      if (minutes <= 0) return;
      timerTyping = false;
      pomoOn = false;
      pomoPhase(minutes);
      Serial.printf("timer: custom, %d min\n", minutes);
    } else if (len < 4 && !(len == 0 && i == 10)) {  // no leading zero
      timerEntry[len] = i == 10 ? '0' : '1' + i;
      timerEntry[len + 1] = 0;
    }
    beep(2600, 30);
    render(false);
    return;
  }
}

static void drawTimer() {
  timerDrawnAt = millis();
  if (timerTyping && !timerRunning) return drawTimerPad();
  int left = timerRunning ? timerSecondsLeft() : timerMinutes * 60;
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
  if (timerRunning) {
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
  } else if (timerSay.length()) utf8Copy(line, timerSay.c_str(), sizeof line);
  else utf8Copy(line, T(S_TIMER_TAP), sizeof line);
  textCentre(W / 2, below + (TALL ? 60 : 40), TALL ? &FreeSansBold18pt7b : &FreeSansBold12pt7b, line);

  for (int i = 0; i < timerButtonCount(); i++) {
    int bx, by, w, h;
    timerButton(i, bx, by, w, h);
    bool stop = timerRunning && i == 2;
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
  if (timerTyping && !timerRunning) return timerPadTap(x, y);
  for (int i = 0; i < timerButtonCount(); i++) {
    int bx, by, w, h;
    timerButton(i, bx, by, w, h);
    if (x < bx || x >= bx + w || y < by || y >= by + h) continue;
    if (!timerRunning && TIMER_PRESETS[i] < 0) {  // v1.16.2: Custom: the keypad, with the last length
      timerTyping = true;
      int m = timerMinutes > 0 ? timerMinutes : 0;
      if (m) snprintf(timerEntry, sizeof timerEntry, "%d", m / 60 * 100 + m % 60);
      else timerEntry[0] = 0;
      beep(2600, 30);
      render(false);
      return;
    } else if (!timerRunning) {
      pomoOn = !TIMER_PRESETS[i];
      pomoRound = 1, pomoBreak = false;
      pomoPhase(pomoOn ? POMO_FOCUS_MIN : TIMER_PRESETS[i]);
    } else if (i < 2) {
      timerRingsAt += (i == 0 ? 1 : 5) * 60000UL;
      timerTotalS = max(timerTotalS + (i == 0 ? 1 : 5) * 60, timerSecondsLeft());
    }
    else timerRunning = false, pomoOn = false, timerSay = T(S_TIMER_STOPPED);
    timerSave();
    Serial.printf("timer: %s, %d s left\n", timerRunning ? "running" : "stopped", timerSecondsLeft());
    beep(2600, 30);
    render(false);
    return;
  }
}

// The time is up: show the timer whatever is on screen, and ring (even with sounds off).
static void timerRing() {
  if (pomoOn) {  // fork: the Focus cycle goes on by itself, with a short ring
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
    screen = SCREEN_APP;
    app = APP_TIMER;
    noteOpen = -1;
    render(false);
    for (int k = 0; k < (pomoBreak ? 2 : 3); k++) {
      tone(PIN_BUZZER, 2800, 120);
      delay(220);
    }
    noTone(PIN_BUZZER);
    lastActivity = millis();
    return;
  }
  timerRunning = false;
  timerSave();
  time_t t = time(nullptr);
  char line[64];
  tStrftime(line, sizeof line, T(timeKnown() ? S_TIMER_UP_AT : S_TIMER_UP), localtime(&t));
  timerSay = line;
  Serial.println("timer: ringing");
  screen = SCREEN_APP;
  app = APP_TIMER;
  noteOpen = -1;
  render(false);
  for (int round = 0; round < 4; round++) {
    for (int k = 0; k < 3; k++) {
      tone(PIN_BUZZER, 2800, 90);
      delay(160);
    }
    noTone(PIN_BUZZER);
    delay(500);
    if (digitalRead(PIN_BTN_OK) == LOW || digitalRead(PIN_BTN_UP) == LOW || digitalRead(PIN_BTN_DOWN) == LOW) break;
  }
  noTone(PIN_BUZZER);
  lastActivity = millis();
}
