// Fork: what the AI made of a note, checked against what was said. It is told
// when the note was said (so "tomorrow" becomes a day), and at times writes
// that date at the end of a title nobody said it in; and a bug report could
// come back as a task. Tested on a computer: firmware/test/notetitle.
#pragma once
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <string>

namespace notetitle {

static inline std::string lower(std::string s) {
  for (char &c : s) c = tolower((unsigned char)c);
  return s;
}

// A whole word (or words) somewhere in `s`; both in lower case.
static inline bool hasWord(const std::string &s, const char *word) {
  size_t n = strlen(word);
  for (size_t at = s.find(word); at != std::string::npos; at = s.find(word, at + 1))
    if ((!at || !isalnum((unsigned char)s[at - 1])) && (at + n == s.size() || !isalnum((unsigned char)s[at + n]))) return true;
  return false;
}

// Is `w` a name (English, "Dec" or "December") of number `n` in `names`?
static inline bool named(const std::string &w, const char *full) { return w == full || (w.size() >= 3 && w.size() <= 4 && !strncmp(w.c_str(), full, w.size())); }

// `title` without the date it was said at its end ("... Wed 30 Dec 2026 9:27 AM"),
// when the AI put it there: it is the very day it was said, with the year, and
// what was `heard` names neither that year nor today. Any other date stays.
// mon 0..11, wday 0..6 from Sunday, as struct tm.
static inline std::string unstamped(const std::string &title, const std::string &heard, int year, int mon, int day, int wday) {
  static const char *const MONTHS[] = {"january", "february", "march", "april", "may", "june", "july",
                                       "august", "september", "october", "november", "december"};
  static const char *const DAYS[] = {"sunday", "monday", "tuesday", "wednesday", "thursday", "friday", "saturday"};
  if (mon < 0 || mon > 11 || wday < 0 || wday > 6) return title;
  const std::string said = lower(heard), y = std::to_string(year);
  if (hasWord(said, y.c_str())) return title;
  for (const char *now : {"today", "tonight", "this morning", "this afternoon", "this evening"})
    if (hasWord(said, now)) return title;

  // The words of the title, and where each starts; the date's are taken off the end.
  std::string words[8];
  size_t starts[8];
  int n = 0;  // counted from the end
  for (size_t end = title.size(); end > 0 && n < 8;) {
    while (end > 0 && strchr(" ,()", title[end - 1])) end--;
    size_t from = end;
    while (from > 0 && !strchr(" ,()", title[from - 1])) from--;
    if (from == end) break;
    words[n] = lower(title.substr(from, end - from)), starts[n++] = from;
    end = from;
  }
  int at = 0;
  auto time = [&](const std::string &w) { return w.size() >= 4 && isdigit((unsigned char)w[0]) && w.find(':') != std::string::npos; };
  if (at < n && (words[at] == "am" || words[at] == "pm")) at++;
  if (at < n && time(words[at])) at++;
  else if (at) return title;
  if (at < n && words[at] == "at") at++;
  size_t cut;
  char iso[16];
  snprintf(iso, sizeof iso, "%04d-%02d-%02d", year, mon + 1, day);
  if (at < n && words[at] == iso) cut = starts[at++];
  else {
    if (at + 2 >= n || words[at] != y) return title;
    const std::string d = std::to_string(day), d0 = (day < 10 ? "0" : "") + d;
    auto isDay = [&](const std::string &w) { return w == d || w == d0; };
    const std::string &a = words[at + 1], &b = words[at + 2];  // "30 Dec" or "Dec 30"
    if (!(named(a, MONTHS[mon]) && isDay(b)) && !(isDay(a) && named(b, MONTHS[mon]))) return title;
    cut = starts[at + 2], at += 3;
  }
  if (at < n && named(words[at], DAYS[wday])) cut = starts[at++];
  if (at < n && words[at] == "on") cut = starts[at];
  while (cut > 0 && strchr(" ,(-:", title[cut - 1])) cut--;
  return cut ? title.substr(0, cut) : title;  // nothing but the date: that is the note
}

// A title that says it is a bug: Notes shows a beetle.
static inline bool isBug(const char *title) { return !strncmp(title, "Bug:", 4); }

// Does it start as a bug report does ("bug fix: ...", "report a bug, ...")?
// `rest`: where what it says starts.
static inline bool saysBug(const std::string &heard, size_t *rest = nullptr) {
  static const char *const STARTS[] = {"new bug report", "add a bug report", "add a bug", "report a bug", "there's a bug", "there is a bug",
                                       "new bug", "bug report", "bug fix", "bugfix", "bug"};
  const std::string s = lower(heard);
  for (const char *start : STARTS) {
    size_t n = strlen(start);
    if (s.compare(0, n, start) || (n < s.size() && isalnum((unsigned char)s[n]))) continue;
    if (!strcmp(start, "bug") && (n >= s.size() || !strchr(":,.-", s[n]))) continue;  // "bug spray" isn't one
    while (n < s.size() && strchr(" :,.-", s[n])) n++;
    if (n >= s.size()) return false;  // no more than the word
    if (rest) *rest = n;
    return true;
  }
  return false;
}

// "Bug: " and the words, with a capital.
static inline std::string bugTitle(std::string words) {
  if (isBug(words.c_str())) return words;
  size_t rest;
  if (saysBug(words, &rest)) words = words.substr(rest);
  if (!words.empty()) words[0] = toupper((unsigned char)words[0]);
  return "Bug: " + words;
}

}  // namespace notetitle
