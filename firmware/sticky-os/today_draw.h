// Fork: the Today app's screen, with no state of the board's, so a computer can draw it too
// (firmware/test/mock renders it into PNGs). todayapp.ino fills a TodayView and draws it.
//
// The minutes left as big as they go, what's on, when it ends, Done, what's next, and the day as a bar: what's done
// hatched, the block on now filling up, the rest in outline with its name where that fits.
#pragma once
#include <Adafruit_GFX.h>
#include <math.h>
#include <string.h>

#include "fork_draw.h"

namespace fdraw {

struct TodayFonts {
  const GFXfont *digits[4];  // biggest first
  const GFXfont *code;       // CodeLetters80
  const GFXfont *name, *nameSmall, *head, *text, *button, *small;  // bold 24pt, bold 18pt, 18pt, 12pt, bold 12pt, 9pt
};
struct TodayView {
  enum Kind { MESSAGE, CODE, BLOCK } kind;
  const char *title, *line;  // MESSAGE: in the middle; CODE: under the code
  char code[8];              // CODE: the letters to type in
  char number[8];            // BLOCK: "37"
  const char *unit;          // "min left"
  char name[64], until[48];  // "until 11:30 AM"
  char pace[24];             // "14m behind", or ""
  const char *nextLabel;     // "Next"
  char next[64], nextAt[12];
  const char *button;        // "" for none
  bool pressed;              // the button is waiting for its second tap
  char foot[80];             // only when something's wrong
  bool clock12;
  float now;                 // minutes since midnight
  int n;
  enum Look { TO_COME, DONE, ON_NOW };
  struct Part {
    float from, to;
    uint8_t look;
    const char *name;
  } parts[48];
};
struct TodayBox {
  int x, y, w, h;
};

// Where the button is, for the drawing and for the tap.
static TodayBox todayButton(int w, int h) {
  if (w > h) return {366, 218, 210, 60};
  return {(w - 240) / 2, 558, 240, 64};
}

// The app's icon: blocks one after another, as on a day's plan; the one on now is filled.
static void todayIcon(Adafruit_GFX &g, int cx, int cy, int s, int t) {
  int bh = s * 26 / 100, gap = s * 11 / 100, bw = s * 56 / 100, x = cx - s / 2, y = cy - (3 * bh + 2 * gap) / 2;
  for (int i = 0; i < 3; i++) {
    int bx = x + i * (s - bw) / 2, by = y + i * (bh + gap);
    g.fillRoundRect(bx, by, bw, bh, 5, INK);
    if (i != 1) g.fillRoundRect(bx + t, by + t, bw - 2 * t, bh - 2 * t, 3, PAPER);
  }
}

// The code's letters (CodeLetters.h: their offsets are from half way up, as the big digits'), centred, tops at `top`.
static void todayCode(Adafruit_GFX &g, const GFXfont *f, const char *s, int cx, int top, int gap) {
  auto known = [&](char c) { return c >= f->first && c <= f->last; };
  int total = -gap;
  for (const char *p = s; *p; p++)
    if (known(*p)) total += f->glyph[*p - f->first].xAdvance + gap;
  int x = cx - total / 2, base = top + f->yAdvance - f->yAdvance / 2;
  g.setFont(f);
  g.setTextColor(INK);
  for (const char *p = s; *p; p++) {
    if (!known(*p)) continue;
    g.setCursor(x, base);
    g.write(*p);
    x += f->glyph[*p - f->first].xAdvance + gap;
  }
  g.setFont(nullptr);
}

// A cut line shouldn't end on "with" or "the", or on a comma.
static void todayTidy(char *t) {
  static const char *const LEFT[] = {"a", "an", "and", "at", "by", "for", "in", "of", "on", "or", "the", "to", "with", "+", "&"};
  for (bool again = true; again;) {
    again = false;
    size_t k = strlen(t);
    while (k && strchr(" ,-(:/", t[k - 1])) t[--k] = 0;
    char *last = strrchr(t, ' ');
    for (const char *word : LEFT)
      if (last && !strcasecmp(last + 1, word)) {
        *last = 0;
        again = true;
        break;
      }
  }
}

// Text over two lines at most, broken at the space that leaves them most alike; returns how many it took.
static const int TODAY_LINE = 96;
static int todayLines(Adafruit_GFX &g, const GFXfont *f, const char *s, int room, char out[2][TODAY_LINE], bool *whole = nullptr) {
  out[0][0] = out[1][0] = 0;
  if (whole) *whole = true;
  if (textWidth(g, f, s) <= room) return snprintf(out[0], TODAY_LINE, "%s", s), 1;
  char first[TODAY_LINE];
  const char *best = nullptr, *last = nullptr;
  int bestW = room + 1;
  for (const char *p = strchr(s, ' '); p; p = strchr(p + 1, ' ')) {
    snprintf(first, sizeof first, "%.*s", (int)(p - s), s);
    int a = textWidth(g, f, first), b = textWidth(g, f, p + 1);
    if (a > room) break;
    last = p;  // the most that fits on the first line
    if (std::max(a, b) < bestW) best = p, bestW = std::max(a, b);
  }
  if (whole) *whole = best != nullptr;
  if (!last) return fitText(g, f, s, room, out[0], TODAY_LINE), 1;  // one long word
  const char *at = best ? best : last;
  snprintf(out[0], TODAY_LINE, "%.*s", (int)(at - s), s);
  fitText(g, f, at + 1, room, out[1], TODAY_LINE);
  if (!best) todayTidy(out[1]);
  return 2;
}

// The day, from its first block to its last. Under it the hours, as many as fit.
static void todayBar(Adafruit_GFX &g, int x, int y, int w, int h, const TodayView &v, const GFXfont *small) {
  if (!v.n) return;
  float from = v.parts[0].from, to = v.parts[0].to;
  for (int i = 1; i < v.n; i++) from = std::min(from, v.parts[i].from), to = std::max(to, v.parts[i].to);
  from = std::min(from, v.now), to = std::max(to, v.now);  // late, or early: now stays on the bar
  if (to - from < 30) to = from + 30;
  auto at = [&](float minute) { return x + (int)lroundf((minute - from) / (to - from) * w); };
  for (int i = 0; i < v.n; i++) {
    const TodayView::Part &p = v.parts[i];
    int x0 = at(p.from) + 1, x1 = std::max(at(p.to) - 1, x0 + 3), bw = x1 - x0;
    if (p.look == TodayView::DONE) {
      for (int k = -h; k < bw; k += 7)  // hatched, cut at the block's sides
        for (int d = 0; d < h; d++)
          if (k + d >= 0 && k + d < bw) g.drawPixel(x0 + k + d, y + h - 1 - d, INK);
      g.drawRect(x0, y, bw, h, INK);
      continue;
    }
    g.drawRect(x0, y, bw, h, INK);
    if (bw > 6) g.drawRect(x0 + 1, y + 1, bw - 2, h - 2, INK);
    if (p.look == TodayView::ON_NOW) g.fillRect(x0, y, std::max(0, std::min(at(v.now), x1) - x0), h, INK);
    else if (bw > 24) {
      char t[64];
      fitText(g, small, p.name, bw - 16, t, sizeof t);
      if (strcmp(t, p.name)) {  // not all of it: its first words, if any fit whole
        if (p.name[strlen(t)] != ' ' && p.name[strlen(t)] != ',') t[0] = 0;
        todayTidy(t);
        if (strlen(t) < 3) t[0] = 0;
      }
      textAt(g, x0 + 8, y + h / 2 + 5, small, t);
    }
  }
  int nx = at(v.now);
  g.fillTriangle(nx - 8, y - 13, nx + 8, y - 13, nx, y - 3, INK);
  float hour = w / ((to - from) / 60);
  int step = 1;
  while (hour * step < 46) step++;
  int right = 0;
  for (int m = (int)ceilf(from / 60) * 60; m <= to; m += 60) {
    if (m / 60 % step) continue;
    int hh = m / 60 % 24;
    char t[8];
    snprintf(t, sizeof t, "%d", v.clock12 ? (hh % 12 ? hh % 12 : 12) : hh);
    int tw = textWidth(g, small, t), tx = std::max(x, std::min(at(m) - tw / 2, x + w - tw));
    if (tx < right) continue;
    textAt(g, tx, y + h + 20, small, t);
    right = tx + tw + 8;
  }
}

static void todayScreen(Adafruit_GFX &g, int w, int h, int top, const TodayView &v, const TodayFonts &F) {
  bool tall = h > w;
  if (v.foot[0]) {
    char t[80];
    fitText(g, F.small, v.foot, w - 40, t, sizeof t);
    textMid(g, w / 2, h - 9, F.small, t);
  }
  if (v.kind != TodayView::BLOCK) {
    int y = (top + h) / 2 - 10;
    if (v.kind == TodayView::CODE) {
      y = top + (tall ? 210 : 104);
      todayCode(g, F.code, v.code, w / 2, y, tall ? 8 : 26);
      y += F.code->yAdvance + 82;
    }
    char lines[2][TODAY_LINE];
    const GFXfont *f = v.kind == TodayView::CODE ? F.head : textWidth(g, F.name, v.title) <= w - 40 ? F.name : F.nameSmall;
    int n = todayLines(g, f, v.title, w - 40, lines);
    for (int i = 0; i < n; i++) textMid(g, w / 2, y + i * 42, f, lines[i]);
    y += n * 42 + 2;
    n = v.line ? todayLines(g, F.text, v.line, w - 60, lines) : 0;
    for (int i = 0; i < n; i++) textMid(g, w / 2, y + i * 30, F.text, lines[i]);
    if (v.kind == TodayView::MESSAGE && v.n) todayBar(g, tall ? 24 : 28, h - (tall ? 124 : 118), w - (tall ? 48 : 56), tall ? 52 : 48, v, F.small);
    return;
  }

  // The number: the biggest digits that leave room.
  int room = tall ? w - 40 : 310;
  const GFXfont *d = F.digits[3];
  for (int i = 3; i >= (tall ? 0 : 1); i--)
    if (digitsWidth(F.digits[i], v.number) <= room) d = F.digits[i];
  int areaTop = top + 24, areaH = tall ? 240 : 190, numCx = tall ? w / 2 : 28 + room / 2;
  digits(g, d, v.number, numCx, areaTop + (areaH - d->yAdvance) / 2);
  textMid(g, numCx, areaTop + areaH + (tall ? 42 : 34), F.head, v.unit);

  // What's on. A long name goes a size smaller rather than losing words.
  char lines[2][TODAY_LINE];
  int tx = tall ? w / 2 : 366, tw = tall ? w - 40 : w - 366 - 24;
  const GFXfont *nf = F.name;
  bool whole;
  int n = todayLines(g, nf, v.name, tw, lines, &whole);
  if (!whole) nf = F.nameSmall, n = todayLines(g, nf, v.name, tw, lines);
  int step = nf == F.name ? 46 : 38, y = (tall ? 420 : top + 62) + (n == 1 ? 20 : 0);
  auto line = [&](int by, const GFXfont *f, const char *s) {
    if (tall) textMid(g, tx, by, f, s);
    else textAt(g, tx, by, f, s);
  };
  for (int i = 0; i < n; i++) line(y + i * step, nf, lines[i]);
  y += (n - 1) * step + 42;
  char t[80];
  fitText(g, F.head, v.until, tw, t, sizeof t);
  line(y, F.head, t);

  TodayBox b = todayButton(w, h);
  bool button = v.button && v.button[0];
  if (button) pill(g, b.x, b.y, b.w, b.h, v.button, v.pressed, F.button);
  if (tall) textMid(g, tx, y + 32, F.text, v.pace);
  else textAt(g, button ? b.x + b.w + 20 : b.x, b.y + b.h / 2 + 8, F.text, v.pace);

  // What's next, over the day: the name gives way first.
  int barX = tall ? 24 : 28, barW = w - 2 * barX, barH = tall ? 52 : 48, barY = tall ? 700 : 378, ny = barY - 26;
  int lw = textWidth(g, F.text, v.nextLabel), aw = v.nextAt[0] ? textWidth(g, F.text, v.nextAt) + 12 : 0;
  textAt(g, barX, ny, F.text, v.nextLabel);
  if (v.next[0]) {
    int nx = barX + lw + 10;
    fitText(g, F.button, v.next, barW - lw - 10 - aw, t, sizeof t);
    if (strcmp(t, v.next)) todayTidy(t);
    textAt(g, nx, ny, F.button, t);
    if (aw) textAt(g, nx + textWidth(g, F.button, t) + 12, ny, F.text, v.nextAt);
  }
  todayBar(g, barX, barY, barW, barH, v, F.small);
}

}  // namespace fdraw
