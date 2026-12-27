// Fork: the Today app's day (todayapp.ino), in plain C++ so a computer can test it (firmware/test/today).
//
// Today Timer's screens server lays the day out and sends it as short lines (dayLines() in its lib/day.ts). What's on
// now is worked out here from the board's own clock, the same way every other screen does, so the minutes go on
// counting without the network.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace dayplan {

static const int MAX_BLOCKS = 48;  // a longer day keeps its first ones

struct Block {
  float from, to, length;  // minutes since midnight; the planned minutes
  float expected;          // when it should end to be on schedule, or NAN
  bool done, fixed;
  char id[40], name[64];
};
struct Day {
  char at[24];             // the server's stamp, sent back to ask only for changes
  char date[12];           // "2026-12-27"
  bool live;               // follows the clock; else paused, or a block started by hand
  char focus[40];          // then: the block that was picked, or ""
  char timer[40];          // and the block its timer is for, or ""
  long timerLeft;          // seconds left when it was set
  double timerEnds;        // unix seconds, 0 while paused
  int n;
  Block b[MAX_BLOCKS];
};

// The next word of a line, cut to fit; p moves past it and the space after it.
static bool word(const char *&p, const char *end, char *out, size_t cap) {
  size_t k = 0;
  while (p < end && *p != ' ') {
    if (k + 1 < cap) out[k++] = *p;
    p++;
  }
  out[k] = 0;
  if (p < end) p++;
  return k > 0;
}

// The rest of the line, cut at a whole UTF-8 character.
static void rest(const char *p, const char *end, char *out, size_t cap) {
  size_t k = end - p;
  if (k >= cap) {
    k = cap - 1;
    while (k > 0 && (p[k] & 0xC0) == 0x80) k--;
  }
  memcpy(out, p, k);
  out[k] = 0;
}

// The server's lines into d. False when it isn't a day this build can read (d is then empty).
static bool parse(const char *text, Day &d) {
  memset(&d, 0, sizeof d);
  d.live = true;
  bool known = false;
  for (const char *line = text; *line;) {
    const char *end = strchr(line, '\n');
    if (!end) end = line + strlen(line);
    const char *p = line, *stop = end > line && end[-1] == '\r' ? end - 1 : end;
    line = *end ? end + 1 : end;
    char key[8], w[40];
    if (!word(p, stop, key, sizeof key)) continue;
    if (!strcmp(key, "today")) known = word(p, stop, w, sizeof w) && !strcmp(w, "1");
    else if (!known) break;
    else if (!strcmp(key, "at")) word(p, stop, d.at, sizeof d.at);
    else if (!strcmp(key, "date")) word(p, stop, d.date, sizeof d.date);
    else if (!strcmp(key, "live")) d.live = p < stop && *p == '1';
    else if (!strcmp(key, "focus")) word(p, stop, d.focus, sizeof d.focus);
    else if (!strcmp(key, "timer")) {
      word(p, stop, d.timer, sizeof d.timer);
      if (word(p, stop, w, sizeof w)) d.timerLeft = atol(w);
      if (word(p, stop, w, sizeof w)) d.timerEnds = atof(w);
    } else if (!strcmp(key, "b") && d.n < MAX_BLOCKS) {
      Block &b = d.b[d.n];
      char from[16], to[16], expected[16], length[16], flags[8], color[12];
      if (!word(p, stop, from, sizeof from) || !word(p, stop, to, sizeof to) || !word(p, stop, expected, sizeof expected) ||
          !word(p, stop, length, sizeof length) || !word(p, stop, flags, sizeof flags) || !word(p, stop, color, sizeof color) ||
          !word(p, stop, b.id, sizeof b.id))
        continue;
      b.from = atof(from), b.to = atof(to), b.length = atof(length);
      b.expected = expected[0] == '-' ? NAN : atof(expected);
      b.done = strchr(flags, 'd'), b.fixed = strchr(flags, 'f');
      rest(p, stop, b.name, sizeof b.name);
      d.n++;
    }
  }
  if (known && strlen(d.date) == 10 && d.at[0]) return true;
  memset(&d, 0, sizeof d);
  return false;
}

enum State { NO_PLAN, EMPTY, COMPLETE, ON };  // NO_PLAN: the shared day isn't today's
struct Now {
  State state;
  int block, next;  // places in Day::b, or -1
  double seconds;   // left on the block; negative once it runs over
  bool running;     // false while paused
  float until;      // the minute it's due to end; NAN while paused
  float startsAt;   // set (not NAN) when the block hasn't begun yet
  float nextAt;     // when the next one starts; NAN when it only starts once this one is done
  int variance;     // whole minutes ahead (+) or behind (-)
};

static int whole(double minutes) { return (int)(minutes < 0 ? -floor(-minutes + 0.5) : floor(minutes + 0.5)); }

// What's on: `date` is the board's, `minute` the minutes since midnight (with the seconds as a fraction), `unixNow` its clock.
static Now glance(const Day &d, const char *date, double minute, double unixNow) {
  Now now = {NO_PLAN, -1, -1, 0, false, NAN, NAN, NAN, 0};
  if (strcmp(d.date, date)) return now;
  now.state = EMPTY;
  if (!d.n) return now;
  int first = -1, fixed = -1, picked = -1, lastDone = -1;
  for (int i = 0; i < d.n; i++) {
    const Block &b = d.b[i];
    if (b.done) {
      if (lastDone < 0 || b.to > d.b[lastDone].to) lastDone = i;
      continue;
    }
    if (first < 0) first = i;
    if (fixed < 0 && b.fixed && minute >= b.from && minute < b.to) fixed = i;
    if (picked < 0 && !d.live && d.focus[0] && !strcmp(b.id, d.focus)) picked = i;
  }
  now.block = picked >= 0 ? picked : fixed >= 0 ? fixed : first;
  if (now.block < 0) {
    now.state = COMPLETE;
    if (lastDone >= 0 && !isnan(d.b[lastDone].expected)) now.variance = whole((double)d.b[lastDone].expected - d.b[lastDone].to);
    return now;
  }
  now.state = ON;
  const Block &b = d.b[now.block];
  bool manual = !d.live && d.timer[0] && !strcmp(d.timer, b.id);
  now.running = d.live || (manual && d.timerEnds > 0);
  now.seconds = d.live ? (b.to - minute) * 60 : manual ? d.timerEnds > 0 ? d.timerEnds - unixNow : (double)d.timerLeft : b.length * 60.0;
  if (now.running) now.until = d.live ? b.to : (float)(minute + now.seconds / 60);
  if (d.live && minute < b.from) now.startsAt = b.from;
  for (int i = 0; i < d.n && now.next < 0; i++)
    if (!d.b[i].done && i != now.block) now.next = i;
  if (now.next >= 0) {
    const Block &next = d.b[now.next];
    bool onTime = now.running && now.seconds >= 0 && next.from >= now.until - 1;
    if (next.from > minute && (next.fixed || onTime)) now.nextAt = next.from;
  }
  if (!isnan(b.expected)) now.variance = whole(b.expected - fmax(b.to, minute));
  return now;
}

// Whole minutes, for a screen that changes once a minute. Never 0 while the block is on.
static int minutesOf(double seconds) {
  int m = (int)floor(fabs(seconds) / 60 + 0.5);
  return m < 1 ? 1 : m;
}

// "11:30 AM", or "11:30" with a 24-hour clock.
static void clockText(char *out, size_t cap, double minute, bool clock12) {
  int m = (((int)floor(minute + 0.000001)) % 1440 + 1440) % 1440, h = m / 60;
  if (clock12) snprintf(out, cap, "%d:%02d %s", h % 12 ? h % 12 : 12, m % 60, h < 12 ? "AM" : "PM");
  else snprintf(out, cap, "%02d:%02d", h, m % 60);
}

}  // namespace dayplan
