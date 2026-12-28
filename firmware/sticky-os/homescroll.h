// Fork: how the home screen's apps scroll: they follow the finger, and carry
// on by themselves after a flick, slowing down to stop on a whole row. Only the
// sums, no drawing and no Arduino, so firmware/test/homescroll runs them on a
// computer. a05_home.ino draws what this says; a11_main.ino feeds it the touches.
//
// Made for e-paper: a quick refresh holds everything up for a good part of a
// second, so a scroll is a few pictures, not sixty a second. Each is drawn
// where the apps will be when it shows (`lead`), not where they were when it
// was started, and none is started while a flick may still be going on: the
// end of it, which says how fast it was, would be missed.
#pragma once

#include <math.h>
#include <stdint.h>

namespace homescroll {

// Settings > Display > Home scrolling: how far the apps move for the finger's movement.
static const float SENSITIVITY[] = {0.7f, 1.0f, 1.5f};
static const int SENSITIVITIES = sizeof SENSITIVITY / sizeof SENSITIVITY[0];

static const int SLOP = 30;              // px a finger moves before it's a scroll, not a tap (3 mm)
static const uint32_t FLICK_MS = 250;    // a drag this young may be a flick: nothing is drawn yet
static const float FLICK_SPEED = 0.3f;   // px a ms: at least this fast when it lifts carries on
static const float SLOW_SPEED = 0.6f;    // px a ms: slower than this, the apps follow the finger
static const int FOLLOW_PX = 12;         // the least movement worth a picture while following
static const float CARRY_MS = 250;       // a flick goes on for its speed times this
static const float EASE_MS = 250;        // the slowing down: this long takes off 63% of what's left
static const float STOP_PART = 0.12f;    // this part of a row or less left to go: stop there

class Scroll {
 public:
  enum Phase { IDLE, PRESSED, DRAG, GLIDE };

  Phase phase() const { return state; }
  bool moving() const { return state == DRAG || state == GLIDE; }
  float at() const { return pos; }  // px the apps are scrolled by, from the top

  void stop() { state = IDLE; count = 0; }

  // A finger came down. `top` is the first row on screen (when nothing moves);
  // of `rows` rows of `rowH` px, `visible` fit. True: it caught a glide, so it isn't a tap.
  bool press(int y, uint32_t now, int top, int rows, int visible, int rowH, float sensitivity) {
    bool caught = state == GLIDE;
    if (!caught) pos = top * (float)rowH;
    row = rowH;
    last = rows > visible ? rows - visible : 0;
    sens = sensitivity;
    downY = y, downAt = now, base = pos;
    count = 0, seenAt = 0;
    sample(y, now);
    state = caught ? DRAG : PRESSED;
    return caught;
  }

  // The finger is at y, `side` px across from where it came down. True: it's a scroll.
  bool move(int y, int side, uint32_t now) {
    if (state != PRESSED && state != DRAG) return false;
    sample(y, now);
    int dy = y - downY;
    if (state == PRESSED) {
      if (!last || abs_(dy) <= SLOP || abs_(dy) <= abs_(side)) return false;
      state = DRAG;
    }
    pos = clamp(base - dy * sens);
    return true;
  }

  // It lifted. True: it was a scroll, and the apps glide to a whole row (tick());
  // false: a tap, or a swipe that's something else's.
  bool lift(uint32_t now) {
    if (state != DRAG) {
      stop();
      return false;
    }
    glide(-speed() * sens, base, now);
    return true;
  }

  // A whole scroll at once, without a finger (serial "swipe", a sideways swipe): `rowsBy` rows from `top`.
  void jump(int rowsBy, uint32_t now, int top, int rows, int visible, int rowH) {
    row = rowH;
    last = rows > visible ? rows - visible : 0;
    pos = top * (float)rowH;
    begin(clampRow(top + rowsBy), now);
  }

  // While a finger drags: is a picture worth it now? `drawn` is where the last one had the apps.
  bool follow(uint32_t now, float drawn) const {
    if (state != DRAG || now - downAt < FLICK_MS || fabsf(speed()) > SLOW_SPEED) return false;
    return fabsf(pos - drawn) >= FOLLOW_PX;
  }

  // While gliding: moves the apps to where they'll be in `lead` ms (how long a
  // picture takes). True: they've arrived, on row target().
  bool tick(uint32_t now, uint32_t lead) {
    if (state != GLIDE) return false;
    float goal = goalRow * (float)row;
    float left = (from - goal) * expf(-(float)(now - glideAt + lead) / EASE_MS);
    if (fabsf(left) <= STOP_PART * row) {
      pos = goal;
      state = IDLE;
      return true;
    }
    pos = goal + left;
    return false;
  }

  int target() const { return goalRow; }

 private:
  static const int SAMPLES = 8;
  Phase state = IDLE;
  float pos = 0, base = 0, from = 0, sens = 1;
  int row = 1, last = 0, goalRow = 0, downY = 0;
  uint32_t downAt = 0, glideAt = 0, seenAt = 0;
  int ys[SAMPLES];
  uint32_t ts[SAMPLES];
  int count = 0;

  static int abs_(int v) { return v < 0 ? -v : v; }
  int clampRow(int r) const { return r < 0 ? 0 : r > last ? last : r; }
  float clamp(float p) const { return p < 0 ? 0 : p > last * (float)row ? last * (float)row : p; }

  void sample(int y, uint32_t now) {
    // A gap: a picture was being drawn. What came before it says nothing about
    // the speed now, nor does this one: the touch chip kept it from back then.
    bool gap = seenAt && now - seenAt > 80;
    seenAt = now;
    if (gap) {
      count = 0;
      return;
    }
    if (count == SAMPLES) {
      for (int i = 1; i < SAMPLES; i++) ys[i - 1] = ys[i], ts[i - 1] = ts[i];
      count--;
    }
    ys[count] = y, ts[count] = now, count++;
  }

  // The finger's, px a ms, down is positive: over the last 100 ms it was seen.
  float speed() const {
    if (count < 2) return 0;
    int i = count - 1;
    while (i > 0 && ts[count - 1] - ts[i - 1] <= 100) i--;
    uint32_t ms = ts[count - 1] - ts[i];
    return ms < 10 ? 0 : (ys[count - 1] - ys[i]) / (float)ms;
  }

  // Let go at `v` px a ms (down the list is positive), having started at `start`.
  void glide(float v, float start, uint32_t now) {
    bool flick = fabsf(v) >= FLICK_SPEED * sens;
    int r = (int)floorf(clamp(pos + (flick ? v * CARRY_MS : 0)) / row + 0.5f);
    if (flick) {  // however short, a flick moves at least a row its way
      int was = (int)floorf(start / row + 0.5f);
      if (v > 0 && r <= was) r = was + 1;
      if (v < 0 && r >= was) r = was - 1;
    }
    begin(clampRow(r), now);
  }

  void begin(int r, uint32_t now) {
    goalRow = r, from = pos, glideAt = now, count = 0;
    state = GLIDE;
  }
};

}  // namespace homescroll
