// The home screen's scrolling (homescroll.h): fingers played back sample by
// sample, on a panel that takes 400 ms a picture, as the board's loop does.
#include "homescroll.h"

#include <stdio.h>

#include <initializer_list>

using homescroll::Scroll;

static int failed;
#define CHECK(x) do { if (!(x)) printf("FAIL line %d: %s\n", __LINE__, #x), failed++; } while (0)

static const uint32_t PICTURE = 400;
static uint32_t now = 1000;

// Drags from y0 by dy in `ms`, a sample each 10 ms. Returns what lift() said.
static bool drag(Scroll &s, int dy, int ms, int top = 0, float sens = 1, int side = 0, int rows = 6, int visible = 3, int rowH = 146) {
  s.press(600, now, top, rows, visible, rowH, sens);
  for (int t = 10; t <= ms; t += 10) s.move(600 + dy * t / ms, side * t / ms, now += 10);
  return s.lift(now += 10);
}

// Runs a glide to its end: how many pictures it took (the last included).
static int settle(Scroll &s, bool &smooth) {
  int pictures = 0;
  float was = s.at(), step = 1e9;
  smooth = true;
  while (s.phase() == Scroll::GLIDE && pictures < 50) {
    s.tick(now, PICTURE);
    float d = fabsf(s.at() - was);
    if (d > step + 1) smooth = false;  // each step no longer than the one before
    step = d, was = s.at();
    pictures++;
    now += PICTURE + 10;
  }
  return pictures;
}

int main() {
  bool smooth;
  {  // a tap, and a shaky one
    Scroll s;
    CHECK(!drag(s, 0, 80));
    CHECK(!drag(s, 25, 80));
    CHECK(s.phase() == Scroll::IDLE);
  }
  {  // sideways: not a scroll
    Scroll s;
    CHECK(!drag(s, -60, 100, 0, 1, 200));
  }
  {  // every app fits: nothing to scroll
    Scroll s;
    CHECK(!drag(s, -300, 200, 0, 1, 0, 3));
  }
  {  // a slow drag stops on the nearest row
    Scroll s;
    CHECK(drag(s, -170, 1500));
    settle(s, smooth);
    CHECK(s.target() == 1 && s.at() == 146);
    CHECK(drag(s, -50, 1000, 1));  // less than half a row: back where it was
    settle(s, smooth);
    CHECK(s.target() == 1);
  }
  {  // a short flick still moves a row, each way
    Scroll s;
    CHECK(drag(s, -40, 80));
    settle(s, smooth);
    CHECK(s.target() == 1);
    CHECK(drag(s, 40, 80, 2));
    settle(s, smooth);
    CHECK(s.target() == 1);
  }
  {  // the faster the flick, the further; it slows down, and in few pictures
    Scroll s;
    int before = 0;
    for (int ms : {400, 200, 100, 50}) {
      CHECK(drag(s, -150, ms, 0, 1, 0, 40));
      int n = settle(s, smooth);
      CHECK(smooth);
      CHECK(n >= 1 && n <= 5);
      CHECK(s.target() >= before);
      before = s.target();
    }
    CHECK(before >= 5);
  }
  {  // never past either end
    Scroll s;
    CHECK(drag(s, -500, 100));
    settle(s, smooth);
    CHECK(s.target() == 3);
    CHECK(drag(s, 500, 100, 3));
    settle(s, smooth);
    CHECK(s.target() == 0 && s.at() == 0);
  }
  {  // a drag that stops before the finger lifts doesn't carry on
    Scroll s;
    s.press(600, now, 0, 40, 3, 146, 1);
    for (int i = 1; i <= 15; i++) s.move(600 - i * 20, 0, now += 10);
    for (int i = 0; i < 20; i++) s.move(300, 0, now += 10);
    CHECK(s.lift(now += 10));
    settle(s, smooth);
    CHECK(s.target() == 2);  // 300 px
  }
  {  // sensitivity: the same drag, further
    int got[homescroll::SENSITIVITIES];
    for (int i = 0; i < homescroll::SENSITIVITIES; i++) {
      Scroll s;
      drag(s, -400, 2000, 0, homescroll::SENSITIVITY[i], 0, 40);
      settle(s, smooth);
      got[i] = s.target();
    }
    CHECK(got[0] == 2 && got[1] == 3 && got[2] == 4);
  }
  {  // following: not while it may be a flick, then once it has moved enough
    Scroll s;
    s.press(600, now, 0, 6, 3, 146, 1);
    for (int i = 1; i <= 20; i++) {
      s.move(600 - i * 3, 0, now += 10);
      CHECK(!s.follow(now, 0));
    }
    for (int i = 21; i <= 30; i++) s.move(600 - i * 3, 0, now += 10);
    CHECK(s.follow(now, 0));
    CHECK(!s.follow(now, s.at() - 5));
    // A picture went up: the first report after it is an old one, and the jump to the next isn't speed.
    s.move(510, 0, now += PICTURE);
    s.move(400, 0, now += 10);
    s.move(400, 0, now += 10);
    s.move(400, 0, now += 10);
    CHECK(s.lift(now += 10));
    settle(s, smooth);
    CHECK(s.target() == 1);  // 200 px, no flick
  }
  {  // a touch stops a glide where it shows, and isn't a tap
    Scroll s;
    drag(s, -200, 100, 0, 1, 0, 40);
    s.tick(now, PICTURE);
    float shown = s.at();
    CHECK(s.press(600, now, 0, 40, 3, 146, 1));
    CHECK(s.at() == shown);
    CHECK(s.lift(now += 50));
    settle(s, smooth);
    CHECK(fabsf(s.at() - shown) <= 73);
  }
  {  // a screenful at once (a sideways swipe)
    Scroll s;
    s.jump(3, now, 0, 6, 3, 146);
    int n = settle(s, smooth);
    CHECK(s.target() == 3 && smooth && n >= 2 && n <= 3);
  }
  printf("homescroll: %s\n", failed ? "FAILED" : "all passed");
  return failed ? 1 : 0;
}
