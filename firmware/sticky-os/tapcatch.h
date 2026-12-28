// Fork: taps made while the screen refreshes. The loop waits for a refresh, so
// a task reads the touch sensor meanwhile (fork_taps.ino) and hands each report
// to this, which keeps the taps for the loop to act on afterwards. No Arduino
// in here: firmware/test/tapcatch runs it on a computer.
#pragma once
#include <stdint.h>
#include <stdlib.h>

namespace tapcatch {

static const int MOST = 12;         // taps kept in one refresh
static const int MOVED = 70;        // px: further is a swipe (as in the loop), which isn't kept
static const uint32_t LOST = 150;   // ms without a report: the finger has gone (as in the loop)
static const uint32_t BOUNCE = 60;  // ms: a tap sooner after the last isn't one (as in the loop)

struct Point { int x, y; };

struct Catcher {
  Point taps[MOST];
  int count = 0;
  bool down = false;  // a finger is on the screen: the loop carries on with it
  int downX = 0, downY = 0, lastX = 0, lastY = 0;
  uint32_t downAt = 0, seenAt = 0, tapAt = 0;
  bool tapped = false;

  void begin() { count = 0, down = tapped = false; }

  // One look at the sensor: `fingers` > 0, touched at (x, y) on the screen; 0, let go;
  // less, nothing new (or a failed read).
  void report(int fingers, int x, int y, uint32_t now) {
    if (fingers > 0) {
      if (!down) down = true, downX = x, downY = y, downAt = now;
      lastX = x, lastY = y, seenAt = now;
    } else if (down && (fingers == 0 || now - seenAt > LOST)) {
      down = false;
      if (abs(lastX - downX) > MOVED || abs(lastY - downY) > MOVED) return;
      if (tapped && now - tapAt <= BOUNCE) return;
      tapped = true, tapAt = now;
      if (count < MOST) taps[count++] = {downX, downY};
    }
  }
};

}  // namespace tapcatch
