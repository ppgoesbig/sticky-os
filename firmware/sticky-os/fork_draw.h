// Fork (v1.16): drawings with no state of the board's, so a computer can
// draw them too (firmware/test/mock renders them into PNGs for mockups).
// Everything takes the canvas and its colours; nothing here reads settings.
#pragma once
#include <Adafruit_GFX.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace fdraw {

static const uint16_t INK = 0, PAPER = 1;

// A line t px thick (a square pen), as thickLine() on the board.
static void thick(Adafruit_GFX &g, int x0, int y0, int x1, int y1, int t, uint16_t c = INK) {
  for (int k = -t / 2; k <= t / 2; k++)
    for (int j = -t / 2; j <= t / 2; j++) g.drawLine(x0 + k, y0 + j, x1 + k, y1 + j, c);
}

// Part of a ring around cx, cy: radius r, t px thick, from `from` to `to`
// degrees (0 is up, clockwise). Pixel by pixel, so the ends are clean.
static void arc(Adafruit_GFX &g, int cx, int cy, int r, int t, float from, float to, uint16_t c = INK) {
  float outer = (r + 0.5f) * (r + 0.5f), inner = (r - t + 0.5f) * (r - t + 0.5f);
  for (int dy = -r; dy <= r; dy++)
    for (int dx = -r; dx <= r; dx++) {
      float d = dx * dx + dy * dy;
      if (d > outer || d < inner) continue;
      float a = atan2f((float)dx, (float)-dy) * 180.0f / (float)M_PI;  // 0 up, clockwise
      if (a < from) a += 360;
      if (a >= from && a <= to) g.drawPixel(cx + dx, cy + dy, c);
    }
}

// ------------------------------------------------------------ status bar

// WiFi as a fan: a dot and three arcs over it, the lit ones solid, the rest
// a thin line. bars 0..4 (the dot is the first); 0 is offline: a slash too.
// About 30 x 22, top-left at x, y.
static void wifiFan(Adafruit_GFX &g, int x, int y, int bars, uint16_t c = INK) {
  int cx = x + 15, cy = y + 21;
  g.fillCircle(cx, cy - 2, 3, c);
  if (bars < 1) g.drawCircle(cx, cy - 2, 3, c);
  static const int R[] = {10, 16, 22};
  for (int i = 0; i < 3; i++) {
    if (bars >= i + 2) arc(g, cx, cy, R[i], 4, -45, 45, c);
    else arc(g, cx, cy, R[i] - 1, 1, -45, 45, c);
  }
  if (bars <= 0) {
    thick(g, x + 2, y + 21, x + 28, y - 1, 2, c);
  }
}

// The same fan at any size (quick settings): its point at cx, bottom; radius R.
static void wifiFanAt(Adafruit_GFX &g, int cx, int bottom, int R, uint16_t c = INK) {
  int t = std::max(3, R / 6);
  g.fillCircle(cx, bottom - t, t, c);
  for (int i = 1; i <= 2; i++) arc(g, cx, bottom, t * 2 + (R - t * 2) * i / 2, t, -45, 45, c);
}

// A lightning bolt, about w x h, top-left at x, y.
static void bolt(Adafruit_GFX &g, int x, int y, int w, int h, uint16_t c) {
  g.fillTriangle(x + w * 66 / 100, y, x, y + h * 56 / 100, x + w * 52 / 100, y + h * 56 / 100, c);
  g.fillTriangle(x + w * 34 / 100, y + h, x + w, y + h * 44 / 100, x + w * 48 / 100, y + h * 44 / 100, c);
  g.fillRect(x + w * 40 / 100, y + h * 42 / 100, w * 22 / 100 + 1, h * 16 / 100 + 1, c);
}

// The battery, 40 x 18, top-left at x, y: its level filled; pct < 0, not
// known. Charging: the bolt inside it, outlined in white so it shows on the fill.
static void battery(Adafruit_GFX &g, int x, int y, int pct, bool charging) {
  g.drawRoundRect(x, y, 36, 18, 3, INK);
  g.drawRoundRect(x + 1, y + 1, 34, 16, 2, INK);
  g.fillRect(x + 36, y + 5, 3, 8, INK);
  if (pct >= 0) g.fillRect(x + 4, y + 4, (pct > 100 ? 100 : pct) * 28 / 100, 10, INK);
  if (!charging) return;
  int bx = x + 11, by = y + 1, bw = 14, bh = 16;
  for (int dx = -1; dx <= 1; dx++)  // the white halo
    for (int dy = -1; dy <= 1; dy++) bolt(g, bx + dx, by + dy, bw, bh, PAPER);
  bolt(g, bx, by, bw, bh, INK);
  g.drawRoundRect(x, y, 36, 18, 3, INK);  // the frame over the halo
  g.drawRoundRect(x + 1, y + 1, 34, 16, 2, INK);
}

// ------------------------------------------------------------ app icons

// Smart home: a house in one even stroke, the roof's corners mitred, and a
// WiFi fan inside it. Fits a square of side s around cx, cy; t is the stroke.
static void smartHome(Adafruit_GFX &g, int cx, int cy, int s, int t) {
  float r = s / 2.0f;
  // The outline as a filled shape with the inside cut out: the joins come out even.
  int apexY = cy - (int)(r * 0.92f), eaveY = cy - (int)(r * 0.08f), baseY = cy + (int)(r * 0.92f);
  int halfW = (int)(r * 0.86f);
  int ox0 = cx - halfW, ox1 = cx + halfW;
  g.fillTriangle(cx, apexY, ox0, eaveY, ox1, eaveY, INK);
  g.fillRoundRect(ox0, eaveY - 1, ox1 - ox0 + 1, baseY - eaveY + 2, 3, INK);
  // Inside: inset by t (the roof's slope is 45 degrees or so: the apex moves down t * 1.4).
  float slope = (float)(eaveY - apexY) / halfW;
  int inApex = apexY + (int)(t * sqrtf(1 + slope * slope) + 0.5f);
  int ix0 = ox0 + t, ix1 = ox1 - t;
  int inEaveY = inApex + (int)((ix1 - cx) * slope);
  g.fillTriangle(cx, inApex, ix0, inEaveY, ix1, inEaveY, PAPER);
  g.fillRect(ix0, inEaveY - 1, ix1 - ix0 + 1, baseY - t - inEaveY + 2, PAPER);
  // The fan, its point low in the house.
  int R = (int)(r * 0.62f);
  wifiFanAt(g, cx, baseY - t - (int)(r * 0.16f), R, INK);
}

// ------------------------------------------------------------ quick settings' icons
// Each about s px square, centred on cx, cy, in colour c (white on a dark tile).

// Rotation: the board, tilted, and an arrow turning clockwise on each side of it.
static void iconRotate(Adafruit_GFX &g, int cx, int cy, int s, uint16_t c) {
  // The board's outline: long side up to the left, its corners cut a little.
  float hl = s * 0.36f, hw = s * 0.16f, cut = s * 0.07f, k = sqrtf(0.5f);
  const float P[8][2] = {{-hl + cut, -hw}, {hl - cut, -hw}, {hl, -hw + cut}, {hl, hw - cut},
                         {hl - cut, hw},   {-hl + cut, hw}, {-hl, hw - cut}, {-hl, -hw + cut}};
  auto px = [&](int i) { return cx + (int)lroundf((P[i & 7][0] - P[i & 7][1]) * k); };
  auto py = [&](int i) { return cy + (int)lroundf((P[i & 7][0] + P[i & 7][1]) * k); };
  for (int i = 0; i < 8; i++) thick(g, px(i), py(i), px(i + 1), py(i + 1), 2, c);
  // The arrows: an arc, and a head at its clockwise end, along the ring there.
  float r = s * 0.53f, head = s * 0.13f;
  int t = std::max(3, s / 11);
  for (int side = 0; side < 2; side++) {
    arc(g, cx, cy, (int)r, t, 2 + side * 180, 52 + side * 180, c);
    float a = (52 + side * 180) * (float)M_PI / 180, mid = r - t / 2.0f;
    float ex = cx + sinf(a) * mid, ey = cy - cosf(a) * mid;  // the arc's end
    float ox = sinf(a), oy = -cosf(a), fx = cosf(a), fy = sinf(a);  // outwards, and onwards
    g.fillTriangle((int)lroundf(ex + ox * head), (int)lroundf(ey + oy * head), (int)lroundf(ex - ox * head),
                   (int)lroundf(ey - oy * head), (int)lroundf(ex + fx * head * 1.5f), (int)lroundf(ey + fy * head * 1.5f), c);
  }
}

static void iconSound(Adafruit_GFX &g, int cx, int cy, int s, bool on, uint16_t c) {
  int x = cx - s / 2, h = s * 36 / 100, t = std::max(3, s / 10);
  g.fillRect(x + 1, cy - h / 2, s * 22 / 100, h, c);
  g.fillTriangle(x + s * 18 / 100, cy - h / 2, x + s * 52 / 100, cy - s / 2 + 1, x + s * 52 / 100, cy + s / 2 - 1, c);
  g.fillTriangle(x + s * 18 / 100, cy + h / 2, x + s * 52 / 100, cy + s / 2 - 1, x + s * 18 / 100, cy - h / 2, c);
  if (on) {
    arc(g, x + s * 50 / 100, cy, s * 26 / 100, t, 45, 135, c);
    arc(g, x + s * 50 / 100, cy, s * 46 / 100, t, 45, 135, c);
  } else {
    int ax = x + s * 66 / 100, aw = s * 30 / 100;
    thick(g, ax, cy - aw / 2, ax + aw, cy + aw / 2, t, c);
    thick(g, ax, cy + aw / 2, ax + aw, cy - aw / 2, t, c);
  }
}

static void iconWifi(Adafruit_GFX &g, int cx, int cy, int s, uint16_t c) { wifiFanAt(g, cx, cy + s * 36 / 100, s * 66 / 100, c); }

// Clean the screen: a big four-pointed sparkle and a small one.
static void sparkle(Adafruit_GFX &g, int cx, int cy, int r, uint16_t c) {
  int w = std::max(2, r / 4);
  g.fillTriangle(cx, cy - r, cx - w, cy, cx + w, cy, c);
  g.fillTriangle(cx, cy + r, cx - w, cy, cx + w, cy, c);
  g.fillTriangle(cx - r, cy, cx, cy - w, cx, cy + w, c);
  g.fillTriangle(cx + r, cy, cx, cy - w, cx, cy + w, c);
}
static void iconClean(Adafruit_GFX &g, int cx, int cy, int s, uint16_t c) {
  sparkle(g, cx - s / 10, cy + s / 12, s * 40 / 100, c);
  sparkle(g, cx + s * 30 / 100, cy - s * 28 / 100, s * 18 / 100, c);
}

static void iconGear(Adafruit_GFX &g, int cx, int cy, int s, uint16_t c, uint16_t bg) {
  int r = s / 2, body = r * 70 / 100, t = std::max(3, s / 9);
  for (int i = 0; i < 8; i++) {
    float a = i * (float)M_PI / 4;
    thick(g, cx, cy, cx + (int)(cosf(a) * (r - 2)), cy + (int)(sinf(a) * (r - 2)), std::max(4, s / 6), c);
  }
  g.fillCircle(cx, cy, body, c);
  g.fillCircle(cx, cy, body * 45 / 100, bg);
}

// ------------------------------------------------------------ the sleep screen

// Night (10 PM to 6 AM): a dark sky, stars and a crescent moon; the same
// sky every night (`seed`), so nothing on it seems to move.
static void nightSky(Adafruit_GFX &g, int w, int h, uint32_t seed) {
  g.fillRect(0, 0, w, h, INK);
  uint32_t r = seed ? seed : 1;
  auto next = [&r](uint32_t n) { r = r * 1664525u + 1013904223u; return (r >> 8) % n; };
  int mx = w * 78 / 100, my = h * 22 / 100, mr = std::min(w, h) / 11;
  for (int i = 0; i < w * h / 2400; i++) {  // small stars, kept off the moon
    int x = next(w), y = next(h);
    if ((x - mx) * (x - mx) + (y - my) * (y - my) < (mr * 2) * (mr * 2)) continue;
    if (next(4) == 0) g.fillRect(x, y, 2, 2, PAPER);
    else g.drawPixel(x, y, PAPER);
  }
  for (int i = 0; i < w * h / 32000; i++) {  // a few bright ones: a twinkle
    int x = 20 + next(w - 40), y = 20 + next(h - 40);
    if ((x - mx) * (x - mx) + (y - my) * (y - my) < (mr * 3) * (mr * 3)) continue;
    sparkle(g, x, y, 5 + next(5), PAPER);
  }
  g.fillCircle(mx, my, mr, PAPER);
  g.fillCircle(mx + mr * 45 / 100, my - mr * 25 / 100, mr * 88 / 100, INK);
}

// The digits as bigTime() draws them (ClockDigits: each digit in a cell as wide as the widest,
// offsets from half way up). Returns the width drawn.
static int digitsWidth(const GFXfont *f, const char *s) {
  int cell = 0;
  for (char ch = '0'; ch <= '9'; ch++) cell = std::max<int>(cell, f->glyph[ch - f->first].xAdvance);
  int colon = f->glyph[':' - f->first].xAdvance * 115 / 100, total = 0;
  for (const char *p = s; *p; p++) total += *p == ':' ? colon : cell;
  return total;
}
static int digits(Adafruit_GFX &g, const GFXfont *f, const char *s, int cx, int top, uint16_t c = INK) {
  auto gl = [f](char ch) -> const GFXglyph & { return f->glyph[ch - f->first]; };
  int cell = 0;
  for (char ch = '0'; ch <= '9'; ch++) cell = std::max<int>(cell, gl(ch).xAdvance);
  int colon = gl(':').xAdvance * 115 / 100, total = digitsWidth(f, s);
  int height = f->yAdvance, base = top + height - height / 2, x = cx - total / 2;
  g.setFont(f);
  g.setTextColor(c);
  for (const char *p = s; *p; p++) {
    int w = *p == ':' ? colon : cell;
    if (*p >= f->first && *p <= f->last) {
      g.setCursor(x + (w - gl(*p).xAdvance) / 2, base);
      g.write(*p);
    }
    x += w;
  }
  g.setFont(nullptr);
  return total;
}

// The board measures with its own textW() (UTF-8, extra glyphs); a computer with GFX's bounds.
static int (*measure)(const GFXfont *f, const char *s) = nullptr;
static int textWidth(Adafruit_GFX &g, const GFXfont *f, const char *s) {
  if (measure) return measure(f, s);
  int16_t x1, y1;
  uint16_t w, h;
  g.setFont(f);
  g.getTextBounds(s, 0, 0, &x1, &y1, &w, &h);
  g.setFont(nullptr);
  return w + x1;
}
static void textAt(Adafruit_GFX &g, int x, int y, const GFXfont *f, const char *s, uint16_t c = INK) {
  g.setFont(f);
  g.setTextColor(c);
  g.setCursor(x, y);
  g.print(s);
  g.setFont(nullptr);
}
static void textMid(Adafruit_GFX &g, int cx, int y, const GFXfont *f, const char *s, uint16_t c = INK) {
  textAt(g, cx - textWidth(g, f, s) / 2, y, f, s, c);
}

// What the day face shows; the board keeps the last one drawn (RTC memory)
// to draw it again as the "before" of the next minute's partial refresh.
struct SleepFace {
  char time[8];    // "9:41", "21:41"; "--:--" when not known
  char date[40];   // "Saturday 6 December" (landscape: one line)
  char room[32];   // "21.5° · 40%" indoors; "" without the sensor
  int8_t battery;  // -1, or the percentage when it's low (it shows then only)
};

// The day face, no status bar: the time as big as it goes, the date under it,
// the room's temperature, and a battery only when it's low.
// Fonts: big digits for one line (landscape) and for two (portrait: hours over minutes).
static void dayFace(Adafruit_GFX &g, int w, int h, const SleepFace &f, const GFXfont *wide, const GFXfont *wider,
                    const GFXfont *dateFont, const GFXfont *roomFont) {
  g.fillRect(0, 0, w, h, PAPER);
  bool tall = h > w;
  int below;
  if (!tall) {
    const GFXfont *d = digitsWidth(wider, f.time) <= w - 40 ? wider : wide;
    int top = (h - d->yAdvance - 110) / 2;
    digits(g, d, f.time, w / 2, top);
    below = top + d->yAdvance;
    textMid(g, w / 2, below + 64, dateFont, f.date);
    if (f.room[0]) textMid(g, w / 2, below + 108, roomFont, f.room);
  } else {
    // Portrait: the hours over the minutes, each as big as the width allows.
    char hh[4] = {0}, mm[4] = {0};
    const char *colon = strchr(f.time, ':');
    if (colon) {
      memcpy(hh, f.time, std::min<size_t>(3, colon - f.time));
      strncpy(mm, colon + 1, 3);
    } else strncpy(hh, f.time, 3);
    const GFXfont *d = wider;
    int gap = 26, top = (h - 2 * d->yAdvance - gap - 150) / 2;
    digits(g, d, hh, w / 2, top);
    digits(g, d, mm, w / 2, top + d->yAdvance + gap);
    below = top + 2 * d->yAdvance + gap;
    // The date in two lines: the day, then the date.
    const char *space = strchr(f.date, ' ');
    if (space) {
      char day[20] = {0};
      memcpy(day, f.date, std::min<size_t>(19, space - f.date));
      textMid(g, w / 2, below + 64, dateFont, day);
      textMid(g, w / 2, below + 106, dateFont, space + 1);
    } else textMid(g, w / 2, below + 64, dateFont, f.date);
    if (f.room[0]) textMid(g, w / 2, below + 148, roomFont, f.room);
  }
  if (f.battery >= 0) {  // low: a small battery, bottom right
    battery(g, w - 64, h - 36, f.battery, false);
  }
}


// ------------------------------------------------------------ the Subway app

// A line's bullet: a filled circle with its letter in white (a diamond for
// an express: 6X, 7X), a rounded box for SIR. Centred on cx, cy, radius r.
static void routeBullet(Adafruit_GFX &g, int cx, int cy, int r, const char *label, bool express, const GFXfont *f) {
  size_t n = strlen(label);
  if (express) {
    g.fillTriangle(cx - r - 2, cy, cx, cy - r - 2, cx + r + 2, cy, INK);
    g.fillTriangle(cx - r - 2, cy, cx, cy + r + 2, cx + r + 2, cy, INK);
  } else if (n > 1) {
    int w = textWidth(g, f, label) + r;
    g.fillRoundRect(cx - w / 2, cy - r, w, 2 * r, r * 2 / 3, INK);
  } else {
    g.fillCircle(cx, cy, r, INK);
  }
  int16_t x1, y1;
  uint16_t w, h;
  g.setFont(f);
  g.getTextBounds(label, 0, 0, &x1, &y1, &w, &h);
  g.setFont(nullptr);
  textAt(g, cx - (int)w / 2 - x1, cy - y1 - (int)h / 2, f, label, PAPER);
}

// What the Subway screen shows, ready to draw (subwayapp.ino fills it).
struct SubwayRow {
  char route[4];
  bool express;
  char dest[40];
  char when[12];  // "4 min", "Now"
};
struct SubwayView {
  const char *station;          // "Bedford Av"
  const char *routes[16];       // its lines' labels, for the bullets under its name
  int routeCount;
  const char *updated;          // "Updated 9:41", or why it failed
  const char *dirName[2];       // "Northbound", "Southbound"
  const char *none;             // a direction with no trains: "No trains due"
  const char *foot;             // the hint along the bottom
  const char *centre;           // nothing to show yet: this in the middle ("Getting trains...")
  int n[2];
  SubwayRow rows[2][8];
};

// The rows of one direction, from y down to bottom; a line under each but the last.
static void subwayColumn(Adafruit_GFX &g, int x, int y, int w, int bottom, const SubwayView &v, int dir,
                         const GFXfont *head, const GFXfont *dest, const GFXfont *mins, const GFXfont *bullet) {
  textAt(g, x, y + 22, head, v.dirName[dir]);
  g.fillRect(x, y + 32, w, 2, INK);
  const int rowH = 52;
  int top = y + 36;
  if (!v.n[dir]) {
    textAt(g, x, top + 40, dest, v.none);
    return;
  }
  int rows = std::min(v.n[dir], (bottom - top) / rowH);
  for (int r = 0; r < rows; r++) {
    const SubwayRow &row = v.rows[dir][r];
    int cy = top + r * rowH + rowH / 2;
    routeBullet(g, x + 20, cy, 18, row.route, row.express, bullet);
    int mw = textWidth(g, mins, row.when);
    textAt(g, x + w - mw, cy + 10, mins, row.when);
    // The destination, cut to fit before the minutes.
    char d[40];
    snprintf(d, sizeof d, "%s", row.dest);
    int room = w - 52 - mw - 12;
    bool cut = false;
    while (d[0] && textWidth(g, dest, d) > room) {
      size_t l = strlen(d);
      while (l > 0 && (d[l - 1] & 0xC0) == 0x80) l--;  // a whole UTF-8 character
      d[l - 1] = 0;
      cut = true;
    }
    if (cut) {  // at a word's end, not in a number: "Van Cortlandt Park", not "...Park-24"
      char *b = strrchr(d, ' '), *hy = strrchr(d, '-');
      if (hy > b) b = hy;
      if (b && b - d > (long)strlen(d) / 2) *b = 0;
    }
    textAt(g, x + 52, cy + 8, dest, d);
    if (r < rows - 1) g.drawFastHLine(x, top + (r + 1) * rowH, w, INK);
  }
}

// The Subway screen below the status bar (top: its first row).
static void subwayScreen(Adafruit_GFX &g, int w, int h, int top, const SubwayView &v, const GFXfont *name, const GFXfont *head,
                         const GFXfont *dest, const GFXfont *mins, const GFXfont *small, const GFXfont *bullet, const GFXfont *bulletSmall) {
  textAt(g, 16, top + 38, name, v.station);
  int bx = 16 + 13;
  for (int i = 0; i < v.routeCount; i++) {
    bool wide = strlen(v.routes[i]) > 1;
    if (wide) bx += 8;
    routeBullet(g, bx, top + 66, 13, v.routes[i], false, bulletSmall);
    bx += wide ? 46 : 32;
  }
  int uw = textWidth(g, small, v.updated);
  textAt(g, w - 16 - uw, top + 30, small, v.updated);
  g.fillRect(16, top + 88, w - 32, 2, INK);
  int body = top + 98, foot = h - 34;
  if (v.foot && v.foot[0]) textAt(g, 16, h - 12, small, v.foot);
  if (v.centre) {
    textMid(g, w / 2, (body + foot) / 2, head, v.centre);
    return;
  }
  if (w > h) {  // sideways: the two ways side by side
    int cw = (w - 32 - 24) / 2;
    subwayColumn(g, 16, body, cw, foot, v, 0, head, dest, mins, bullet);
    subwayColumn(g, 16 + cw + 24, body, cw, foot, v, 1, head, dest, mins, bullet);
  } else {      // upright: one over the other
    int half = (foot - body) / 2;
    subwayColumn(g, 16, body, w - 32, body + half - 8, v, 0, head, dest, mins, bullet);
    subwayColumn(g, 16, body + half, w - 32, foot, v, 1, head, dest, mins, bullet);
  }
}

// Text cut to fit `room` pixels, at a word's end when it can (into out).
static void fitText(Adafruit_GFX &g, const GFXfont *f, const char *s, int room, char *out, size_t cap) {
  snprintf(out, cap, "%s", s);
  bool cut = false;
  while (out[0] && textWidth(g, f, out) > room) {
    size_t l = strlen(out);
    while (l > 0 && (out[l - 1] & 0xC0) == 0x80) l--;
    out[l - 1] = 0;
    cut = true;
  }
  if (cut) {
    char *b = strrchr(out, ' ');
    if (b && b - out > (long)strlen(out) / 2) *b = 0;
  }
}

// ------------------------------------------------------------ Transit (v1.17): buses, and what's near

// A bus route's label: a black box with the route in white ("M15-SBS"). Its width.
static int busRoute(Adafruit_GFX &g, int x, int cy, int h, const char *route, const GFXfont *f) {
  int16_t x1, y1;
  uint16_t w, th;
  g.setFont(f);
  g.getTextBounds(route, 0, 0, &x1, &y1, &w, &th);
  g.setFont(nullptr);
  int bw = textWidth(g, f, route) + h * 2 / 3;
  g.fillRoundRect(x, cy - h / 2, bw, h, h / 4, INK);
  textAt(g, x + h / 3, cy - y1 - (int)th / 2, f, route, PAPER);
  return bw;
}

struct BusRow {
  char route[10];
  char dest[40];
  char when[20];  // "4 min", "Now", "2 stops away"
};
struct BusView {
  const char *stop;      // "7 Av/W 44 St"
  const char *sub;       // "Southbound  ·  M7 M20"
  const char *updated;
  const char *none;      // no buses: "No buses due"
  const char *foot;
  const char *centre;    // nothing to show yet
  int n;
  BusRow rows[8];
};

// The bus screen below the status bar: the stop, then its buses, soonest first.
static void busScreen(Adafruit_GFX &g, int w, int h, int top, const BusView &v, const GFXfont *name, const GFXfont *head,
                      const GFXfont *dest, const GFXfont *mins, const GFXfont *small, const GFXfont *label) {
  char t[48];
  int uw = textWidth(g, small, v.updated);
  fitText(g, name, v.stop, w - 32 - uw - 16, t, sizeof t);
  textAt(g, 16, top + 38, name, t);
  textAt(g, 16, top + 70, dest, v.sub);
  textAt(g, w - 16 - uw, top + 30, small, v.updated);
  g.fillRect(16, top + 88, w - 32, 2, INK);
  int body = top + 98, foot = h - 34;
  if (v.foot && v.foot[0]) textAt(g, 16, h - 12, small, v.foot);
  if (v.centre) return textMid(g, w / 2, (body + foot) / 2, head, v.centre);
  if (!v.n) return textMid(g, w / 2, (body + foot) / 2, head, v.none);
  const int rowH = 54;
  int rows = std::min(v.n, (foot - body) / rowH);
  for (int r = 0; r < rows; r++) {
    const BusRow &row = v.rows[r];
    int cy = body + r * rowH + rowH / 2;
    int lw = std::max(busRoute(g, 16, cy, 34, row.route, label), 84);
    int mw = textWidth(g, mins, row.when);
    textAt(g, w - 16 - mw, cy + 9, mins, row.when);
    fitText(g, dest, row.dest, w - 32 - lw - 16 - mw - 12, t, sizeof t);
    textAt(g, 16 + lw + 14, cy + 8, dest, t);
    if (r < rows - 1) g.drawFastHLine(16, body + (r + 1) * rowH, w - 32, INK);
  }
}

// What's near: the nearest stations and bus stops, to pick from.
struct NearRow {
  char name[44];
  char sub[48];               // a bus stop: "SW  ·  B63 B103"
  const char *routes[12];     // a station: its lines' labels
  int routeCount;
  char walk[12];              // "4 min"
};
struct NearbyView {
  const char *title;          // "Near you"
  const char *where;          // "From WiFi, within about 40 m"
  const char *subHead, *busHead;
  const char *subNote, *busNote;  // in place of rows: "Finding where you are...", "Add a Bus Time key..."
  int nSub, nBus;
  NearRow sub[4], bus[4];
  const char *typeBtn, *againBtn;
};

// Where things go on that screen, for drawing and for taps.
struct NearbyLayout {
  int rowH, rows;             // rows each list can show
  int subX, subY, busX, busY, colW;  // each list's first row (under its heading)
  int btnY, btnH, btnW, btn2X;
};
static NearbyLayout nearbyLayout(int w, int h, int top) {
  NearbyLayout L = {};
  L.rowH = 60, L.btnH = 52, L.btnY = h - 64;
  int y0 = top + 114;
  if (w > h) {
    L.colW = (w - 32 - 24) / 2;
    L.subX = 16, L.busX = 16 + L.colW + 24;
    L.subY = L.busY = y0;
    L.rows = std::min(4, (L.btnY - 8 - y0) / L.rowH);
  } else {
    L.colW = w - 32;
    L.subX = L.busX = 16;
    L.rows = std::min(4, (L.btnY - 8 - y0 - 44) / 2 / L.rowH);
    L.subY = y0;
    L.busY = y0 + L.rows * L.rowH + 44;
  }
  L.btnW = (w - 32 - 16) / 2;
  L.btn2X = 16 + L.btnW + 16;
  return L;
}

static void pill(Adafruit_GFX &g, int x, int y, int w, int h, const char *label, bool filled, const GFXfont *f) {
  if (filled) g.fillRoundRect(x, y, w, h, h / 2, INK);
  else
    for (int k = 0; k < 2; k++) g.drawRoundRect(x + k, y + k, w - 2 * k, h - 2 * k, h / 2 - k, INK);
  int16_t x1, y1;
  uint16_t tw, th;
  g.setFont(f);
  g.getTextBounds(label, 0, 0, &x1, &y1, &tw, &th);
  g.setFont(nullptr);
  textAt(g, x + (w - textWidth(g, f, label)) / 2, y + h / 2 - y1 - (int)th / 2, f, label, filled ? PAPER : INK);
}

static void nearbyList(Adafruit_GFX &g, int x, int y, int w, int rows, int rowH, const char *headText, const char *note, const NearRow *list, int n,
                       bool bus, const GFXfont *head, const GFXfont *nameF, const GFXfont *small, const GFXfont *bulletF) {
  textAt(g, x, y - 16, head, headText);
  g.fillRect(x, y - 8, w, 2, INK);
  if (!n) {
    char t[64];
    fitText(g, small, note ? note : "", w, t, sizeof t);
    textAt(g, x, y + 30, small, t);
    return;
  }
  for (int r = 0; r < std::min(n, rows); r++) {
    const NearRow &row = list[r];
    int ry = y + r * rowH;
    int ww = textWidth(g, small, row.walk);
    textAt(g, x + w - ww, ry + 24, small, row.walk);
    char t[48];
    fitText(g, nameF, row.name, w - ww - 12, t, sizeof t);
    textAt(g, x, ry + 24, nameF, t);
    if (bus) {
      fitText(g, small, row.sub, w, t, sizeof t);
      textAt(g, x, ry + 46, small, t);
    } else {
      int bx = x + 10;
      for (int k = 0; k < row.routeCount && bx < x + w - 20; k++) {
        bool wide = strlen(row.routes[k]) > 1;
        if (wide) bx += 6;
        routeBullet(g, bx, ry + 41, 10, row.routes[k], false, bulletF);
        bx += wide ? 38 : 25;
      }
    }
    g.drawFastHLine(x, ry + rowH - 4, w, INK);
  }
}

static void nearbyScreen(Adafruit_GFX &g, int w, int h, int top, const NearbyView &v, const GFXfont *title, const GFXfont *head,
                         const GFXfont *nameF, const GFXfont *small, const GFXfont *bulletF, const GFXfont *btn) {
  NearbyLayout L = nearbyLayout(w, h, top);
  textAt(g, 16, top + 38, title, v.title);
  char t[80];
  fitText(g, small, v.where ? v.where : "", w - 32, t, sizeof t);
  textAt(g, 16, top + 62, small, t);
  nearbyList(g, L.subX, L.subY, L.colW, L.rows, L.rowH, v.subHead, v.subNote, v.sub, v.nSub, false, head, nameF, small, bulletF);
  nearbyList(g, L.busX, L.busY, L.colW, L.rows, L.rowH, v.busHead, v.busNote, v.bus, v.nBus, true, head, nameF, small, bulletF);
  pill(g, 16, L.btnY, L.btnW, L.btnH, v.typeBtn, false, btn);
  pill(g, L.btn2X, L.btnY, L.btnW, L.btnH, v.againBtn, false, btn);
}

// The app's icon: a train from the front, its windows, lights and the rails' ends.
static void subwayIcon(Adafruit_GFX &g, int cx, int cy, int s, int t) {
  int w = s * 64 / 100, h = s * 76 / 100, x = cx - w / 2, y = cy - h / 2 - s / 16;
  g.fillRoundRect(x, y, w, h, s / 6, INK);
  g.fillRoundRect(x + t, y + t, w - 2 * t, h - 2 * t, s / 6 - t, PAPER);
  int wy = y + t + s / 12, ww = (w - 2 * t - s / 8 - s / 14) / 2, wh = h * 30 / 100;
  g.fillRoundRect(x + t + s / 16, wy, ww, wh, 3, INK);           // the windows
  g.fillRoundRect(x + w - t - s / 16 - ww, wy, ww, wh, 3, INK);
  int ly = y + h - t - s / 7;
  g.fillCircle(x + t + s / 9, ly, std::max(2, s / 16), INK);       // the lights
  g.fillCircle(x + w - t - s / 9 - 1, ly, std::max(2, s / 16), INK);
  thick(g, x + w / 4, y + h, x + w / 4 - s / 9, y + h + s / 8, t, INK);  // the rails
  thick(g, x + w * 3 / 4, y + h, x + w * 3 / 4 + s / 9, y + h + s / 8, t, INK);
}

}  // namespace fdraw
