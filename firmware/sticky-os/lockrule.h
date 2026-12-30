// Fork: when the board asks for its PIN, worked out on its own so it can be
// tested on a computer (firmware/test/lock). Times are microseconds of the
// chip's own clock, which runs on through sleep and which neither a time
// server nor the clock's setting can move.
#pragma once
#include <stdint.h>

namespace lockrule {

static const int IDLE_HOURS[] = {1, 4, 12, 24};  // Settings > Lock: how long untouched before the PIN
static const int IDLE_CHOICES = 4, IDLE_DEFAULT = 2;
// However much it's used: whoever picks it up in time can't keep it open by playing with it.
static const int PROOF_HOURS = 72;
static const uint64_t HOUR_US = 3600ULL * 1000000ULL;

struct Seen {
  uint64_t used;    // the last touch, button, PIN or trusted network
  uint64_t proved;  // the last PIN or trusted network
};

// When the PIN is next needed.
inline uint64_t dueAt(const Seen &s, int idleHours) {
  uint64_t a = s.used + idleHours * HOUR_US, b = s.proved + PROOF_HOURS * HOUR_US;
  return a < b ? a : b;
}

// A clock that went backwards isn't to be trusted: it's due.
inline bool due(const Seen &s, int idleHours, uint64_t now) {
  return now < s.used || now < s.proved || now >= dueAt(s, idleHours);
}

// Seconds to wait after `fails` wrong PINs in a row.
inline uint32_t waitAfter(int fails) {
  return fails < 5 ? 0 : fails == 5 ? 30 : fails == 6 ? 60 : fails == 7 ? 300 : fails == 8 ? 900 : 3600;
}

}  // namespace lockrule
