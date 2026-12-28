// Fork: the board's time zone. The list Settings > Display > Time zone offers,
// and the rules for changing it when the board has travelled: which zone a
// lookup's answer means, and how often to look. No network and no screen here,
// so it's tested on a computer (firmware/test/tzone). The lookup itself is
// netFindZone() (net.h); fork_timezone.ino puts the two together.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "ics.h"

namespace tzone {

struct Choice {
  const char *label;  // on screen, 12pt
  const char *posix;  // device.timezone
};

// North America first, east to west, then the rest of the world, west to east.
static const Choice CHOICES[] = {
    {"Eastern (New York)", "EST5EDT,M3.2.0,M11.1.0"},
    {"Central (Chicago)", "CST6CDT,M3.2.0,M11.1.0"},
    {"Mountain (Denver)", "MST7MDT,M3.2.0,M11.1.0"},
    {"Arizona (Phoenix)", "MST7"},
    {"Pacific (Los Angeles)", "PST8PDT,M3.2.0,M11.1.0"},
    {"Alaska (Anchorage)", "AKST9AKDT,M3.2.0,M11.1.0"},
    {"Hawaii (Honolulu)", "HST10"},
    {"Atlantic (Halifax)", "AST4ADT,M3.2.0,M11.1.0"},
    {"Puerto Rico", "AST4"},
    {"Newfoundland", "NST3:30NDT,M3.2.0,M11.1.0"},
    {"Mexico City", "CST6"},
    {"Bogota, Lima", "<-05>5"},
    {"Sao Paulo", "<-03>3"},
    {"UTC", "UTC0"},
    {"London", "GMT0BST,M3.5.0/1,M10.5.0"},
    {"Paris, Berlin, Rome", "CET-1CEST,M3.5.0,M10.5.0/3"},
    {"Athens, Helsinki", "EET-2EEST,M3.5.0/3,M10.5.0/4"},
    {"Jerusalem", "IST-2IDT,M3.4.4/26,M10.5.0"},
    {"Johannesburg", "SAST-2"},
    {"Istanbul, Riyadh", "<+03>-3"},
    {"Dubai", "<+04>-4"},
    {"Karachi", "PKT-5"},
    {"India", "IST-5:30"},
    {"Bangkok", "<+07>-7"},
    {"Beijing, Shanghai", "CST-8"},
    {"Hong Kong", "HKT-8"},
    {"Singapore", "<+08>-8"},
    {"Seoul", "KST-9"},
    {"Tokyo", "JST-9"},
    {"Sydney, Melbourne", "AEST-10AEDT,M10.1.0,M4.1.0/3"},
    {"Auckland", "NZST-12NZDT,M9.5.0,M4.1.0/3"},
};
static const int CHOICE_COUNT = sizeof(CHOICES) / sizeof(CHOICES[0]);

inline int choiceOf(const char *posix) {  // -1: a zone that isn't on the list
  for (int i = 0; i < CHOICE_COUNT; i++)
    if (!strcmp(CHOICES[i].posix, posix)) return i;
  return -1;
}

// What to call a zone on screen: the list's name, else its rule as it's written.
inline const char *label(const char *posix) {
  int i = choiceOf(posix);
  return i < 0 ? posix : CHOICES[i].label;
}

// Seconds east of UTC at `utc`; false: not a zone the board can read.
inline bool offsetAt(const char *posix, int64_t utc, int32_t &offset) {
  ics::Tz z;
  if (!ics::parsePosixTz(posix, z)) return false;
  offset = z.offsetAt(utc);
  return true;
}

// A lookup says: the zone called `iana`, `offset` seconds east of UTC right
// now. The device.timezone that means goes into `out`; true when it isn't what
// the board has (`current`). A zone the board knows by name brings its summer
// time rule. One it doesn't know leaves the board alone while the hour is
// right, else it's set by its offset (put right again by a later lookup).
inline bool fromLookup(const char *iana, int32_t offset, const char *current, int64_t utc, char *out, size_t cap) {
  int32_t have;
  const char *known = ics::zonePosix(iana);
  if (known && offsetAt(known, utc, have) && have == offset) {
    snprintf(out, cap, "%s", known);
  } else if (offsetAt(current, utc, have) && have == offset) {
    snprintf(out, cap, "%s", current);
  } else {
    int32_t m = (offset < 0 ? -offset : offset) / 60;
    snprintf(out, cap, "<%c%02d%02d>%c%d:%02d", offset < 0 ? '-' : '+', (int)(m / 60), (int)(m % 60),
             offset < 0 ? '+' : '-', (int)(m / 60), (int)(m % 60));  // POSIX counts west
  }
  return strcmp(out, current) != 0;
}

// Whether to look again. A router stays where it is: on the same one, once a
// day will do. A phone's hotspot travels, under the same name: once an hour.
// Phones make their hotspot's address up, which its "locally administered" bit
// says. `last`, `now`: unix seconds, last 0: never looked.
static const int64_t ROUTER_EVERY_S = 24 * 3600, PHONE_EVERY_S = 3600;
inline bool due(int64_t last, int64_t now, const uint8_t lastAp[6], const uint8_t ap[6]) {
  if (!last || now < last || memcmp(lastAp, ap, 6)) return true;
  return now - last >= ((ap[0] & 2) ? PHONE_EVERY_S : ROUTER_EVERY_S);
}

}  // namespace tzone
