// Fork: the battery's history, for Settings > Battery and the files page
// (fork_files.ino). A line in LittleFS, /battery.csv:
//
//   epoch,mV,percent,mA,usb,tenths of a degree C,humidity %,event
//
// at every start (event b), every 10 minutes while awake (w), before every
// sleep (s) and at each of the clock's refreshes while asleep (t). The mA is
// the gauge's average, negative while the battery runs the board. Past
// BATT_MAX bytes the older half goes: about two weeks are kept.

static const char *BATT_FILE = "/battery.csv";
static const size_t BATT_MAX = 64 * 1024;

struct BattRec {
  uint32_t t;
  int16_t mv, ma, tempD;  // tempD: tenths of a degree; -9999: no reading
  int8_t pct, hum;        // hum: -1 no reading
  char ev;
  bool usb;
};
static std::vector<BattRec> battRecs;  // the file as read last, oldest first
static size_t battRecsSize = (size_t)-1;  // the file's size then

static void batteryTrim() {
  File f = LittleFS.open(BATT_FILE, "r");
  if (!f) return;
  size_t size = f.size();
  f.seek(size / 2);
  f.readStringUntil('\n');  // the rest of a cut line
  String keep = f.readString();
  f.close();
  File out = LittleFS.open("/battery.tmp", "w");
  if (!out) return;
  bool ok = out.print(keep) == keep.length();
  out.close();
  if (ok && !LittleFS.rename("/battery.tmp", BATT_FILE)) ok = LittleFS.remove(BATT_FILE) && LittleFS.rename("/battery.tmp", BATT_FILE);
  if (!ok) LittleFS.remove("/battery.tmp");
  Serial.printf("battery: history trimmed to %u bytes\n", (unsigned)keep.length());
}

// One reading of `now` to the file (readSensors() first).
static void batteryLog(char ev) {
  if (!timeKnown() || !now.battery) return;
  File f = LittleFS.open(BATT_FILE, "a");
  if (!f) return;
  int ma = now.averageMa ? now.averageMa : now.milliamps;
  f.printf("%lu,%d,%d,%d,%d,%d,%d,%c\n", (unsigned long)time(nullptr), now.millivolts, now.percent, ma, now.usb ? 1 : 0,
           now.climate ? (int)lroundf(now.tempC * 10) : -9999, now.climate ? (int)lroundf(now.humidity) : -1, ev);
  size_t size = f.size();
  f.close();
  if (size > BATT_MAX) batteryTrim();
}

// The file into battRecs, when it changed since the last read.
static void batteryLoad() {
  File f = LittleFS.open(BATT_FILE, "r");
  size_t size = f ? f.size() : 0;
  if (size == battRecsSize) return;
  battRecsSize = size;
  battRecs.clear();
  if (!f) return;
  String all = f.readString();
  f.close();
  int from = 0;
  while (from < (int)all.length()) {
    int nl = all.indexOf('\n', from);
    if (nl < 0) nl = all.length();
    unsigned long t;
    int mv, pct, ma, usb, tempD, hum;
    char ev;
    if (sscanf(all.c_str() + from, "%lu,%d,%d,%d,%d,%d,%d,%c", &t, &mv, &pct, &ma, &usb, &tempD, &hum, &ev) == 8)
      battRecs.push_back({(uint32_t)t, (int16_t)mv, (int16_t)ma, (int16_t)tempD, (int8_t)constrain(pct, 0, 100), (int8_t)hum, ev, usb != 0});
    from = nl + 1;
  }
}

// The readings as a spreadsheet, for the files page: local time, then the rest in words.
static void batteryCsv(Print &out) {
  batteryLoad();
  out.print("time,local time,battery %,volts,mA,USB power,temperature C,humidity %,event\n");
  for (const BattRec &r : battRecs) {
    time_t t = r.t;
    char when[24];
    strftime(when, sizeof when, "%Y-%m-%d %H:%M", localtime(&t));
    const char *ev = r.ev == 'b' ? "start" : r.ev == 'w' ? "awake" : r.ev == 's' ? "going to sleep" : r.ev == 't' ? "asleep" : "";
    out.printf("%lu,%s,%d,%.3f,%d,%s,", (unsigned long)r.t, when, r.pct, r.mv / 1000.0f, r.ma, r.usb ? "yes" : "no");
    if (r.tempD != -9999) out.printf("%.1f", r.tempD / 10.0f);
    out.print(',');
    if (r.hum >= 0) out.print(r.hum);
    out.printf(",%s\n", ev);
  }
}

// How fast the battery went over the last `hours`, on battery only: percent an
// hour awake and asleep (-1: not enough to say), and the average current awake.
static void batteryRates(int hours, float &awake, float &asleep, int &awakeMa) {
  batteryLoad();
  uint32_t from = (uint32_t)time(nullptr) - hours * 3600UL;
  float drop[2] = {0, 0}, secs[2] = {0, 0};
  long maSum = 0;
  int maN = 0;
  for (size_t i = 0; i + 1 < battRecs.size(); i++) {
    const BattRec &a = battRecs[i], &b = battRecs[i + 1];
    if (a.t < from || b.t <= a.t || a.usb || b.usb) continue;
    bool sleeping = (a.ev == 's' || a.ev == 't') && (b.ev == 't' || b.ev == 'b');
    bool working = (a.ev == 'b' || a.ev == 'w') && (b.ev == 'w' || b.ev == 's') && b.t - a.t < 3 * 3600;
    if (!sleeping && !working) continue;  // a restart, a gap
    drop[sleeping] += a.pct - b.pct;
    secs[sleeping] += b.t - a.t;
    if (working && a.ma < 0) maSum -= a.ma, maN++;
  }
  awake = secs[0] >= 1800 ? drop[0] * 3600 / secs[0] : -1;
  asleep = secs[1] >= 3600 ? drop[1] * 3600 / secs[1] : -1;
  awakeMa = maN ? maSum / maN : 0;
}

// "1.5", "0.25": a rate with as many decimals as it needs.
static String batteryRate(float r) {
  char s[16];
  snprintf(s, sizeof s, r >= 10 ? "%.0f" : r >= 1 ? "%.1f" : "%.2f", max(0.0f, r));
  decimalFix(s);
  return s;
}

// Settings > Battery's graph, in a list row from `top`, `h` tall: the percentage
// over the last day or week, with a bar under it while on USB power. A tap
// switches day and week (settingsTap).
static void batteryGraph(int top, int h) {
  batteryLoad();
  int left = LIST_LEFT + 62, right = W - 36, gTop = top + 44, gBottom = top + h - 44;
  text(LIST_LEFT, top + 26, &FreeSansBold12pt7b, T(batteryRange == 24 ? S_BATT_LAST_DAY : S_BATT_LAST_WEEK));
  textRight(right, top + 26, &FreeSans9pt7b, T(batteryRange == 24 ? S_BATT_TAP_WEEK : S_BATT_TAP_DAY));
  canvas->drawRect(left, gTop, right - left, gBottom - gTop, INK);
  for (int p = 25; p < 100; p += 25) {
    int y = gBottom - p * (gBottom - gTop) / 100;
    for (int x = left + 2; x < right; x += 6) canvas->drawPixel(x, y, INK);
  }
  textRight(left - 8, gTop + 6, &FreeSans9pt7b, "100%");
  textRight(left - 8, (gTop + gBottom) / 2 + 6, &FreeSans9pt7b, "50%");
  textRight(left - 8, gBottom + 6, &FreeSans9pt7b, "0%");
  char label[32];
  snprintf(label, sizeof label, batteryRange == 24 ? T(S_BATT_H_AGO) : T(S_BATT_D_AGO), batteryRange == 24 ? 24 : 7);
  text(left, gBottom + 34, &FreeSans9pt7b, label);
  textRight(right, gBottom + 34, &FreeSans9pt7b, T(S_BATT_NOW_X));
  int lx = (left + right) / 2 - textW(&FreeSans9pt7b, T(S_BATT_USB)) / 2;
  canvas->fillRect(lx - 30, gBottom + 25, 22, 6, INK);
  text(lx, gBottom + 34, &FreeSans9pt7b, T(S_BATT_USB));

  uint32_t nowT = time(nullptr), span = batteryRange * 3600UL, from = nowT - span;
  int px = -1, py = 0, shown = 0;
  bool pusb = false;
  for (const BattRec &r : battRecs) {
    if (r.t < from || r.t > nowT) continue;
    int x = left + (int)((uint64_t)(r.t - from) * (right - left) / span);
    int y = gBottom - r.pct * (gBottom - gTop) / 100;
    if (px >= 0) {
      thickLine(px, py, x, y, 3);
      if (pusb && r.usb) canvas->fillRect(px, gBottom + 3, max(1, x - px), 6, INK);
    }
    px = x, py = y, pusb = r.usb;
    shown++;
  }
  if (px >= 0) canvas->fillCircle(px, py, 4, INK);
  if (shown < 2) textCentre((left + right) / 2, (gTop + gBottom) / 2 + 8, &FreeSans12pt7b,
                            fitted(&FreeSans12pt7b, T(S_BATT_NONE), right - left - 20).c_str());
}

// The numbers under the graph.
static void batteryRows(std::vector<ListRow> &rows) {
  char v[160], volts[12];
  auto add = [&](int kind, String title, String summary) { rows.push_back({kind, -1, -1, title, summary, false}); };
  if (!now.battery) return add(ROW_INFO, T(S_BATT_NOW), T(S_BATT_NO_GAUGE));
  snprintf(volts, sizeof volts, "%.2f", now.millivolts / 1000.0f);
  decimalFix(volts);
  if (now.usb && now.milliamps > 0) snprintf(v, sizeof v, T(S_BATT_NOW_IN), now.percent, now.milliamps);
  else if (now.usb) snprintf(v, sizeof v, T(S_BATT_NOW_FULL), now.percent);
  else snprintf(v, sizeof v, T(S_BATT_NOW_OUT), now.percent, volts, abs(now.milliamps));
  add(ROW_INFO, T(S_BATT_NOW), v);
  if (!now.usb && now.minutesLeft && now.minutesLeft != 65535) {
    snprintf(v, sizeof v, T(S_BATT_LEFT_V), now.minutesLeft / 60, now.minutesLeft % 60);
    add(ROW_INFO, T(S_BATT_LEFT), v);
  }
  float awake, asleep;
  int awakeMa;
  batteryRates(batteryRange, awake, asleep, awakeMa);
  if (awake >= 0) snprintf(v, sizeof v, T(S_BATT_RATE_MA), batteryRate(awake).c_str(), awakeMa);
  else utf8Copy(v, T(S_BATT_NOT_ENOUGH), sizeof v);
  add(ROW_INFO, T(S_BATT_AWAKE), v);
  if (asleep >= 0) snprintf(v, sizeof v, T(S_BATT_RATE), batteryRate(asleep).c_str());
  else utf8Copy(v, T(S_BATT_NOT_ENOUGH), sizeof v);
  add(ROW_INFO, T(S_BATT_ASLEEP), v);
  if (now.health >= 0 && now.cycles >= 0 && now.fullMah > 0) {
    snprintf(v, sizeof v, T(S_BATT_HEALTH_V), now.health, now.cycles, now.fullMah);
    add(ROW_INFO, T(S_BATT_HEALTH), v);
  }
}
