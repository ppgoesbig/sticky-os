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

// A ROW_FOLD is a release: its version and date (title) and headline (summary),
// to tap open or shut (on: open). A ROW_NOTE is a change, after a dot.
static const int RELNOTE_LINE = 28, RELNOTE_DOT = 20;

static std::vector<String> relnoteLines(const ListRow &r) {
  return wrapped(&FreeSans12pt7b, r.summary, W - 2 * LIST_LEFT - (r.kind == ROW_FOLD ? 40 : RELNOTE_DOT));
}

static int relnoteHeight(const ListRow &r) { return relnoteLines(r).size() * RELNOTE_LINE + (r.kind == ROW_FOLD ? 50 : 8); }

static void relnoteDraw(const ListRow &r, int y) {
  int x = LIST_LEFT;
  if (r.kind == ROW_FOLD) {
    int cx = W - 38, cy = y + relnoteHeight(r) / 2, d = r.on ? -5 : 5;  // open: up; shut: down
    thickLine(cx - 9, cy - d, cx, cy + d, 3);
    thickLine(cx, cy + d, cx + 9, cy - d, 3);
    text(x, y + 30, &FreeSansBold12pt7b, r.title.c_str());
    if (!r.on) canvas->drawFastHLine(x, y + relnoteHeight(r) - 1, W - 2 * LIST_LEFT, INK);
    y += 34;
  } else {
    canvas->fillCircle(x + 6, y + 16, 3, INK);
    x += RELNOTE_DOT;
  }
  for (const String &l : relnoteLines(r)) {
    text(x, y + 24, &FreeSans12pt7b, l.c_str());
    y += RELNOTE_LINE;
  }
}

static void relnoteRows(std::vector<ListRow> &rows) {
  rows.push_back({ROW_BACK, -1, -1, T(S_ABOUT_NEW), "", false});
  int release = -1;
  for (const char *p = RELNOTES; *p;) {
    const char *end = strchr(p, '\n');
    if (!end) end = p + strlen(p);
    if (*p == '=') release++;
    if (*p != '-' || release == relnoteOpen) {  // a shut release's changes stay out
      String line;
      line.concat(p + 1, end - p - 1);
      line = textFold(line);  // the letters the fonts have
      if (*p == '=') rows.push_back({ROW_FOLD, release, -1, line, "", release == relnoteOpen});
      else if (*p == '!') rows.back().summary = line;
      else rows.push_back({ROW_NOTE, -1, -1, "", line, false});
    }
    p = *end ? end + 1 : end;
  }
}

// A release tapped: open (the one that was open shuts) or shut, on the page where it now is.
static void relnoteTap(int id) {
  relnoteOpen = relnoteOpen == id ? -1 : id;
  std::vector<ListRow> rows;
  relnoteRows(rows);
  auto pages = listPages(rows);
  for (int i = 0; i < (int)rows.size(); i++)
    if (rows[i].kind == ROW_FOLD && rows[i].id == id)
      for (int p = 0; p < (int)pages.size(); p++)
        if (pages[p] <= i) listPage = p;
}
