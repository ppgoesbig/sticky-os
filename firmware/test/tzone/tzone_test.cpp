// tzone.h on a computer: every zone on the list reads, and what a lookup changes.
#include <cstdlib>
#include <ctime>
#include <string>

#include "tzone.h"

static int failed, checks;
#define CHECK(c, ...) \
  do { \
    checks++; \
    if (!(c)) failed++, printf("FAIL %d: ", __LINE__), printf(__VA_ARGS__), printf("\n"); \
  } while (0)

static const char *NY = "EST5EDT,M3.2.0,M11.1.0", *CHI = "CST6CDT,M3.2.0,M11.1.0";
static const int64_t WINTER = 1798416000, SUMMER = 1782864000;  // 2026-12-28 and 2026-07-01, 00:00 UTC

static std::string look(const char *iana, int32_t offset, const char *current, int64_t at, bool &changed) {
  char out[64];
  changed = tzone::fromLookup(iana, offset, current, at, out, sizeof out);
  return out;
}

int main() {
  // The list: each zone reads, its offset is the C library's in winter and summer, none twice.
  for (int i = 0; i < tzone::CHOICE_COUNT; i++) {
    const tzone::Choice &c = tzone::CHOICES[i];
    CHECK(tzone::choiceOf(c.posix) == i, "%s is on the list twice", c.label);
    CHECK(strlen(c.posix) < 64, "%s is too long", c.label);
    setenv("TZ", c.posix, 1);
    tzset();
    for (int64_t t : {WINTER, SUMMER}) {
      int32_t off = -1;
      time_t tt = t;
      struct tm tm;
      localtime_r(&tt, &tm);
      CHECK(tzone::offsetAt(c.posix, t, off) && off == tm.tm_gmtoff, "%s: %d, not %ld", c.label, off, tm.tm_gmtoff);
    }
  }

  bool ch;
  // The trip this is for: set to New York, taken to Minnesota, and home again.
  CHECK(look("America/Chicago", -21600, NY, WINTER, ch) == CHI && ch, "New York to Minnesota, winter");
  CHECK(look("America/Chicago", -18000, NY, SUMMER, ch) == CHI && ch, "New York to Minnesota, summer");
  CHECK(look("America/New_York", -18000, CHI, WINTER, ch) == NY && ch, "and home");
  CHECK(look("America/New_York", -18000, NY, WINTER, ch) == NY && !ch, "at home nothing changes");
  // The same hour today, another rule: Phoenix has no summer time.
  CHECK(look("America/Phoenix", -25200, "MST7MDT,M3.2.0,M11.1.0", WINTER, ch) == "MST7" && ch, "Denver to Phoenix");
  // A zone the board doesn't know by name: left alone while the hour is right, else by its offset.
  CHECK(!ics::zonePosix("America/Indiana/Vevay"), "this test needs a name the table doesn't have");
  CHECK(look("America/Indiana/Vevay", -18000, NY, WINTER, ch) == NY && !ch, "an unknown name, the right hour");
  int32_t off;
  CHECK(look("America/Indiana/Vevay", -18000, CHI, WINTER, ch) == "<-0500>+5:00" && ch, "an unknown name, by offset");
  CHECK(tzone::offsetAt("<-0500>+5:00", WINTER, off) && off == -18000, "that reads back");
  CHECK(look("Asia/Nowhere", 20700, NY, WINTER, ch) == "<+0545>-5:45" && ch, "east, with minutes");
  CHECK(tzone::offsetAt("<+0545>-5:45", WINTER, off) && off == 20700, "that reads back too");
  // A country that changed its rules since: the lookup's offset wins over the table's.
  CHECK(look("America/Chicago", -18000, "UTC0", WINTER, ch) == "<-0500>+5:00" && ch, "the table is out of date");
  CHECK(look("UTC", 0, "nonsense", WINTER, ch) == "UTC0" && ch, "a current zone that doesn't read");

  CHECK(!strcmp(tzone::label(CHI), "Central (Chicago)"), "a zone's label");
  CHECK(!strcmp(tzone::label("<-0500>+5:00"), "<-0500>+5:00"), "one that isn't on the list");

  // How often.
  const uint8_t router[6] = {0x3c, 1, 2, 3, 4, 5}, other[6] = {0x3c, 1, 2, 3, 4, 6}, phone[6] = {0x3e, 9, 9, 9, 9, 9};
  const int64_t T0 = WINTER;
  CHECK(tzone::due(0, T0, router, router), "never looked");
  CHECK(!tzone::due(T0, T0 + 3601, router, router), "the same router, an hour on");
  CHECK(tzone::due(T0, T0 + 86400, router, router), "the same router, a day on");
  CHECK(tzone::due(T0, T0 + 60, router, other), "another router");
  CHECK(tzone::due(T0, T0 + 60, router, phone), "onto a hotspot");
  CHECK(!tzone::due(T0, T0 + 600, phone, phone), "the same hotspot, ten minutes on");
  CHECK(tzone::due(T0, T0 + 3600, phone, phone), "the same hotspot, an hour on: it may have flown");
  CHECK(tzone::due(T0, T0 - 5, router, router), "the clock went back");

  printf("tzone: %d checks, %d failed\n", checks, failed);
  return failed != 0;
}
