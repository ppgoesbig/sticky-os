// Fork: the Smart home app, a few Home Assistant entities as tiles
// (hass.h has the settings). Lights, switches, fans and the like toggle with
// a tap and show filled when on; sensors show their value and unit.
//
// It reads the states while it's on screen, every HASS_EVERY_S, and right
// after a toggle; OK reads them again now.
//
//   tap a light / switch tile       toggle it
//   tap a sensor tile, or OK        read everything again
//   UP / DOWN, sideways swipes      the next app, as everywhere

static const int HASS_EVERY_S = 60;
// hassBoard, hassError and hassToggleAsk are with the other apps' state in sticky-os.ino.

static int hassCols() { return TALL ? 2 : 4; }
static void hassTile(int i, int n, int &x, int &y, int &w, int &h) {
  int cols = hassCols(), rows = max(1, (n + cols - 1) / cols);
  int top = BODY_Y + 16, bottom = H - 44, gap = 14;
  w = (W - 32 - (cols - 1) * gap) / cols;
  h = min(150, (bottom - top - (rows - 1) * gap) / rows);
  x = 16 + (i % cols) * (w + gap);
  y = top + (i / cols) * (h + gap);
}

static bool hassOn(const HassEntity &e) { return !strcmp(e.state, "on") || !strcmp(e.state, "open") || !strcmp(e.state, "playing"); }

static void drawHass() {
  if (!hassConfigured()) return drawSetupHint(T(S_HASS_SETUP_TITLE), T(S_HASS_SETUP));
  if (!hassBoard) return;
  const HassBoard &b = *hassBoard;
  if (!b.n) {
    textCentre(W / 2, H / 2, &FreeSansBold18pt7b, T(hassError.length() ? S_HASS_CANT : S_HASS_GETTING));
    failureLine(H / 2 + 44, hassError);
    return;
  }
  for (int i = 0; i < b.n; i++) {
    const HassEntity &e = b.e[i];
    int x, y, w, h;
    hassTile(i, b.n, x, y, w, h);
    bool toggle = hassToggleable(e.id), on = toggle && hassOn(e);
    if (on) canvas->fillRoundRect(x, y, w, h, 16, INK);
    else {
      canvas->drawRoundRect(x, y, w, h, 16, INK);
      canvas->drawRoundRect(x + 1, y + 1, w - 2, h - 2, 15, INK);
    }
    canvas->setTextColor(on ? PAPER : INK);
    text(x + 14, y + 28, &FreeSansBold9pt7b, fitted(&FreeSansBold9pt7b, e.name, w - 28).c_str());
    String value = toggle ? String(T(on ? S_ON : S_OFF)) : String(e.state);
    if (!toggle && e.unit[0]) value += String(" ") + e.unit;
    if (!strcmp(e.state, "unavailable") || !strcmp(e.state, "?")) value = T(S_HASS_UNAVAILABLE);
    const GFXfont *vf = textW(&FreeSansBold18pt7b, value.c_str()) <= w - 28 ? &FreeSansBold18pt7b : &FreeSansBold12pt7b;
    text(x + 14, y + h - 22, vf, fitted(vf, value, w - 28).c_str());
    canvas->setTextColor(INK);
  }
  String foot = b.at ? updatedText(b.at, 2) : String("");
  if (hassError.length()) foot = hassError;
  textCentre(W / 2, H - 14, &FreeSans9pt7b, fitted(&FreeSans9pt7b, foot, W - 32).c_str());
}

static void hassTap(int x, int y) {
  xSemaphoreTake(dataLock, portMAX_DELAY);
  int n = hassBoard ? hassBoard->n : 0, hit = -1;
  for (int i = 0; i < n; i++) {
    int tx, ty, w, h;
    hassTile(i, n, tx, ty, w, h);
    if (x >= tx && x < tx + w && y >= ty && y < ty + h) hit = i;
  }
  bool toggle = hit >= 0 && hassToggleable(hassBoard->e[hit].id);
  xSemaphoreGive(dataLock);
  if (hit < 0) return;
  beep(2600, 30);
  if (toggle) hassToggleAsk = hit;
  else fetchAsk[APP_HASS] = true;
}

// On the network task: a toggle asked for, or the states when due (only while on screen).
static void hassNetTick() {
  static uint32_t nextAt;
  static uint8_t fails;
  if (!hassBoard || !hassConfigured()) {
    fetchAsk[APP_HASS] = false;
    hassToggleAsk = -1;
    return;
  }
  int toggle = hassToggleAsk;
  if (toggle >= 0) {
    hassToggleAsk = -1;
    char id[64] = "";
    xSemaphoreTake(dataLock, portMAX_DELAY);
    if (toggle < hassBoard->n) strlcpy(id, hassBoard->e[toggle].id, sizeof id);
    xSemaphoreGive(dataLock);
    String error;
    if (id[0] && !hassToggle(id, error)) {
      xSemaphoreTake(dataLock, portMAX_DELAY);
      hassError = error;
      xSemaphoreGive(dataLock);
    }
    delay(400);  // Home Assistant takes a moment to report the new state
    fetchAsk[APP_HASS] = true;
  }
  bool asked = fetchAsk[APP_HASS];
  if (!asked) {
    if (!(screen == SCREEN_APP && app == APP_HASS)) return;
    if (nextAt && (int32_t)(millis() - nextAt) < 0) return;
    if (aiOnNetwork()) return;
  }
  fetchAsk[APP_HASS] = false;
  HassBoard *fresh = (HassBoard *)heap_caps_calloc(1, sizeof(HassBoard), MALLOC_CAP_SPIRAM);
  if (!fresh) return;
  String error;
  bool ok = hassFetch(*fresh, error);
  xSemaphoreTake(dataLock, portMAX_DELAY);
  if (ok) *hassBoard = *fresh;
  hassError = error;
  xSemaphoreGive(dataLock);
  heap_caps_free(fresh);
  fails = ok ? 0 : min<uint8_t>(fails + 1, 6);
  nextAt = millis() + (ok ? HASS_EVERY_S * 1000UL : backoffMs(fails));
  if (!nextAt) nextAt = 1;
  fetchDone[APP_HASS] = true;
}

// The icon: a house with a small dot of light in it.
static void hassIcon(int cx, int cy, int s, int t) {
  int r = s / 2, roofY = cy - r * 70 / 100, wallY = cy - r * 10 / 100;
  thickLine(cx - r, wallY, cx, roofY - r * 20 / 100, t);
  thickLine(cx, roofY - r * 20 / 100, cx + r, wallY, t);
  for (int k = 0; k < t; k++) canvas->drawRect(cx - r * 72 / 100 + k, wallY - k, r * 144 / 100 - 2 * k, r * 100 / 100, INK);
  canvas->fillCircle(cx, cy + r * 35 / 100, max(3, s / 10), INK);
}
