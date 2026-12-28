// The taps kept while the screen refreshes: each once, where the finger came
// down; swipes and bounces dropped; a finger still down left to the loop.
#include <stdio.h>
#include "tapcatch.h"
using tapcatch::Catcher;
static int failed;
#define CHECK(c) do { if (!(c)) printf("FAIL line %d: %s\n", __LINE__, #c), failed++; } while (0)

// A finger down at x from t for ms, a report each 10 ms, then let go.
static void press(Catcher &c, int x, uint32_t t, uint32_t ms, int dx = 0) {
  for (uint32_t i = 0; i < ms; i += 10) c.report(1, x + (int)(dx * i / ms), 50, t + i);
  c.report(0, 0, 0, t + ms);
}

int main() {
  Catcher c;
  c.begin();
  for (int i = 0; i < 3; i++) press(c, 100 + 50 * i, 1000 + 180 * i, 80);
  CHECK(c.count == 3 && c.taps[0].x == 100 && c.taps[1].x == 150 && c.taps[2].x == 200 && c.taps[0].y == 50);
  CHECK(!c.down);
  c.begin();
  CHECK(!c.count);
  press(c, 100, 2000, 100, 200);  // a swipe
  CHECK(!c.count);
  press(c, 100, 2300, 80, 20);  // a finger that rolls a little: where it came down
  CHECK(c.count == 1 && c.taps[0].x == 100);
  press(c, 100, 2400, 20);  // a bounce, 40 ms after
  CHECK(c.count == 1);
  c.begin();
  c.report(1, 70, 50, 3000);
  c.report(-2, 0, 0, 3100);  // nothing new: still down
  CHECK(c.down && !c.count);
  c.report(-1, 0, 0, 3151);  // too long: it has gone
  CHECK(!c.down && c.count == 1);
  c.report(0, 0, 0, 3160);
  CHECK(c.count == 1);
  c.begin();
  press(c, 10, 4000, 60);
  c.report(1, 300, 60, 4200);
  c.report(1, 304, 61, 4210);
  CHECK(c.count == 1 && c.down && c.downX == 300 && c.lastX == 304 && c.downAt == 4200);  // the loop's now
  c.begin();
  for (int i = 0; i < 40; i++) press(c, i, 5000 + 100 * i, 20);
  CHECK(c.count == tapcatch::MOST);
  c.begin();
  press(c, 10, 0xFFFFFFF0u, 60);  // millis() wraps
  CHECK(c.count == 1);
  if (!failed) printf("tapcatch: all passed\n");
  return failed ? 1 : 0;
}
