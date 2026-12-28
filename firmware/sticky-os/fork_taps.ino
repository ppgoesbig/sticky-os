// Fork: keys tapped while the screen draws the last ones.
//
// A refresh takes about half a second and the loop waits for it, so a key
// tapped in that time went unseen. While the keyboard is redrawn, a task reads
// the touch sensor instead of the loop (never both at once), and the taps are
// typed when the refresh is over. Only from one picture of the keyboard to the
// next: on any other screen a tap during a refresh was aimed at what is going
// away. Its stack is in internal RAM: the I2C driver's interrupt reads the
// transfer from it, also while the flash is written and PSRAM is out of reach.

static SemaphoreHandle_t tapCatchGo, tapCatchDone;
static volatile bool tapCatching;
static uint32_t keysCaught;  // for the serial log

static void tapCatchTask(void *) {
  for (;;) {
    xSemaphoreTake(tapCatchGo, portMAX_DELAY);
    while (tapCatching) {
      GTPoint points[GT911::kMaxTouchPoints];
      int8_t fingers = touch.read_points(points);
      int x = 0, y = 0;
      if (fingers > 0) touchToScreen(points[0], x, y);
      tapCatch.report(fingers, x, y, millis());
      vTaskDelay(pdMS_TO_TICKS(10));
    }
    xSemaphoreGive(tapCatchDone);
  }
}

// show(), before a refresh from one picture of the keyboard to the next.
static bool tapCatchStart() {
  static bool tried, ready;
  if (!touchOk) return false;
  if (!tried) {
    tried = true;
    tapCatchGo = xSemaphoreCreateBinary(), tapCatchDone = xSemaphoreCreateBinary();
    ready = tapCatchGo && tapCatchDone && xTaskCreatePinnedToCore(tapCatchTask, "taps", 3072, nullptr, 2, nullptr, 0) == pdPASS;
    if (!ready) Serial.println("touch: no memory to catch taps during a refresh");
  }
  if (!ready) return false;
  tapCatch.begin();
  tapCatching = true;
  xSemaphoreGive(tapCatchGo);
  return true;
}

// And after it: the sensor is the loop's again.
static void tapCatchStop() {
  tapCatching = false;
  xSemaphoreTake(tapCatchDone, portMAX_DELAY);
}

// The loop: types what was tapped. A tap that changes the screen (Done, Cancel)
// is the last: the rest were for keys that are gone.
static void tapCatchType() {
  if (!tapCatch.count) return;
  tapcatch::Point taps[tapcatch::MOST];
  int n = tapCatch.count;
  for (int i = 0; i < n; i++) taps[i] = tapCatch.taps[i];
  tapCatch.count = 0;  // a tap may refresh the screen, and catch more
  const uint32_t picture = pictures;
  for (int i = 0; i < n && keyboardShown && pictures == picture; i++) {
    lastActivity = millis();
    keysCaught++;
    Serial.printf("touch: tap %d, %d during the refresh (%lu so far)\n", taps[i].x, taps[i].y, (unsigned long)keysCaught);
    tap(taps[i].x, taps[i].y);
  }
  if (pictures != picture) tapCatch.down = false;  // the finger still down was for the picture before
}
