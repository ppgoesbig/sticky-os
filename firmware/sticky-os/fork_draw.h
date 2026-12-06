// Fork (v1.16): drawings with no state of the board's, so a computer can
// draw them too (firmware/test/mock renders them into PNGs for mockups).
// Everything takes the canvas and its colours; nothing here reads settings.
#pragma once
#include <Adafruit_GFX.h>
#include <math.h>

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
  int ix0 = ox0 + t, ix1 = ox1 - t, inEave = eaveY + (int)(t / slope * 0) ;
  int inEaveY = inApex + (int)((ix1 - cx) * slope);
  g.fillTriangle(cx, inApex, ix0, inEaveY, ix1, inEaveY, PAPER);
  g.fillRect(ix0, inEaveY - 1, ix1 - ix0 + 1, baseY - t - inEaveY + 2, PAPER);
  (void)inEave;
  // The fan, its point low in the house.
  int R = (int)(r * 0.62f);
  wifiFanAt(g, cx, baseY - t - (int)(r * 0.16f), R, INK);
}

// ------------------------------------------------------------ quick settings' icons
// Each about s px square, centred on cx, cy, in colour c (white on a dark tile).

static void iconRotate(Adafruit_GFX &g, int cx, int cy, int s, uint16_t c) {
  int r = s / 2 - 1, t = std::max(3, s / 9);
  arc(g, cx, cy, r, t, 30, 300, c);
  // The arrowhead at the arc's end (300 degrees: up and to the left), pointing clockwise.
  float a = 300 * (float)M_PI / 180;
  int ex = cx + (int)(sinf(a) * (r - t / 2)), ey = cy - (int)(cosf(a) * (r - t / 2));
  int h = t * 2 + 2;
  g.fillTriangle(ex - h, ey - h + 2, ex + h, ey - 1, ex - h + 3, ey + h + 1, c);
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

}  // namespace fdraw
