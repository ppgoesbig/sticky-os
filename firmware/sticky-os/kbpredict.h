// Fork: which key a tap on the on-screen keyboard is for. The nearest one, but
// near an edge the letters likely to come next reach a little further, as on a
// phone (nothing on the screen shows it). The middle of a key always types
// that key, whatever the words. No Arduino in here: firmware/test/kbpredict
// runs it on a computer.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include "kbletters.h"

namespace kbpredict {

static const int EDGE = 10;   // px inside a key where a likelier neighbour may win; further in, never
static const int REACH = 24;  // px outside every key where a tap still counts

// A letter's place in KB_LETTERS; anything else is as a space.
inline int slot(int c) {
  if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
  return c >= 'a' && c <= 'z' ? c - 'a' : 26;
}

inline int outside(int v, int from, int size) { return v < from ? from - v : v > from + size ? v - from - size : 0; }

template <class Key>
int distance(const Key &k, int x, int y) { return outside(x, k.x, k.w) + outside(y, k.y, k.h); }

// The nearest key to (x, y), or -1 when the tap is far from them all.
template <class Key>
int nearest(const Key *keys, int n, int x, int y) {
  int best = -1, bestDist = REACH + 1;
  for (int i = 0; i < n; i++) {
    int d = distance(keys[i], x, y);
    if (d < bestDist) bestDist = d, best = i;
  }
  return best;
}

// The key a tap is for, after the characters `before` and `last` (0: none).
// Keys have x, y, w, h and code; only a..z and the space take part, so shift,
// backspace, Done and the rest never grow and never give way.
template <class Key>
int pick(const Key *keys, int n, int x, int y, int before, int last) {
  int near = nearest(keys, n, x, y);
  if (near < 0) return near;
  auto letter = [](int code) { return (code >= 'a' && code <= 'z') || code == ' '; };
  const Key &k = keys[near];
  if (!letter(k.code)) return near;
  int dx = k.w / 2 - abs(x - (k.x + k.w / 2)), dy = k.h / 2 - abs(y - (k.y + k.h / 2));  // how far in from its edges
  if (dx >= EDGE && dy >= EDGE) return near;
  const int8_t *grow = KB_LETTERS[slot(before)][slot(last)];
  int best = near, bestScore = distance(k, x, y) - grow[slot(k.code)];
  for (int i = 0; i < n; i++) {
    if (!letter(keys[i].code)) continue;
    int d = distance(keys[i], x, y);
    if (d > REACH) continue;
    int score = d - grow[slot(keys[i].code)];
    if (score < bestScore) bestScore = score, best = i;
  }
  return best;
}

}  // namespace kbpredict
