// Part of sticky-os.ino, split out by the fork to keep files readable: The Timer app (with the fork's Focus cycle).
// Arduino joins the sketch's .ino files in name order after sticky-os.ino, so the
// a01_ ... a11_ prefixes keep the original order (and everything declared above).

// ---------------------------------------------------------------- timer

// Fork: the last button is Focus (0 here), a Pomodoro cycle, in place of upstream's 60 min:
// 25 min of focus, a 5 min break, and after the fourth focus a 15 min one; Stop ends it.
static const int TIMER_PRESETS[] = {1, 3, 5, 10, 25, 0};
static uint32_t timerDrawnAt;
static bool pomoOn;      // the Focus cycle is running
static int pomoRound;    // 1..4: which focus this is (or the break after it)
static bool pomoBreak;   // in a break
static const int POMO_FOCUS_MIN = 25, POMO_BREAK_MIN = 5, POMO_LONG_MIN = 15, POMO_ROUNDS = 4;
static void pomoPhase(int minutes) {
  timerMinutes = minutes;
  timerRingsAt = millis() + minutes * 60000UL;
  timerRunning = true;
  timerSay = "";
}

static int timerButtonCount() { return timerRunning ? 3 : 6; }
static const char *timerButtonLabel(int i) {
  static char label[40];
  if (timerRunning) return T(i == 0 ? S_TIMER_PLUS1 : i == 1 ? S_TIMER_PLUS5 : S_TIMER_STOP);
  if (!TIMER_PRESETS[i]) return T(S_TIMER_FOCUS);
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

static void drawTimer() {
  timerDrawnAt = millis();
  int left = timerRunning ? timerSecondsLeft() : timerMinutes * 60;
  int mm = left / 60, ss = left % 60;
  bool hours = mm >= 100;
  int digits[4] = {hours ? 9 : mm / 10, hours ? 9 : mm % 10, ss / 10, ss % 10};
  const int DW = TALL ? 72 : 76, DH = DW * 7 / 4, TH = DW * 22 / 100, GAP = DW * 18 / 100, COLON = DW * 42 / 100;
  int x = (W - (4 * DW + 2 * GAP + COLON)) / 2, y = BODY_Y + (TALL ? 70 : 22);
  for (int i = 0; i < 4; i++) {
    segmentDigit(x, y, DW, DH, TH, digits[i]);
    x += DW + (i == 1 ? 0 : GAP);
    if (i == 1) {
      canvas->fillCircle(x + COLON / 2, y + DH / 3, TH / 2, INK);
      canvas->fillCircle(x + COLON / 2, y + DH * 2 / 3, TH / 2, INK);
      x += COLON;
    }
  }
  char line[64];
  if (timerRunning) {
    time_t end = time(nullptr) + left;
    tStrftime(line, sizeof line, T(timeKnown() ? S_TIMER_RINGS : S_TIMER_RUNNING), localtime(&end));
    if (pomoOn) {  // fork: "Focus 2 of 4 · rings at 14:32" / "Break · rings at 14:32"
      String phase = pomoBreak ? String(T(S_POMO_BREAK)) : TF(S_POMO_FOCUS_N, pomoRound, POMO_ROUNDS);
      String all = phase + " \xC2\xB7 " + line;
      utf8Copy(line, all.c_str(), sizeof line);
    }
  } else if (timerSay.length()) utf8Copy(line, timerSay.c_str(), sizeof line);
  else utf8Copy(line, T(S_TIMER_TAP), sizeof line);
  textCentre(W / 2, y + DH + (TALL ? 60 : 42), TALL ? &FreeSansBold18pt7b : &FreeSansBold12pt7b, line);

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
  for (int i = 0; i < timerButtonCount(); i++) {
    int bx, by, w, h;
    timerButton(i, bx, by, w, h);
    if (x < bx || x >= bx + w || y < by || y >= by + h) continue;
    if (!timerRunning) {
      pomoOn = !TIMER_PRESETS[i];
      pomoRound = 1, pomoBreak = false;
      pomoPhase(pomoOn ? POMO_FOCUS_MIN : TIMER_PRESETS[i]);
    } else if (i < 2) timerRingsAt += (i == 0 ? 1 : 5) * 60000UL;
    else timerRunning = false, pomoOn = false, timerSay = T(S_TIMER_STOPPED);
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
