// Host test for the fork's feature requests to GitHub issues (firmware/sticky-os/featreq.cpp).
#include <stdio.h>
#include <string.h>

#include "../../sticky-os/featreq.h"

static int checks, failed;
#define CHECK(cond)                                                     \
  do {                                                                  \
    checks++;                                                           \
    if (!(cond)) failed++, printf("FAILED line %d: %s\n", __LINE__, #cond); \
  } while (0)

int main() {
  // Keys: the same note gives the same key; another time or other words don't.
  CHECK(featreqKey(1794500000, "A dark mode") == featreqKey(1794500000, "A dark mode"));
  CHECK(featreqKey(1794500000, "A dark mode") != featreqKey(1794500001, "A dark mode"));
  CHECK(featreqKey(1794500000, "A dark mode") != featreqKey(1794500000, "A dark mode!"));
  CHECK(featreqKey(0, "") != 0);

  // Titles.
  CHECK(featreqTitle("A dark mode") == "A dark mode");
  CHECK(featreqTitle("  Dark mode \nwith a timer") == "Dark mode");
  CHECK(featreqTitle("") == "Feature request");
  CHECK(featreqTitle(" \n second line") == "Feature request");
  std::string longText = "Let the timer app show a big countdown ring that fills while it runs and flashes when done";
  std::string t = featreqTitle(longText);
  CHECK(t.size() <= 72);
  CHECK(t.compare(t.size() - 3, 3, "...") == 0);
  CHECK(t == "Let the timer app show a big countdown ring that fills while it runs...");
  std::string accents(80, 'x');
  accents.replace(66, 2, "\xc3\xa9");  // an é straddling the cut
  std::string ta = featreqTitle(accents);
  CHECK(ta.size() <= 72);
  CHECK(((unsigned char)ta[ta.size() - 4] & 0xC0) != 0xC0);  // no half character before "..."

  // Bodies.
  std::string b = featreqBody("A dark mode\n", "", {}, "v1.18.1", "2026-12-11 15:50");
  CHECK(b == "A dark mode\n\n---\nSent from a Feature request note on the board (Sticky OS v1.18.1), noted 2026-12-11 15:50.\n");
  std::string bs = featreqBody("Notes app", "Ideas", {"Sort by kind", " Export "}, "", "");
  CHECK(bs.find("subnote of the note \"Ideas\"") != std::string::npos);
  CHECK(bs.find("- Sort by kind\n- Export\n") != std::string::npos);
  CHECK(bs.find("Sticky OS") == std::string::npos);

  // The request: escaped, labelled.
  std::string j = featreqRequestJson("Say \"hi\"", "a\\b\nc\td\x01");
  CHECK(j == "{\"title\":\"Say \\\"hi\\\"\",\"body\":\"a\\\\b\\nc\\td\\u0001\",\"labels\":[\"feature-request\"]}");

  // GitHub's answer: the issue's own number, not a nested one.
  CHECK(featreqIssueNumber("{\"url\":\"x\",\"user\":{\"number\":5},\"number\":31,\"milestone\":{\"number\":2}}") == 31);
  CHECK(featreqIssueNumber("{\"title\":\"\\\"number\\\": 9\",\"number\" : 12}") == 12);
  CHECK(featreqIssueNumber("{\"message\":\"Bad credentials\"}") == 0);
  CHECK(featreqIssueNumber("") == 0);

  // Repositories.
  CHECK(featreqRepoOk("ppgoesbig/sticky-os"));
  CHECK(featreqRepoOk("a.b/c_d"));
  CHECK(!featreqRepoOk("sticky-os"));
  CHECK(!featreqRepoOk("a/b/c"));
  CHECK(!featreqRepoOk("/b"));
  CHECK(!featreqRepoOk("a/"));
  CHECK(!featreqRepoOk("a/.."));
  CHECK(!featreqRepoOk("a/b?x=1"));
  CHECK(!featreqRepoOk("evil.com#a/b"));

  // Waits.
  CHECK(featreqRetryMs(1, -1) == 60000);
  CHECK(featreqRetryMs(2, 500) == 120000);
  CHECK(featreqRetryMs(7, 0) == 3600000);
  CHECK(featreqRetryMs(30, 0) == 3600000);
  CHECK(featreqRetryMs(1, 401) == 3600000);
  CHECK(featreqRetryMs(1, 404) == 3600000);

  printf("featreq: %d checks, %d failed\n", checks, failed);
  return failed ? 1 : 0;
}
