// Fork: About > What's new, the notes of this version's release and of the
// ones before it. relnotes.h is written by the build (upload.sh, from the
// version tags: firmware/tools/relnotes.py) and isn't in the repository; a
// build without it, or from a copy with no tags, has no What's new row.
#if __has_include("relnotes.h")
#include "relnotes.h"  // RELNOTES: a line each, "=v1.20.0, Dec 28, 2026", "!the headline" or "-a change"
#else
static const char RELNOTES[] = "";
#endif

static bool relnotesHave() { return RELNOTES[0]; }

// A ROW_NOTE: its headline (title, bold) or a change (summary, after a dot).
static const int RELNOTE_LINE = 28, RELNOTE_DOT = 20;

static std::vector<String> relnoteLines(const ListRow &r) {
  bool head = r.title.length();
  return wrapped(head ? &FreeSansBold12pt7b : &FreeSans12pt7b, head ? r.title : r.summary, W - 2 * LIST_LEFT - (head ? 0 : RELNOTE_DOT));
}

static int relnoteHeight(const ListRow &r) { return relnoteLines(r).size() * RELNOTE_LINE + 8; }

static void relnoteDraw(const ListRow &r, int y) {
  bool head = r.title.length();
  if (!head) canvas->fillCircle(LIST_LEFT + 6, y + 16, 3, INK);
  for (const String &l : relnoteLines(r)) {
    text(LIST_LEFT + (head ? 0 : RELNOTE_DOT), y + 24, head ? &FreeSansBold12pt7b : &FreeSans12pt7b, l.c_str());
    y += RELNOTE_LINE;
  }
}

static void relnoteRows(std::vector<ListRow> &rows) {
  rows.push_back({ROW_BACK, -1, -1, T(S_ABOUT_NEW), "", false});
  for (const char *p = RELNOTES; *p;) {
    const char *end = strchr(p, '\n');
    if (!end) end = p + strlen(p);
    String line;
    line.concat(p + 1, end - p - 1);
    line = textFold(line);  // the letters the fonts have
    if (*p == '=') rows.push_back({ROW_HEADER, -1, -1, line, "", false});
    else if (*p == '!') rows.push_back({ROW_NOTE, -1, -1, line, "", false});
    else rows.push_back({ROW_NOTE, -1, -1, "", line, false});
    p = *end ? end + 1 : end;
  }
}
