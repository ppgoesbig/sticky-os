// Fork: the microphone, with a countdown on the Listening banner: a row of dots,
// one going every three seconds, and the seconds left once few remain.
// The recording runs on the loop, which must read the microphone every 90 ms
// or lose sound, and a refresh takes longer than that: so a task of its own
// draws while the loop records. Nothing else draws meanwhile (the loop does
// all the rest), and voiceRecord() waits for the task to end before it returns.

static volatile bool recStop;
static SemaphoreHandle_t recDone;

static void recDotsTask(void *) {
  while (!recStop) {
    int left = (micLeftMs() + REC_DOT_MS - 1) / REC_DOT_MS;
    if (left < recDots) {
      recDots = left;
      recTick = true;
      show(false);  // draws the banner again, over itself
      recTick = false;
    }
    vTaskDelay(pdMS_TO_TICKS(50));
  }
  xSemaphoreGive(recDone);
  vTaskDelete(nullptr);
}

// micRecord(), with the countdown. The Listening banner is on screen already.
static size_t voiceRecord(bool (*keepGoing)(), int16_t **pcm) {
  if (!recDone) recDone = xSemaphoreCreateBinary();
  recStop = false;
  voiceSaidUntil = 0;
  micLeftReset();
  bool dots = recDone && xTaskCreatePinnedToCore(recDotsTask, "recdots", 8192, nullptr, 1, nullptr, 0) == pdPASS;
  if (!dots) Serial.println("mic: no countdown, no memory for its task");
  size_t n = micRecord(keepGoing, pcm);
  recStop = true;
  if (dots) xSemaphoreTake(recDone, portMAX_DELAY);  // half a second at most, when it's drawing
  recDots = REC_DOTS;
  return n;
}

// ---- speaking without leaving the screen you're on

// Can the page stay while `own` (Notes, Ask) listens? Not on that app itself,
// which shows its own state, nor over a photo in greys (black and white can't be drawn over it).
static bool voiceCanStay(int own) {
  return !greyShown && !setupMode && !revertNotice && screen != SCREEN_WELCOME && !(screen == SCREEN_APP && app == own);
}

// The banner over the page as it is: only the top of the screen changes.
static void voiceBannerShow() {
  voiceSaidUntil = 0;
  showTick = true;
  show(false);
}

// What came of a note, in the banner for a while; a tap on it opens Notes.
static void voiceSay(const String &what) {
  voiceDid(VS_PLAIN, what);
  render(false);
}

// What the assistant did (VS_...), for the banner: the next render() shows it.
static void voiceDid(int kind, const String &what) {
  voiceSaid = what, voiceSaidKind = kind;
  voiceSaidUntil = what.length() ? max<uint32_t>(1, millis() + 8000) : 0;
}

// The banner's picture, in the 28 x 28 square at x, y, white on the black: a tick in a
// ring once it's done, and the assistant's sparkle for an answer.
static void voiceDidIcon(int x, int y) {
  if (voiceSaidKind == VS_PLAIN) {
    int cx = x + 14, cy = y + 14, r = 13, w = 4;
    canvas->fillTriangle(cx, cy - r, cx - w, cy, cx + w, cy, PAPER), canvas->fillTriangle(cx, cy + r, cx - w, cy, cx + w, cy, PAPER);
    canvas->fillTriangle(cx - r, cy, cx, cy - w, cx, cy + w, PAPER), canvas->fillTriangle(cx + r, cy, cx, cy - w, cx, cy + w, PAPER);
    return;
  }
  canvas->fillCircle(x + 14, y + 14, 14, PAPER);
  for (int k = -1; k <= 1; k++) canvas->drawLine(x + 7, y + 14 + k, x + 12, y + 19 + k, INK), canvas->drawLine(x + 12, y + 19 + k, x + 21, y + 9 + k, INK);
}

// The loop: the banner goes, and the status bar is back.
static void voiceSayTick() {
  if (!voiceSaidUntil || (int32_t)(millis() - voiceSaidUntil) < 0) return;
  voiceSaidUntil = 0;
  showTick = true;
  render(false);
}

// A tap on the banner. False: there's none, the tap is the page's.
static bool voiceBannerTap(int y) {
  const char *hint;
  int state = voiceCardState(hint);
  if (!state || y >= BAR_H + 10) return false;
  if (state == 3) {
    voiceSaidUntil = 0;
    if (voiceSaidKind == VS_TIMER || voiceSaidKind == VS_APP || (screen == SCREEN_APP && app == APP_NOTES)) render(false);  // you're there: the banner goes
    else openApp(APP_NOTES);
  } else if (notesKind() == JOB_DICTATE) {  // the keyboard's Cancel stops that
  } else if (voiceAway) {
    voiceAway = false;
    notesCancel();
    voiceSay(T(S_CANCELLED));
  } else if (app == APP_ASK) askCancel();
  else if (app == APP_NOTES) notesStop();
  else if (app == APP_RECIPES) recipesTap(W / 2, H / 2);  // anywhere on its list cancels
  return true;
}
