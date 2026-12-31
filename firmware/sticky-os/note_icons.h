// Fork: the marks of the kinds of notes, each in the 28 x 28 square whose
// top-left is x, y. `ink` on `paper` (paper only where the mark has a filled part).
#pragma once
#include <Adafruit_GFX.h>

#include "notetitle.h"

namespace noteicons {

// A line three pixels thick.
static inline void bold(Adafruit_GFX &g, int x0, int y0, int x1, int y1, uint16_t c) {
  for (int k = -1; k <= 1; k++) g.drawLine(x0 + k, y0, x1 + k, y1, c), g.drawLine(x0, y0 + k, x1, y1 + k, c);
}
static inline void two(Adafruit_GFX &g, int x0, int y0, int x1, int y1, uint16_t c) {
  g.drawLine(x0, y0, x1, y1, c);
  if (abs(x1 - x0) > abs(y1 - y0)) g.drawLine(x0, y0 + 1, x1, y1 + 1, c);
  else g.drawLine(x0 + 1, y0, x1 + 1, y1, c);
}

// A shopping bag with its handle; bought: filled, with a tick.
static inline void bag(Adafruit_GFX &g, int x, int y, bool done, uint16_t ink, uint16_t paper) {
  for (int k = 0; k < 2; k++) g.drawRoundRect(x + 8 + k, y + 1 + k, 12 - 2 * k, 16, 5 - k, ink);  // the handle
  g.fillRoundRect(x + 2, y + 9, 24, 18, 3, ink);
  if (done) {
    for (int k = 0; k < 3; k++) {
      g.drawLine(x + 8, y + 17 + k, x + 12, y + 21 + k, paper);
      g.drawLine(x + 12, y + 21 + k, x + 20, y + 12 + k, paper);
    }
    return;
  }
  g.fillRoundRect(x + 4, y + 11, 20, 14, 2, paper);
  g.fillRect(x + 8, y + 11, 2, 4, ink), g.fillRect(x + 18, y + 11, 2, 4, ink);  // the handle's ends, on the front
}

// A page with its corner folded and lines of writing.
static inline void page(Adafruit_GFX &g, int x, int y, uint16_t ink) {
  two(g, x + 4, y + 1, x + 17, y + 1, ink);
  g.fillRect(x + 4, y + 1, 2, 26, ink);
  g.fillRect(x + 4, y + 25, 20, 2, ink);
  g.fillRect(x + 22, y + 8, 2, 19, ink);
  two(g, x + 17, y + 1, x + 23, y + 8, ink);
  g.fillRect(x + 16, y + 1, 2, 8, ink), g.fillRect(x + 16, y + 7, 7, 2, ink);  // the fold
  g.fillRect(x + 9, y + 12, 10, 2, ink), g.fillRect(x + 9, y + 16, 10, 2, ink), g.fillRect(x + 9, y + 20, 7, 2, ink);
}

// A light bulb, lit: rays, the glass, its screw.
static inline void bulb(Adafruit_GFX &g, int x, int y, uint16_t ink, uint16_t paper) {
  int cx = x + 14, cy = y + 13;
  g.fillCircle(cx, cy, 7, ink), g.fillCircle(cx, cy, 5, paper);
  g.fillRect(cx - 3, cy + 5, 7, 4, ink), g.fillRect(cx - 1, cy + 4, 3, 4, paper);  // the neck
  g.fillRect(cx - 4, cy + 9, 9, 2, ink), g.fillRect(cx - 3, cy + 12, 7, 2, ink);
  g.fillRect(cx, y, 2, 4, ink);
  g.fillRect(x + 1, cy - 1, 4, 2, ink), g.fillRect(x + 24, cy - 1, 4, 2, ink);
  two(g, x + 4, y + 3, x + 6, y + 5, ink), two(g, x + 23, y + 3, x + 21, y + 5, ink);
}

// A beetle: a bug report.
static inline void beetle(Adafruit_GFX &g, int x, int y, uint16_t ink, uint16_t paper) {
  int cx = x + 14;
  two(g, cx - 2, y + 5, cx - 6, y + 1, ink), two(g, cx + 2, y + 5, cx + 6, y + 1, ink);  // feelers
  g.fillCircle(cx, y + 8, 4, ink);
  g.fillRoundRect(cx - 7, y + 10, 15, 17, 7, ink);
  g.fillRect(cx - 7, y + 12, 15, 1, paper);
  g.fillRect(cx, y + 13, 1, 13, paper);  // the wings
  for (int s = -1; s <= 1; s += 2) {
    two(g, cx + 7 * s, y + 14, cx + 12 * s, y + 10, ink);
    two(g, cx + 7 * s, y + 18, cx + 13 * s, y + 18, ink);
    two(g, cx + 7 * s, y + 22, cx + 12 * s, y + 26, ink);
  }
}

// A question mark in a ring.
static inline void question(Adafruit_GFX &g, int x, int y, uint16_t ink) {
  int cx = x + 14, cy = y + 14;
  g.drawCircle(cx, cy, 13, ink), g.drawCircle(cx, cy, 12, ink);
  bold(g, cx - 4, cy - 4, cx - 2, cy - 7, ink);
  bold(g, cx - 2, cy - 7, cx + 2, cy - 7, ink);
  bold(g, cx + 2, cy - 7, cx + 4, cy - 4, ink);
  bold(g, cx + 4, cy - 4, cx, cy, ink);
  bold(g, cx, cy, cx, cy + 2, ink);
  g.fillRect(cx - 1, cy + 6, 3, 3, ink);
}

// A ruler.
static inline void ruler(Adafruit_GFX &g, int x, int y, uint16_t ink) {
  g.drawRect(x + 1, y + 7, 26, 14, ink), g.drawRect(x + 2, y + 8, 24, 12, ink);
  for (int k = 0; k < 5; k++) g.fillRect(x + 5 + 4 * k, y + 8, 2, k % 2 ? 4 : 7, ink);
}

}  // namespace noteicons
