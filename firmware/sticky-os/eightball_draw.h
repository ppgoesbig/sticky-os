// Fork: the 8 Ball's ball, with no state of the board's, so a computer can draw it too
// (firmware/test/mock renders it into PNGs). games_eightball.ino draws it on the screen.
//
// A black ball with a white window. Before the first question the window shows an 8; while
// the decision model thinks, a triangle with three dots; then the triangle with the answer in it,
// on as many lines as it needs (bold 12pt, else bold 9pt), each as wide as the triangle is there.
#pragma once
#include <Adafruit_GFX.h>
#include <string.h>

#include "fork_draw.h"

namespace eightball {

// Lines of `s` that fit the widths room(i) gives (line i), at most `most`; false when they don't.
template <class Room>
static bool ballWrap(Adafruit_GFX &g, const GFXfont *f, const char *s, Room room, int most, char lines[][64], int &n) {
  n = 0;
  const char *p = s;
  while (*p) {
    while (*p == ' ') p++;
    if (!*p) break;
    if (n == most) return false;
    char line[64] = "";
    const char *q = p, *fits = nullptr;
    while (true) {  // the most whole words that fit
      const char *e = strchr(q, ' ');
      if (!e) e = q + strlen(q);
      char tryLine[64];
      size_t len = (size_t)(e - p) < sizeof tryLine - 1 ? (size_t)(e - p) : sizeof tryLine - 1;
      memcpy(tryLine, p, len), tryLine[len] = 0;
      if (fdraw::textWidth(g, f, tryLine) > room(n)) break;
      strcpy(line, tryLine), fits = e;
      if (!*e) break;
      q = e + 1;
    }
    if (!fits) return false;  // one word wider than the line
    strcpy(lines[n++], line);
    p = fits;
  }
  return true;
}

// The ball at cx, cy, radius R. `answer`: the words to show (nullptr: the 8, before any question);
// `waiting`: the model is thinking (three dots). Fonts: bold 12pt and bold 9pt for the answer, `digits` for the 8.
static void ballDraw(Adafruit_GFX &g, int cx, int cy, int R, const char *answer, bool waiting, const GFXfont *bold12, const GFXfont *bold9,
                     const GFXfont *digits) {
  using fdraw::INK;
  using fdraw::PAPER;
  g.fillCircle(cx, cy, R, INK);
  fdraw::arc(g, cx, cy, R * 86 / 100, 5, 292, 338, PAPER);  // a shine, top left
  fdraw::arc(g, cx, cy, R * 86 / 100, 5, 346, 352, PAPER);
  int rw = R * 64 / 100;  // the window
  g.fillCircle(cx, cy, rw, PAPER);
  if (!answer && !waiting) {
    int top = cy - digits->yAdvance / 2 - digits->yAdvance / 12;
    fdraw::digits(g, digits, "8", cx, top);
    return;
  }
  // The triangle, point down, just inside the window; its top edge is where the text starts.
  int rt = rw - 3, yTop = cy - rt / 2, yTip = cy + rt, half = rt * 866 / 1000;
  for (int k = 0; k < 3; k++) {
    g.drawLine(cx - half + k, yTop + k, cx + half - k, yTop + k, INK);
    g.drawLine(cx - half + k, yTop + k, cx, yTip - k, INK);
    g.drawLine(cx + half - k, yTop + k, cx, yTip - k, INK);
  }
  if (waiting) {
    for (int i = -1; i <= 1; i++) g.fillCircle(cx + i * rt / 4, yTop + rt / 2, 6, INK);
    return;
  }
  // The answer: lines as wide as the triangle at their baseline (the narrow end), less a margin.
  const GFXfont *fonts[] = {bold12, bold9};
  for (const GFXfont *f : fonts) {
    int lh = f->yAdvance * 85 / 100, cap = lh * 72 / 100;
    for (int most = 3; most <= 4; most++) {
      auto baseline = [&](int i) { return yTop + 7 + cap + i * lh; };
      auto room = [&](int i) { return 2 * half * (yTip - baseline(i)) / (yTip - yTop) - 10; };
      char lines[4][64];
      int n;
      if (!ballWrap(g, f, answer, room, most, lines, n)) continue;
      if (f == bold9 || most == 3) {
        for (int i = 0; i < n; i++) fdraw::textMid(g, cx, baseline(i), f, lines[i], INK);
        return;
      }
    }
  }
  fdraw::textMid(g, cx, yTop + 30, bold9, answer, INK);  // nothing fitted: one line, as it comes
}

// Where things go on the 8 Ball's screen, from its size and the top of the space under the header:
// the ball; the question (and the small line on who picked) beside it in landscape, under it upright;
// Ask again (a pill), and the two round buttons, Speak and Type, at the bottom of that column.
struct Layout {
  int cx, cy, R;              // the ball
  int px, pw;                 // the column the words and buttons are in: its left and width
  int questionY, noteY;       // baselines: the question (two lines at most), then the line on who picked
  int againY, againH;         // Ask again's top and height (across the column)
  int buttonsY, speakX, typeX;  // the round buttons' centres
};
static Layout layout(int w, int h, int top) {
  Layout L;
  bool tall = h > w;
  if (tall) {
    L.R = 168, L.cx = w / 2, L.cy = top + 12 + L.R;
    L.px = 24, L.pw = w - 48;
    L.questionY = L.cy + L.R + 40, L.noteY = L.questionY + 60;
  } else {
    L.R = 164, L.cx = 36 + L.R, L.cy = top + (h - top) / 2 - 4;
    L.px = L.cx + L.R + 36, L.pw = w - 24 - L.px;
    L.questionY = top + 36, L.noteY = L.questionY + 60;
  }
  L.buttonsY = h - 66;
  L.againH = 56, L.againY = L.buttonsY - 40 - 24 - L.againH;
  L.speakX = L.px + L.pw / 2 - 70, L.typeX = L.px + L.pw / 2 + 70;
  return L;
}

}  // namespace eightball
