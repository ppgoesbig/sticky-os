// The Today app's day (todayplan.h) against Today Timer's own logic: days.txt holds made-up days as the server sends
// them, and what Today Timer says is on at a moment (made by its lib/day.ts). Plus the odd lines a board may meet.
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include "todayplan.h"

static int failed = 0, checks = 0;
#define CHECK(ok) (checks++, (ok) ? (void)0 : (failed++, (void)printf("FAILED line %d: %s\n", __LINE__, #ok)))

static bool same(double got, const std::string &want, double within) {
  if (want == "-") return std::isnan(got);
  return !std::isnan(got) && fabs(got - atof(want.c_str())) <= within;
}

static void days() {
  std::ifstream file("days.txt");
  std::string line, text;
  double minute = 0, at = 0;
  int cases = 0;
  static dayplan::Day d;
  while (std::getline(file, line)) {
    if (line.empty() || line[0] == '#') continue;
    if (line.rfind("case ", 0) == 0) {
      std::istringstream(line.substr(5)) >> minute >> at;
      text.clear();
    } else if (line.rfind("= ", 0) == 0) {
      cases++;
      int state, block, next, running, variance;
      std::string seconds, until, starts, nextAt;
      std::istringstream(line.substr(2)) >> state >> block >> next >> seconds >> running >> until >> starts >> nextAt >> variance;
      static const int STATES[] = {dayplan::NO_PLAN, dayplan::EMPTY, dayplan::COMPLETE, dayplan::ON};
      bool parsed = dayplan::parse(text.c_str(), d);
      dayplan::Now now = dayplan::glance(d, "2026-12-27", minute, at);
      bool on = STATES[state] == dayplan::ON;
      bool ok = parsed && now.state == STATES[state];
      if (on) ok = ok && now.block == block && now.next == next && same(now.seconds, seconds, 1) && now.running == (running == 1) &&
                   same(now.until, until, .02) && same(now.startsAt, starts, .02) && same(now.nextAt, nextAt, .02);
      ok = ok && now.variance == variance;
      checks++;
      if (!ok) {
        failed++;
        printf("FAILED at minute %.3f: got %d %d %d %.1f %d %.2f %.2f %.2f %d, want %s\n%s", minute, now.state, now.block, now.next, now.seconds,
               now.running, now.until, now.startsAt, now.nextAt, now.variance, line.c_str(), text.c_str());
      }
    } else text += line + "\n";
  }
  CHECK(cases >= 200);
}

static void oddLines() {
  static dayplan::Day d;
  CHECK(!dayplan::parse("", d));
  CHECK(!dayplan::parse("<html>Sign in to this WiFi</html>", d));
  CHECK(!dayplan::parse("today 2\nat 5\ndate 2026-12-27\n", d));  // a later format
  CHECK(d.n == 0);
  CHECK(!dayplan::parse("today 1\ndate 2026-12-27\n", d));         // cut short
  CHECK(dayplan::parse("today 1\r\nat 5\r\ndate 2026-12-27\r\nlive 1\r\nlater thing\r\nb 600 660 660 60 df aabbcc id-1 Two words\r\n", d));
  CHECK(d.n == 1 && d.live && d.b[0].done && d.b[0].fixed && !strcmp(d.b[0].name, "Two words") && !strcmp(d.at, "5"));
  CHECK(dayplan::parse("today 1\nat 5\ndate 2026-12-27\nlive 1\nb 600 660 - 60 - aabbcc id-1 No baseline\nb 1 2\n", d));
  CHECK(d.n == 1 && std::isnan(d.b[0].expected));
  std::string many = "today 1\nat 5\ndate 2026-12-27\nlive 1\n";
  for (int i = 0; i < 80; i++) many += "b " + std::to_string(i) + " " + std::to_string(i + 1) + " - 1 - aabbcc x" + std::to_string(i) + " n\n";
  CHECK(dayplan::parse(many.c_str(), d) && d.n == dayplan::MAX_BLOCKS);
  // A name longer than its room is cut at a whole letter ("é" is two bytes).
  std::string accents = "today 1\nat 5\ndate 2026-12-27\nlive 1\nb 1 2 - 1 - aabbcc x a";
  for (int i = 0; i < 60; i++) accents += "é";
  CHECK(dayplan::parse(accents.c_str(), d) && strlen(d.b[0].name) == 63 && (unsigned char)d.b[0].name[62] == 0xA9);
  CHECK(dayplan::parse("today 1\nat 5\ndate 2026-12-27\nlive 1\nb 1 2 - 1 - aabbcc x aé", d) && !strcmp(d.b[0].name, "aé"));
}

static void words() {
  char s[24];
  auto clock = [&](double m, bool c12) { dayplan::clockText(s, sizeof s, m, c12); return std::string(s); };
  CHECK(clock(0, true) == "12:00 AM");
  CHECK(clock(690, true) == "11:30 AM");
  CHECK(clock(720.99, true) == "12:00 PM");
  CHECK(clock(1440, true) == "12:00 AM");
  CHECK(clock(545, false) == "09:05");
  CHECK(dayplan::minutesOf(20) == 1);  // never 0 while it's on
  CHECK(dayplan::minutesOf(89) == 1 && dayplan::minutesOf(90) == 2 && dayplan::minutesOf(-300) == 5);
}

int main() {
  days();
  oddLines();
  words();
  printf("today: %d checks, %d failed\n", checks, failed);
  return failed ? 1 : 0;
}
