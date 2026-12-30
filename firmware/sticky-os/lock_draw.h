// Fork: the lock's drawings (fork_lock.ino), with no state of the board's, so
// firmware/test/mock can draw them on a computer too. The keys sit where the
// Timer's do.
#pragma once
#include "fork_draw.h"

namespace lockdraw {
using fdraw::INK;
using fdraw::PAPER;

static const int DIGITS = 6;
static const int KEYS = 12;  // 0..8 the digits 1..9, 9 Forgot or Cancel, 10 the digit 0, 11 Del
static const int BAR = 44;   // the status bar's height: left free on the lock screen too

struct Fonts { const GFXfont *big, *bold, *small; };  // bold 18, bold 12, bold 9

// A padlock about s px high around cx, cy.
static void padlock(Adafruit_GFX &g, int cx, int cy, int s, uint16_t ink = INK, uint16_t paper = PAPER) {
  int w = s * 3 / 4, body = s * 11 / 20, top = cy + s / 2 - body, r = s / 4, t = s < 40 ? 3 : s / 10;
  g.fillRoundRect(cx - r, cy - s / 2, 2 * r, s * 3 / 4, r, ink);  // filled, then hollowed: no pinholes
  g.fillRoundRect(cx - r + t, cy - s / 2 + t, 2 * (r - t), s * 3 / 4 - t, r - t, paper);
  g.fillRoundRect(cx - w / 2, top, w, body, s / 10, ink);
  g.fillCircle(cx, top + body * 2 / 5, s < 40 ? 2 : s / 16, paper);
  g.fillRect(cx - (s < 40 ? 1 : s / 40), top + body * 2 / 5, s < 40 ? 2 : s / 20 + 1, body / 3, paper);
}

static void key(int i, int W, int H, int &x, int &y, int &w, int &h) {
  bool tall = H > W;
  int left = tall ? 24 : 496, top = tall ? BAR + 320 : BAR + 24, gap = 12;
  w = ((tall ? W - 48 : W - 24 - left) - 2 * gap) / 3;
  h = tall ? 92 : (H - 24 - top - 3 * gap) / 4;
  x = left + (i % 3) * (w + gap);
  y = top + (i / 3) * (h + gap);
}

static int keyAt(int px, int py, int W, int H) {
  for (int i = 0; i < KEYS; i++) {
    int x, y, w, h;
    key(i, W, H, x, y, w, h);
    if (px >= x && px < x + w && py >= y && py < y + h) return i;
  }
  return -1;
}

static const int TEXT_W = 430;  // the widest line beside (or over) the keys

static void pad(Adafruit_GFX &g, int W, int H, const Fonts &f, const char *title, int typed, const char *line1, const char *line2,
                const char *corner, const char *del) {
  bool tall = H > W;
  int cx = tall ? W / 2 : 24 + 448 / 2, y = BAR + (tall ? 52 : 80);
  padlock(g, cx, y, 64);
  fdraw::textMid(g, cx, y + 84, f.big, title);
  int step = 38, x = cx - step * (DIGITS - 1) / 2;
  for (int i = 0; i < DIGITS; i++, x += step) {
    if (i < typed) g.fillCircle(x, y + 124, 11, INK);
    else g.drawCircle(x, y + 124, 11, INK), g.drawCircle(x, y + 124, 10, INK);
  }
  fdraw::textMid(g, cx, y + 178, f.bold, line1);
  fdraw::textMid(g, cx, y + 208, f.bold, line2);
  for (int i = 0; i < KEYS; i++) {
    int bx, by, w, h;
    key(i, W, H, bx, by, w, h);
    g.drawRoundRect(bx, by, w, h, 16, INK);
    g.drawRoundRect(bx + 1, by + 1, w - 2, h - 2, 15, INK);
    char d[2] = {(char)(i < 9 ? '1' + i : '0'), 0};
    bool digit = i < 9 || i == 10;
    fdraw::textMid(g, bx + w / 2, by + h / 2 + (digit ? 13 : 6), digit ? f.big : f.small, digit ? d : i == 9 ? corner : del);
  }
}

// While the board sleeps locked, without the clock: nothing of what was on the screen.
static void asleep(Adafruit_GFX &g, int W, int H, const Fonts &f, const char *title, const char *line) {
  padlock(g, W / 2, H / 2 - 50, 96);
  fdraw::textMid(g, W / 2, H / 2 + 50, f.big, title);
  fdraw::textMid(g, W / 2, H / 2 + 86, f.bold, line);
}

}  // namespace lockdraw
