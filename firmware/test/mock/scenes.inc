static void oldBars(Adafruit_GFX &g, int x, int y, int bars) {
  for (int i = 0; i < 4; i++) { int h = 5 + i * 5, bx = x + i * 8;
    if (i < bars) g.fillRect(bx, y + 20 - h, 6, h, INK); else g.drawRect(bx, y + 20 - h, 6, h, INK); }
  if (!bars) for (int i = 0; i < 2; i++) g.drawLine(x - 2 + i, y + 20, x + 30 + i, y, INK);
}
static void oldBolt(Adafruit_GFX &g, int x, int y) { g.fillTriangle(x + 8, y, x, y + 11, x + 6, y + 11, INK); g.fillTriangle(x + 4, y + 20, x + 12, y + 9, x + 6, y + 9, INK); }
static void oldHass(Adafruit_GFX &g, int cx, int cy, int s, int t) {
  int r = s / 2, roofY = cy - r * 70 / 100, wallY = cy - r * 10 / 100;
  thick(g, cx - r, wallY, cx, roofY - r * 20 / 100, t); thick(g, cx, roofY - r * 20 / 100, cx + r, wallY, t);
  for (int k = 0; k < t; k++) g.drawRect(cx - r * 72 / 100 + k, wallY - k, r * 144 / 100 - 2 * k, r * 100 / 100, INK);
  g.fillCircle(cx, cy + r * 35 / 100, std::max(3, s / 10), INK);
}
static void tile(Adafruit_GFX &g, int cx, int ty, const char *label) {
  const int TILE = 92; g.drawRoundRect(cx - TILE / 2, ty, TILE, TILE, 22, INK); g.drawRoundRect(cx - TILE / 2 + 1, ty + 1, TILE - 2, TILE - 2, 21, INK);
  textMid(g, cx, ty + TILE + 30, &FreeSans12pt7b, label);
}
static void barRight(Adafruit_GFX &g, int W, bool neu, int bars, int pct, bool usb) {
  int right = W - 16;
  if (neu) battery(g, right - 40, 12, pct, usb); else { battery(g, right - 40, 12, pct, false); }
  right -= 48;
  char l[8]; snprintf(l, 8, "%d%%", pct); textAt(g, right - textWidth(g, &FreeSansBold12pt7b, l), 29, &FreeSansBold12pt7b, l); right -= textWidth(g, &FreeSansBold12pt7b, l) + 12;
  if (!neu && usb) { oldBolt(g, right - 12, 11); right -= 26; }
  if (neu) wifiFan(g, right - 30, 10, bars); else oldBars(g, right - 30, 11, bars);
}
static void bar(Adafruit_GFX &g, int W, const char *title, bool clock) {
  g.drawFastHLine(0, 42, W, INK); g.drawFastHLine(0, 43, W, INK);
  int x = 16; if (clock) { textAt(g, x, 29, &FreeSansBold12pt7b, "9:41"); x += textWidth(g, &FreeSansBold12pt7b, "9:41") + 14; }
  textAt(g, x, 29, &FreeSans12pt7b, title);
  barRight(g, W, true, 4, 72, false);
}

static SubwayView demoView() {
  SubwayView v = {};
  v.station = "Times Sq-42 St";
  static const char *R[] = {"1", "2", "3", "7", "A", "C", "E", "N", "Q", "R", "W", "S"};
  for (int i = 0; i < 12; i++) v.routes[i] = R[i];
  v.routeCount = 12;
  v.updated = "Updated 9:41";
  v.dirName[0] = "Northbound"; v.dirName[1] = "Southbound"; v.none = "No trains due";
  v.foot = "Live from the MTA  \xb7  tap the name to change station";
  struct { const char *r; bool x; const char *d; const char *m; } N[] = {{"1", false, "Van Cortlandt Park-242 St", "Now"}, {"A", false, "Inwood-207 St", "2 min"}, {"7", true, "Flushing-Main St", "4 min"}, {"Q", false, "96 St", "6 min"}, {"2", false, "Wakefield-241 St", "9 min"}, {"N", false, "Astoria-Ditmars Blvd", "12 min"}};
  struct { const char *r; bool x; const char *d; const char *m; } S[] = {{"3", false, "New Lots Av", "1 min"}, {"C", false, "Euclid Av", "3 min"}, {"R", false, "Bay Ridge-95 St", "5 min"}, {"1", false, "South Ferry", "7 min"}, {"E", false, "World Trade Center", "8 min"}, {"W", false, "Whitehall St-South Ferry", "11 min"}};
  for (int i = 0; i < 6; i++) { auto &a = v.rows[0][i]; strcpy(a.route, N[i].r); a.express = N[i].x; strcpy(a.dest, N[i].d); strcpy(a.when, N[i].m);
    auto &b = v.rows[1][i]; strcpy(b.route, S[i].r); b.express = S[i].x; strcpy(b.dest, S[i].d); strcpy(b.when, S[i].m); }
  v.n[0] = v.n[1] = 6;
  return v;
}
static void subwayShots() {
  SubwayView v = demoView();
  { GFXcanvas1 c(800, 480); c.fillScreen(PAPER); bar(c, 800, "Subway", true);
    subwayScreen(c, 800, 480, 44, v, &FreeSansBold18pt7b, &FreeSansBold12pt7b, &FreeSans12pt7b, &FreeSansBold18pt7b, &FreeSans9pt7b, &FreeSansBold12pt7b, &FreeSansBold9pt7b);
    save(c, "subway_land.pbm"); }
  { GFXcanvas1 c(480, 800); c.fillScreen(PAPER); bar(c, 480, "Subway", true);
    subwayScreen(c, 480, 800, 44, v, &FreeSansBold18pt7b, &FreeSansBold12pt7b, &FreeSans12pt7b, &FreeSansBold18pt7b, &FreeSans9pt7b, &FreeSansBold12pt7b, &FreeSansBold9pt7b);
    save(c, "subway_port.pbm"); }
  { GFXcanvas1 c(420, 200); c.fillScreen(PAPER);
    tile(c, 105, 46, "Subway"); subwayIcon(c, 105, 46 + 46, 54, 3);
    tile(c, 315, 46, "Smart home"); smartHome(c, 315, 46 + 46, 54, 3);
    save(c, "icons.pbm"); }
}
static NearbyView demoNear() {
  NearbyView v = {};
  v.title = "Near you"; v.where = "From the WiFi around you, within about 40 m. Tap one to add it";
  v.subHead = "Subway"; v.busHead = "Bus"; v.typeBtn = "Type a name"; v.againBtn = "Locate again";
  struct { const char *n; const char *r[12]; int k; const char *w; } S[] = {
    {"Times Sq-42 St", {"1", "2", "3", "7", "A", "C", "E", "N", "Q", "R", "W", "S"}, 12, "2 min"},
    {"42 St-Bryant Pk", {"B", "D", "F", "M", "7"}, 5, "6 min"},
    {"49 St", {"N", "Q", "R", "W"}, 4, "7 min"},
    {"50 St", {"1"}, 1, "8 min"}};
  for (int i = 0; i < 4; i++) { strcpy(v.sub[i].name, S[i].n); for (int k = 0; k < S[i].k; k++) v.sub[i].routes[k] = S[i].r[k]; v.sub[i].routeCount = S[i].k; strcpy(v.sub[i].walk, S[i].w); }
  v.nSub = 4;
  struct { const char *n, *sub, *w; } B[] = {{"W 42 St/7 Av", "Eastbound  \xb7  M42", "1 min"}, {"7 Av/W 44 St", "Southbound  \xb7  M7 M20 M104", "2 min"},
    {"8 Av/W 42 St", "Northbound  \xb7  M20 M104", "4 min"}, {"W 42 St/8 Av", "Westbound  \xb7  M42 M50", "4 min"}};
  for (int i = 0; i < 4; i++) { strcpy(v.bus[i].name, B[i].n); strcpy(v.bus[i].sub, B[i].sub); strcpy(v.bus[i].walk, B[i].w); }
  v.nBus = 4;
  return v;
}
static BusView demoBus() {
  BusView v = {};
  v.stop = "7 Av/W 44 St"; v.sub = "Southbound  \xb7  M7 M20 M104"; v.updated = "Updated 9:41"; v.none = "No buses due";
  v.foot = "Swipe for your other stops  \xb7  tap the name to change";
  struct { const char *r, *d, *w; } R[] = {{"M20", "South Ferry", "Now"}, {"M7", "Chelsea 14 St via 6 Av", "3 min"}, {"M104", "E 42 St via Broadway", "5 min"},
    {"M7", "Chelsea 14 St via 6 Av", "11 min"}, {"M20", "South Ferry", "14 min"}, {"M104", "E 42 St via Broadway", "At terminal"}};
  for (int i = 0; i < 6; i++) { strcpy(v.rows[i].route, R[i].r); strcpy(v.rows[i].dest, R[i].d); strcpy(v.rows[i].when, R[i].w); }
  v.n = 6;
  return v;
}
static void transitShots() {
  NearbyView n = demoNear(); BusView b = demoBus();
  { GFXcanvas1 c(800, 480); c.fillScreen(PAPER); bar(c, 800, "Transit", true);
    nearbyScreen(c, 800, 480, 44, n, &FreeSansBold18pt7b, &FreeSansBold12pt7b, &FreeSansBold12pt7b, &FreeSans9pt7b, &FreeSansBold9pt7b, &FreeSansBold12pt7b);
    save(c, "near_land.pbm"); }
  { GFXcanvas1 c(480, 800); c.fillScreen(PAPER); bar(c, 480, "Transit", true);
    nearbyScreen(c, 480, 800, 44, n, &FreeSansBold18pt7b, &FreeSansBold12pt7b, &FreeSansBold12pt7b, &FreeSans9pt7b, &FreeSansBold9pt7b, &FreeSansBold12pt7b);
    save(c, "near_port.pbm"); }
  { GFXcanvas1 c(800, 480); c.fillScreen(PAPER); bar(c, 800, "Transit", true);
    busScreen(c, 800, 480, 44, b, &FreeSansBold18pt7b, &FreeSansBold12pt7b, &FreeSans12pt7b, &FreeSansBold12pt7b, &FreeSans9pt7b, &FreeSansBold12pt7b);
    save(c, "bus_land.pbm"); }
  { GFXcanvas1 c(480, 800); c.fillScreen(PAPER); bar(c, 480, "Transit", true);
    busScreen(c, 480, 800, 44, b, &FreeSansBold18pt7b, &FreeSansBold12pt7b, &FreeSans12pt7b, &FreeSansBold12pt7b, &FreeSans9pt7b, &FreeSansBold12pt7b);
    save(c, "bus_port.pbm"); }
}
// The 8 Ball (eightball_draw.h): its screen upright and sideways, before a question, thinking, an answer.
static void eightballShot(int W, int H, const char *answer, bool waiting, const char *question, const char *note, const char *file) {
  GFXcanvas1 c(W, H); c.fillScreen(PAPER);
  bar(c, W, "8 Ball", true);
  int top = 44 + 64, bw = H > W ? 104 : 116;
  pill(c, 16, 54, bw, 48, "Back", false, &FreeSansBold12pt7b);
  textAt(c, 16 + bw + 18, 54 + 35, &FreeSansBold18pt7b, "8 Ball");
  eightball::Layout L = eightball::layout(W, H, top);
  eightball::ballDraw(c, L.cx, L.cy, L.R, answer, waiting, &FreeSansBold12pt7b, &FreeSansBold9pt7b, &ClockDigits120);
  textMid(c, L.px + L.pw / 2, L.questionY, question[0] == '"' ? &FreeSans12pt7b : &FreeSansBold12pt7b, question);
  if (note[0]) textMid(c, L.px + L.pw / 2, L.noteY, &FreeSans9pt7b, note);
  if (answer) pill(c, L.px, L.againY, L.pw, L.againH, "Ask again", false, &FreeSansBold12pt7b);
  for (int i = 0; i < 2; i++) {
    int x = i ? L.typeX : L.speakX;
    c.drawCircle(x, L.buttonsY, 24, INK); c.drawCircle(x, L.buttonsY, 23, INK);
    if (!i) { c.fillRoundRect(x - 5, L.buttonsY - 12, 10, 16, 5, INK); thick(c, x, L.buttonsY + 8, x, L.buttonsY + 12, 2); }
    else for (int r = 0; r < 2; r++) for (int k = 0; k < 4; k++) c.fillRect(x - 11 + k * 6, L.buttonsY - 6 + r * 6, 4, 4, INK);
    textMid(c, x, L.buttonsY + 24 + 22, &FreeSans9pt7b, i ? "Type" : "Speak");
  }
  save(c, file);
}
static void eightballShots() {
  eightballShot(480, 800, nullptr, false, "Ask a yes-or-no question", "", "eightball_port_start.pbm");
  eightballShot(480, 800, nullptr, true, "\"Will it snow on Saturday?\"", "The 8 ball is thinking...", "eightball_port_wait.pbm");
  eightballShot(480, 800, "I wouldn't bet on it.", false, "\"Will it snow on Saturday?\"", "Picked by d1.3-ultra", "eightball_port_answer.pbm");
  eightballShot(800, 480, "Can't tell yet. Ask again.", false, "\"Should I paint the door red?\"", "Picked at random", "eightball_land_answer.pbm");
  eightballShot(800, 480, "Absolutely, yes.", false, "\"Is pizza for dinner a good idea?\"", "Picked by d1.3-ultra", "eightball_land_yes.pbm");
}
// The Today app (todayapp.ino): a made-up Sunday.
static const TodayFonts TODAY_FONTS = {{&ClockDigits240, &ClockDigits200, &ClockDigits178, &ClockDigits120}, &CodeLetters80, &FreeSansBold24pt7b, &FreeSansBold18pt7b, &FreeSans18pt7b, &FreeSans12pt7b, &FreeSansBold12pt7b, &FreeSans9pt7b};
static TodayView todayDemo() {
  TodayView v = {};
  v.kind = TodayView::BLOCK;
  strcpy(v.number, "37"); v.unit = "min left"; strcpy(v.name, "Clean the kitchen"); strcpy(v.until, "until 11:30 AM");
  v.nextLabel = "Next"; strcpy(v.next, "Measure the shelves"); strcpy(v.nextAt, "11:30 AM"); v.button = "Done";
  v.clock12 = true; v.now = 652;
  struct { float from, to; uint8_t look; const char *name; } P[] = {{600, 630, 1, "Breakfast"}, {630, 690, 2, "Clean the kitchen"}, {690, 720, 0, "Measure the shelves"},
    {720, 780, 0, "Lunch"}, {780, 825, 0, "Edit, two photos"}, {840, 885, 0, "Pharmacy"}, {885, 960, 0, "Park with Sam"}, {960, 1020, 0, "Rest"}, {1050, 1080, 0, "Pills"}, {1080, 1140, 0, "Free"}, {1140, 1260, 0, "Dinner with friends"}};
  for (auto &p : P) v.parts[v.n++] = {p.from, p.to, p.look, p.name};
  return v;
}
static void todayShot(int W, int H, const TodayView &v, const char *file) {
  GFXcanvas1 c(W, H); c.fillScreen(PAPER); bar(c, W, "Today", true);
  todayScreen(c, W, H, 44, v, TODAY_FONTS);
  save(c, file);
}
static void todayShots() {
  TodayView v = todayDemo();
  todayShot(800, 480, v, "today_land.pbm"); todayShot(480, 800, v, "today_port.pbm");
  TodayView over = v;  // over time, a long name, the button waiting for its second tap, no answer from the server
  strcpy(over.number, "124"); over.unit = "min over"; strcpy(over.name, "Pharmacy, call the garage on the walk"); strcpy(over.until, "was due 11:30 AM"); strcpy(over.pace, "14m behind");
  strcpy(over.next, "Park with Sam, or the library if it's raining all day"); over.nextAt[0] = 0; over.button = "Tap again: done"; over.pressed = true; over.now = 700;
  strcpy(over.foot, "Not updated since 10:41 AM");
  todayShot(800, 480, over, "today_over_land.pbm"); todayShot(480, 800, over, "today_over_port.pbm");
  TodayView code = {}; code.kind = TodayView::CODE; strcpy(code.code, "KTRW"); code.title = "Type this code into Today Timer"; code.line = "On your phone or Mac, open the timeline and tap the screen button";
  todayShot(800, 480, code, "today_code_land.pbm"); todayShot(480, 800, code, "today_code_port.pbm");
  TodayView done = v; done.kind = TodayView::MESSAGE; done.title = "Day complete"; done.line = "14m ahead"; done.now = 1290;
  for (int i = 0; i < done.n; i++) done.parts[i].look = TodayView::DONE;
  todayShot(800, 480, done, "today_done_land.pbm");
  TodayView none = {}; none.kind = TodayView::MESSAGE; none.title = "No plan for today yet"; none.line = "Plan the day in Today Timer and it shows here.";
  todayShot(480, 800, none, "today_none_port.pbm");
  { GFXcanvas1 c(420, 200); c.fillScreen(PAPER);
    tile(c, 105, 46, "Today"); todayIcon(c, 105, 46 + 46, 54, 3);
    tile(c, 315, 46, "Smart home"); smartHome(c, 315, 46 + 46, 54, 3);
    save(c, "today_icon.pbm"); }
}
// Notes with recordings still to transcribe on top (voicerow.h).
static void voiceShots() {
  struct { const char *when, *length, *state; bool sending; } R[] = {
      {"Wed 24 Dec, 12:48 PM", "0:27", "Transcribing", true}, {"Sat 27 Dec, 9:05 AM", "0:12", "To transcribe", false}, {"No date", "0:04", "To transcribe", false}};
  for (int tall = 0; tall < 2; tall++) {
    int W = tall ? 480 : 800, H = tall ? 800 : 480;
    GFXcanvas1 c(W, H); c.fillScreen(PAPER); bar(c, W, "Notes", true);
    for (int r = 0; r < 3; r++) {
      VoiceInfo info = {};
      float levels[VOICE_BARS];
      for (int i = 0; i < VOICE_BARS; i++) levels[i] = fabsf(sinf(i * (0.31f + r * 0.13f)) * cosf(i * 0.9f + r)) * (i % 11 < 8 ? 1 : 0.1f);
      voiceScale(levels, info.bars);
      int y = 102 + r * 46;
      c.fillRoundRect(38, y + 7, 12, 20, 6, INK); c.fillRect(37, y + 35, 15, 3, INK);  // roughly micGlyph()
      voiceRow(c, y, W - 34, info, {R[r].when, R[r].length, R[r].state, R[r].sending}, &FreeSans12pt7b, &FreeSans9pt7b, &FreeSansBold9pt7b);
      c.drawFastHLine(76, y + 45, W - 106, INK);
    }
    textAt(c, 76, 102 + 3 * 46 + 31, &FreeSansBold12pt7b, "Take care of shelves");
    save(c, tall ? "voice_port.pbm" : "voice_land.pbm");
  }
}
// The voice banner over a page (voicerow.h).
static void bannerShots() {
  struct { const char *title, *hint; int dots; } B[] = {{"Listening...", "let go of OK to stop", 10}, {"Listening...", "let go of OK to stop", 5}, {"Listening...", "6 seconds left", 2}, {"Thinking...", "tap here to cancel", -1}};
  for (int tall = 0; tall < 2; tall++) {
    int W = tall ? 480 : 800;
    GFXcanvas1 c(W, 230); c.fillScreen(PAPER);
    for (int i = 0; i < 4; i++) {
      GFXcanvas1 b(W, 44);
      voiceBanner(b, W, B[i].title, B[i].hint, B[i].dots, 10, &FreeSansBold12pt7b, &FreeSans12pt7b, &FreeSans9pt7b);
      b.fillRoundRect(20, 6, 12, 20, 6, PAPER); b.fillRect(19, 34, 15, 3, PAPER);  // roughly micGlyph()
      for (int y = 0; y < 44; y++) for (int x = 0; x < W; x++) c.drawPixel(x, y + i * 58, b.getPixel(x, y));
    }
    save(c, tall ? "banner_port.pbm" : "banner_land.pbm");
  }
}
int main() {
  voiceShots();
  bannerShots();
  eightballShots();
  todayShots();
  subwayShots();
  transitShots();
  { // status bar: before / after
    GFXcanvas1 c(800, 330); c.fillScreen(PAPER);
    textAt(c, 20, 30, &FreeSansBold12pt7b, "Before"); textAt(c, 420, 30, &FreeSansBold12pt7b, "After");
    const char *rows[] = {"On battery, full signal", "Charging", "Weak signal", "Offline"};
    int bars[] = {4, 4, 2, 0}; bool usb[] = {false, true, false, false};
    for (int i = 0; i < 4; i++) {
      int y = 50 + i * 70;
      textAt(c, 20, y + 40, &FreeSans9pt7b, rows[i]);
      GFXcanvas1 a(200, 44), b(200, 44); a.fillScreen(PAPER); b.fillScreen(PAPER);
      barRight(a, 200, false, bars[i], 72, usb[i]); barRight(b, 200, true, bars[i], 72, usb[i]);
      c.drawBitmap(200, y, a.getBuffer(), 200, 44, PAPER, INK); c.drawBitmap(580, y, b.getBuffer(), 200, 44, PAPER, INK);
    }
    // drawBitmap draws set bits as INK: buffers store PAPER as 1, so invert
    save(c, "statusbar.pbm");
  }
  { // smart home icon
    GFXcanvas1 c(420, 200); c.fillScreen(PAPER);
    textMid(c, 105, 26, &FreeSansBold12pt7b, "Before"); textMid(c, 315, 26, &FreeSansBold12pt7b, "After");
    tile(c, 105, 46, "Smart home"); oldHass(c, 105, 46 + 46, 54, 3);
    tile(c, 315, 46, "Smart home"); smartHome(c, 315, 46 + 46, 54, 3);
    save(c, "smarthome.pbm");
  }
  { // quick settings, landscape
    const int W = 800, H = 480; GFXcanvas1 c(W, H); c.fillScreen(PAPER);
    bar(c, W, "Quick settings", true);
    textAt(c, 24, 44 + 44, &FreeSansBold18pt7b, "Saturday 6 December, 9:41");
    textAt(c, 24, 44 + 72, &FreeSans12pt7b, "Battery 72%, on battery, -38 mA");
    struct T { const char *l, *v; bool on; int icon; } ts[] = {{"Auto-rotate", "On", true, 0}, {"Sound", "Off", false, 1}, {"WiFi", "Home", true, 2}, {"Clean screen", "Full refresh", false, 3}, {"All settings", "Open Settings", false, 4}};
    int cols = 3, gap = 12, w = (W - 32 - (cols - 1) * gap) / cols, h = 112;
    for (int i = 0; i < 5; i++) {
      int x = 16 + (i % cols) * (w + gap), y = 44 + 84 + (i / cols) * (h + gap), ww = w;
      if (i == 4) ww = W - 16 - x;  // the last one spans the row
      uint16_t fg = ts[i].on ? PAPER : INK, bg = ts[i].on ? INK : PAPER;
      if (ts[i].on) c.fillRoundRect(x, y, ww, h, 18, INK); else { c.drawRoundRect(x, y, ww, h, 18, INK); c.drawRoundRect(x + 1, y + 1, ww - 2, h - 2, 17, INK); }
      int icx = x + 18 + 16, icy = y + 32;
      switch (ts[i].icon) { case 0: iconRotate(c, icx, icy, 32, fg); break; case 1: iconSound(c, icx, icy, 32, false, fg); break;
        case 2: iconWifi(c, icx, icy, 32, fg); break; case 3: iconClean(c, icx, icy, 32, fg); break; case 4: iconGear(c, icx, icy, 32, fg, bg); break; }
      textAt(c, x + 18, y + 78, &FreeSansBold12pt7b, ts[i].l, fg);
      textAt(c, x + 18, y + 100, &FreeSans9pt7b, ts[i].v, fg);
    }
    textMid(c, W / 2, 44 + 84 + 2 * (h + gap) + 30, &FreeSans9pt7b, "OK closes");
    save(c, "quick.pbm");
  }
  SleepFace f = {"9:41", "Saturday 6 December", "Indoors 21.5\xb0" "C, 40%", -1};
  { GFXcanvas1 c(800, 480); dayFace(c, 800, 480, f, &ClockDigits200, &ClockDigits240, &FreeSansBold18pt7b, &FreeSans18pt7b); save(c, "sleep_land_941.pbm"); }
  { SleepFace g = f; strcpy(g.time, "21:41"); g.battery = 12;
    GFXcanvas1 c(800, 480); dayFace(c, 800, 480, g, &ClockDigits200, &ClockDigits240, &FreeSansBold18pt7b, &FreeSans18pt7b); save(c, "sleep_land_2141.pbm"); }
  { SleepFace g = f; strcpy(g.time, "12:47");
    GFXcanvas1 c(480, 800); dayFace(c, 480, 800, g, &ClockDigits200, &ClockDigits240, &FreeSansBold18pt7b, &FreeSans12pt7b); save(c, "sleep_port.pbm"); }
  { GFXcanvas1 c(800, 480); nightSky(c, 800, 480, 20261206); save(c, "night_land.pbm"); }
  { GFXcanvas1 c(480, 800); nightSky(c, 480, 800, 20261206); save(c, "night_port.pbm"); }
  { lockdraw::Fonts lf = {&FreeSansBold18pt7b, &FreeSansBold12pt7b, &FreeSansBold9pt7b};
    { GFXcanvas1 c(800, 480); c.fillScreen(PAPER); lockdraw::pad(c, 800, 480, lf, "Enter your PIN", 3, "", "", "Forgot?", "Del"); save(c, "lock_land.pbm"); }
    { GFXcanvas1 c(800, 480); c.fillScreen(PAPER); lockdraw::pad(c, 800, 480, lf, "Enter your PIN", 0, "Too many tries. Wait 15 min.", "", "Forgot?", "Del"); save(c, "lock_wait.pbm"); }
    { GFXcanvas1 c(480, 800); c.fillScreen(PAPER); lockdraw::pad(c, 480, 800, lf, "Enter your PIN", 3, "Wrong PIN", "", "Forgot?", "Del"); save(c, "lock_port.pbm"); }
    { GFXcanvas1 c(800, 480); c.fillScreen(PAPER); lockdraw::asleep(c, 800, 480, lf, "Locked", "Press OK, then enter your PIN"); save(c, "lock_asleep.pbm"); }
    { GFXcanvas1 c(60, 60); c.fillScreen(PAPER); lockdraw::padlock(c, 30, 30, 28); save(c, "lock_icon.pbm"); }
    // How wide the Settings rows' words are: the inset pages cut them with "..." (275 px on a link row, bold titles too).
    for (const char *t : {"After 12 h untouched", "24, each restarts the countdown", "Open a network to trust it", "Decrypts your data again", "Tap to restart and try again"})
      printf("mock: %d px of 275: %s\n", textWidth(*new GFXcanvas1(1000, 8), &FreeSans9pt7b, t), t);
  }
}
