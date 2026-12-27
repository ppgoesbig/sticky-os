// Fork: Today Timer's screens server, for the Today app (todayapp.ino).
//
// Today Timer plans a day in blocks on a Mac or a phone; its screens server (screens-worker/ there) shows that day to
// screens that only look. A board gets in by showing a code: typed into Today Timer, it brings back a token of the
// board's own, kept in today.token. The server: today.url, or by default today.<this fork's owner>.workers.dev.
#pragma once
#include <Arduino.h>
#include "todayplan.h"

enum TodayAnswer { TODAY_FAILED, TODAY_SAME, TODAY_NEW, TODAY_UNLINKED, TODAY_LATE };

struct TodayLink {
  char code[8];     // the letters to type in; "" for none
  char secret[36];  // asks whether they were
  uint32_t until;   // millis() when the code stops working
};

bool todayLinked();
// The day, when it changed since `since` (Day::at, or ""): TODAY_NEW, else TODAY_SAME.
TodayAnswer todayFetch(const char *since, dayplan::Day &out, String &error);
// Marks the block on now as done, and brings back the day after it. TODAY_LATE: it isn't on any more.
TodayAnswer todayDone(const char *id, const char *date, double minute, dayplan::Day &out, String &error);
bool todayLinkStart(TodayLink &link, String &error);
// TODAY_SAME: not typed in yet. TODAY_NEW: linked, and the token saved. TODAY_UNLINKED: the code is over.
TodayAnswer todayLinkCheck(const TodayLink &link, String &error);
bool todayForget();  // the server doesn't know this board any more
