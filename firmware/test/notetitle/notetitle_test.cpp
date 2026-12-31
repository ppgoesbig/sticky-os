// Host test for the fork's check of the AI's note titles (firmware/sticky-os/notetitle.h).
#include <stdio.h>

#include "../../sticky-os/notetitle.h"
using namespace notetitle;

static int checks, failed;
static void same(int line, const std::string &got, const std::string &want) {
  checks++;
  if (got != want) failed++, printf("FAILED line %d: \"%s\", not \"%s\"\n", line, got.c_str(), want.c_str());
}
#define SAME(got, want) same(__LINE__, got, want)
#define CHECK(cond) same(__LINE__, (cond) ? "yes" : "no", "yes")

// Said on Wednesday 30 December 2026.
static std::string un(const char *title, const char *heard = "the words") { return unstamped(title, heard, 2026, 11, 30, 3); }

int main() {
  // The date it was said, that nobody said.
  SAME(un("Lamp too bright Wed 30 Dec 2026 9:27 AM"), "Lamp too bright");
  SAME(un("More detailed icons Wed 30 Dec 2026"), "More detailed icons");
  SAME(un("More icons, Wednesday, December 30, 2026"), "More icons");
  SAME(un("More icons (30 Dec 2026)"), "More icons");
  SAME(un("More icons - 2026-12-30 09:27"), "More icons");
  SAME(un("More icons on Wed 30 Dec 2026 at 09:27"), "More icons");
  // Dates that were meant.
  SAME(un("Call the vet Thu 31 Dec 2026", "call the vet tomorrow"), "Call the vet Thu 31 Dec 2026");
  SAME(un("Call the vet Wed 30 Dec 2026", "call the vet today"), "Call the vet Wed 30 Dec 2026");
  SAME(un("Lease ends 30 Dec 2026", "the lease ends on december 30 2026"), "Lease ends 30 Dec 2026");
  SAME(un("Call the vet Wed 30 Dec"), "Call the vet Wed 30 Dec");
  SAME(un("Trip in 30 Nov 2026"), "Trip in 30 Nov 2026");
  SAME(un("Meet at 9:27 AM"), "Meet at 9:27 AM");
  SAME(un("Best of 2026"), "Best of 2026");
  SAME(un("Wed 30 Dec 2026"), "Wed 30 Dec 2026");
  SAME(un(""), "");
  SAME(un("Plain"), "Plain");

  // Bugs.
  CHECK(saysBug("Bug fix, the date shows twice"));
  CHECK(saysBug("bug: the date shows twice") && saysBug("There's a bug, it froze"));
  CHECK(!saysBug("Buggy pram for the baby") && !saysBug("Buy bug spray") && !saysBug("Bug spray for the tent") && !saysBug("bug") && !saysBug(""));
  SAME(bugTitle("bug fix, the date shows twice"), "Bug: The date shows twice");
  SAME(bugTitle("date shows twice"), "Bug: Date shows twice");
  SAME(bugTitle("Bug: Date shows twice"), "Bug: Date shows twice");
  CHECK(isBug("Bug: x") && !isBug("Bug spray"));

  printf("notetitle: %d checks, %d failed\n", checks, failed);
  return failed != 0;
}
