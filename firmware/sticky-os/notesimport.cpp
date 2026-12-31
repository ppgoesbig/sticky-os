// Fork: reading a notes backup or a pasted list (see notesimport.h).
#include "notesimport.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static const char KINDS[] = "TSNMFQ";
static const size_t MAX_LINES = 400, MAX_TEXT = 600;

// Days since 1970-01-01 of a date (Howard Hinnant's days_from_civil).
static long daysOf(int y, int m, int d) {
  y -= m <= 2;
  long era = (y >= 0 ? y : y - 399) / 400;
  long yoe = y - era * 400;
  long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

static std::string trimmed(const std::string &s) {
  size_t a = 0, b = s.size();
  while (a < b && isspace((unsigned char)s[a])) a++;
  while (b > a && isspace((unsigned char)s[b - 1])) b--;
  return s.substr(a, b - a);
}

static std::string lower(std::string s) {
  for (char &c : s) c = tolower((unsigned char)c);
  return s;
}

// "T0 @1794500000 text" or "T0 @1794500000:12:0 text": a line as the flash keeps it.
static bool backupLine(const std::string &line, ImportedNote &n, unsigned &id, unsigned &parent) {
  if (line.size() < 5 || !strchr(KINDS, line[0]) || !line[0] || (line[1] != '0' && line[1] != '1') || line[2] != ' ' || line[3] != '@' ||
      !isdigit((unsigned char)line[4]))
    return false;
  const char *p = line.c_str() + 4;
  char *after = nullptr;
  unsigned long added = strtoul(p, &after, 10);
  id = parent = 0;
  if (*after == ':') {
    id = strtoul(after + 1, &after, 10);
    if (*after != ':') return false;
    parent = strtoul(after + 1, &after, 10);
  }
  if (*after && *after != ' ') return false;
  n.kind = strchr(KINDS, line[0]) - KINDS;
  n.done = line[1] == '1' && n.kind <= 1;
  n.added = (uint32_t)added;
  std::string words = *after ? after + 1 : "";
  size_t tab = words.find('\t');
  if (tab != std::string::npos) n.said = trimmed(words.substr(tab + 1)), words.resize(tab);
  n.text = trimmed(words);
  return true;
}

// A heading's kind: "# Tasks", "## Shopping list", "# Measurements"...; -1: some other heading.
static int headingKind(const std::string &words) {
  std::string w = lower(words);
  if (w.find("shop") != std::string::npos || w.find("groceries") != std::string::npos || w.find("to buy") != std::string::npos) return 1;
  if (w.find("task") != std::string::npos || w.find("to do") != std::string::npos || w.find("todo") != std::string::npos ||
      w.find("to-do") != std::string::npos)
    return 0;
  if (w.find("measure") != std::string::npos || w.find("sizes") != std::string::npos) return 3;
  if (w.find("feature") != std::string::npos || w.find("ideas") != std::string::npos) return 4;
  if (w.find("question") != std::string::npos || w.find("research") != std::string::npos) return 5;
  return -1;
}

std::vector<ImportedNote> notesImportParse(const char *text) {
  std::vector<ImportedNote> out;
  if (!text) return out;
  if (!strncmp(text, "\xEF\xBB\xBF", 3)) text += 3;  // a BOM, from some editors

  std::vector<unsigned> ids, parents;  // a backup line's own id and its note's (0: none)
  int heading = 2;                     // what a list's lines are, by the heading over them: notes at first
  int lastTop = -1;                    // the list's last item on the list itself, for the indented lines under it
  size_t lines = 0;
  for (const char *at = text; *at && lines < MAX_LINES; lines++) {
    const char *end = strchr(at, '\n');
    std::string line(at, end ? end - at : strlen(at));
    at = end ? end + 1 : at + line.size();
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
    if (line.empty()) continue;

    ImportedNote n;
    unsigned id = 0, parent = 0;
    if (backupLine(line, n, id, parent)) {
      if (n.text.empty()) continue;
      if (n.text.size() > MAX_TEXT) n.text.resize(MAX_TEXT);
      if (n.said.size() > MAX_TEXT) n.said.resize(MAX_TEXT);
      out.push_back(n), ids.push_back(id), parents.push_back(parent);
      if (!parent) lastTop = out.size() - 1;
      continue;
    }

    // A list's line: how far in, then any bullet, tick box and date.
    int indent = 0;
    size_t i = 0;
    for (; i < line.size() && (line[i] == ' ' || line[i] == '\t'); i++) indent += line[i] == '\t' ? 4 : 1;
    std::string rest = line.substr(i);
    if (rest[0] == '#') {
      size_t h = rest.find_first_not_of('#');
      int k = headingKind(h == std::string::npos ? "" : rest.substr(h));
      heading = k < 0 ? 2 : k;
      lastTop = -1;
      continue;
    }
    if (lower(rest) == "nothing yet.") continue;  // the notes.md download of an empty list
    if (rest.size() >= 2 && strchr("-*+", rest[0]) && rest[1] == ' ') rest = rest.substr(2);
    else {
      size_t d = 0;
      while (d < rest.size() && d < 3 && isdigit((unsigned char)rest[d])) d++;
      if (d && d + 1 < rest.size() && (rest[d] == '.' || rest[d] == ')') && rest[d + 1] == ' ') rest = rest.substr(d + 2);
    }
    bool box = false, done = false;
    if (rest.size() >= 3 && rest[0] == '[' && rest[2] == ']' && strchr(" xX", rest[1]) && (rest.size() == 3 || rest[3] == ' ')) {
      box = true, done = rest[1] != ' ';
      rest = rest.size() > 3 ? rest.substr(4) : "";
    }
    rest = trimmed(rest);
    // " (2026-12-08)" at the end: the day it was added, as the download writes it.
    int y, m, d;
    char tail;
    std::string probe = " " + rest;
    if (probe.size() >= 13 && probe[probe.size() - 13] == ' ' && sscanf(probe.c_str() + probe.size() - 12, "(%4d-%2d-%2d%c", &y, &m, &d, &tail) == 4 &&
        tail == ')' && y >= 1971 && y < 2100 && m >= 1 && m <= 12 && d >= 1 && d <= 31) {
      n.added = (uint32_t)(daysOf(y, m, d) * 86400L + 12 * 3600);
      rest = trimmed(probe.substr(0, probe.size() - 13));
    }
    if (rest.empty()) continue;
    if (rest.size() > MAX_TEXT) rest.resize(MAX_TEXT);
    n.text = rest;
    bool sub = indent >= 2 && lastTop >= 0;
    int ticked = heading == 1 ? 1 : 0;  // a tick box: shopping under a shopping heading, else a task
    if (sub) n.kind = box ? ticked : (heading <= 1 ? 2 : heading);
    else n.kind = box ? ticked : heading;
    n.done = done && n.kind <= 1;
    n.parent = sub ? lastTop : -1;
    out.push_back(n), ids.push_back(0), parents.push_back(0);
    if (!sub) lastTop = out.size() - 1;
  }

  // A backup's subnotes: under the note with their parent's id; one whose note
  // isn't there goes on the list itself, so nothing is lost.
  for (size_t r = 0; r < out.size(); r++) {
    if (!parents[r]) continue;
    out[r].parent = -1;
    for (size_t p = 0; p < out.size(); p++)
      if (p != r && ids[p] == parents[r] && !parents[p]) out[r].parent = p;
  }
  // Every note before its subnotes (a backup can list a subnote first).
  std::vector<ImportedNote> sorted;
  std::vector<int> moved(out.size(), -1);
  for (size_t r = 0; r < out.size(); r++)
    if (out[r].parent < 0) moved[r] = sorted.size(), sorted.push_back(out[r]);
  for (size_t r = 0; r < out.size(); r++)
    if (out[r].parent >= 0) {
      ImportedNote n = out[r];
      n.parent = moved[n.parent];
      moved[r] = sorted.size(), sorted.push_back(n);
    }
  return sorted;
}
