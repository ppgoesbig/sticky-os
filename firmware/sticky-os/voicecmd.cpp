// Fork: spoken commands in AI Notes (voicecmd.h).
#include "voicecmd.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

typedef std::vector<std::string> Words;

const char *const VOICE_APPS[] = {"weather", "calendar", "notes", "ask",   "habits", "timer",    "photos", "books", "transit",
                                  "smarthome", "quote",  "recipes", "games", "claude", "settings", "about", "today", "home"};
const int VOICE_APP_COUNT = sizeof VOICE_APPS / sizeof VOICE_APPS[0];

// What people call each app, one or two words, to its canonical name.
static const struct {
  const char *said, *app;
} ALIASES[] = {
    {"weather", "weather"},       {"forecast", "weather"},     {"calendar", "calendar"},   {"agenda", "calendar"},
    {"schedule", "calendar"},     {"notes", "notes"},          {"note", "notes"},          {"to do list", "notes"},
    {"todo list", "notes"},       {"to dos", "notes"},         {"todos", "notes"},         {"tasks", "notes"},
    {"ask", "ask"},               {"assistant", "ask"},        {"chat", "ask"},            {"habits", "habits"},
    {"habit tracker", "habits"},  {"habit", "habits"},         {"timer", "timer"},         {"photos", "photos"},
    {"pictures", "photos"},       {"photo", "photos"},         {"books", "books"},         {"book", "books"},
    {"reader", "books"},          {"library", "books"},        {"articles", "books"},      {"transit", "transit"},
    {"subway", "transit"},        {"trains", "transit"},       {"train", "transit"},       {"buses", "transit"},
    {"bus", "transit"},           {"mta", "transit"},          {"smart home", "smarthome"}, {"home assistant", "smarthome"},
    {"lights", "smarthome"},      {"quote", "quote"},          {"quotes", "quote"},        {"recipes", "recipes"},
    {"recipe", "recipes"},        {"games", "games"},          {"game", "games"},          {"claude", "claude"},
    {"settings", "settings"},     {"setting", "settings"},     {"about", "about"},         {"home", "home"},
    {"home screen", "home"},      {"today", "today"},          {"today timer", "today"},   {"timeline", "today"},
    {"day", "today"},             {"plan", "today"},           {"day plan", "today"},
};

// Lower case, letters and digits only ("let's" is "lets", "5-minute" is "5 minute",
// "1.5" stays one word), split at the rest.
static Words split(const char *text) {
  Words words;
  std::string w;
  for (const char *p = text; *p; p++) {
    unsigned char c = *p;
    if (isalnum(c)) w += (char)tolower(c);
    else if (c == '\'' ) continue;  // "let's", "don't"
    else if (c == '.' && !w.empty() && isdigit((unsigned char)w.back()) && isdigit((unsigned char)p[1])) w += '.';
    else if (!w.empty()) words.push_back(w), w.clear();
  }
  if (!w.empty()) words.push_back(w);
  return words;
}

static bool is(const Words &w, size_t i, const char *word) { return i < w.size() && w[i] == word; }
static bool isAny(const Words &w, size_t i, std::initializer_list<const char *> any) {
  for (const char *a : any)
    if (is(w, i, a)) return true;
  return false;
}

// A number at w[i] ("5", "1.5", "five", "twenty five", "a", "an", "a couple of"),
// in tenths so "1.5" and "one and a half" keep their half. Moves i past it.
static bool number(const Words &w, size_t &i, long &tenths) {
  static const char *const ONES[] = {"zero",    "one",     "two",       "three",    "four",    "five",    "six",
                                     "seven",   "eight",   "nine",      "ten",      "eleven",  "twelve",  "thirteen",
                                     "fourteen", "fifteen", "sixteen",  "seventeen", "eighteen", "nineteen"};
  static const char *const TENS[] = {"twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"};
  if (i >= w.size()) return false;
  const std::string &s = w[i];
  if (isdigit((unsigned char)s[0])) {
    char *end;
    double v = strtod(s.c_str(), &end);
    if (*end || v < 0 || v > 100000) return false;
    tenths = (long)(v * 10 + 0.5), i++;
    return true;
  }
  if (s == "a" || s == "an" || s == "one") {
    tenths = 10, i++;
    if (s == "a" && is(w, i, "couple")) tenths = 20, i += is(w, i + 1, "of") ? 2 : 1;
    return true;
  }
  for (int n = 0; n < 20; n++)
    if (s == ONES[n]) return tenths = n * 10, i++, true;
  for (int n = 0; n < 8; n++)
    if (s == TENS[n]) {
      tenths = (n + 2) * 100, i++;
      for (int o = 1; o < 10; o++)
        if (is(w, i, ONES[o])) {
          tenths += o * 10, i++;
          break;
        }
      return true;
    }
  return false;
}

// A unit word at w[i]: its length in seconds, and i moved past it.
static int unit(const Words &w, size_t &i) {
  if (isAny(w, i, {"hour", "hours", "hr", "hrs", "h"})) return i++, 3600;
  if (isAny(w, i, {"minute", "minutes", "min", "mins", "m"})) return i++, 60;
  if (isAny(w, i, {"second", "seconds", "sec", "secs", "s"})) return i++, 1;
  return 0;
}

// A length from w[i]: "5 minutes", "1 hour 20", "an hour and a half",
// "half an hour", "2 hours and 15 minutes", "90 seconds". A bare number is
// minutes when `bareMinutes` ("timer for 10"). Moves i past it; seconds out.
static bool duration(const Words &w, size_t &i, int &seconds, bool bareMinutes) {
  size_t at = i;
  long total10 = 0;  // tenths of a second
  int lastUnit = 0;
  bool any = false;
  for (;;) {
    size_t j = at;
    if (any && is(w, j, "and")) j++;
    long n10;
    int u;
    if (is(w, j, "half") && isAny(w, j + 1, {"a", "an"})) {  // "half an hour"
      size_t h = j + 2;
      if ((u = unit(w, h))) {
        total10 += 5L * u, lastUnit = u, at = h, any = true;
        continue;
      }
    }
    if (!number(w, j, n10)) break;
    u = unit(w, j);
    if (!u) {
      // "1 hour 20": a bare number after hours is minutes; after minutes, seconds.
      if (lastUnit == 3600) u = 60;
      else if (lastUnit == 60) u = 1;
      else if (!any && bareMinutes) u = 60;
      else break;
    }
    total10 += n10 * u, lastUnit = u, at = j, any = true;
    if (is(w, at, "and") && is(w, at + 1, "a") && is(w, at + 2, "half")) total10 += 5L * u, at += 3;  // "an hour and a half"
  }
  if (!any) return false;
  seconds = (int)((total10 + 5) / 10);
  i = at;
  return true;
}

static bool okLength(int s) { return s > 0 && s <= VOICE_TIMER_MAX_S; }

// Drops polite words around the command: "hey", "ok", "please", "can you"...
static void trim(Words &w) {
  bool cut = true;
  while (cut && !w.empty()) {
    cut = false;
    if (isAny(w, 0, {"hey", "ok", "okay", "please", "so", "um", "uh", "and", "now", "just", "sticky"})) w.erase(w.begin()), cut = true;
    else if (isAny(w, 0, {"can", "could", "would", "will"}) && is(w, 1, "you")) w.erase(w.begin(), w.begin() + 2), cut = true;
    else if (is(w, 0, "i") && isAny(w, 1, {"want", "need"})) w.erase(w.begin(), w.begin() + (is(w, 2, "to") ? 3 : 2)), cut = true;
    else if (is(w, 0, "id") && is(w, 1, "like")) w.erase(w.begin(), w.begin() + (is(w, 2, "to") ? 3 : 2)), cut = true;  // "I'd like to"
    else if (is(w, 0, "go") && is(w, 1, "ahead") && is(w, 2, "and")) w.erase(w.begin(), w.begin() + 3), cut = true;
    else if (is(w, 0, "lets")) w.erase(w.begin()), cut = true;
    if (!w.empty() && isAny(w, w.size() - 1, {"please", "thanks", "now", "thx"})) w.pop_back(), cut = true;
    else if (w.size() >= 2 && is(w, w.size() - 2, "thank") && is(w, w.size() - 1, "you")) w.resize(w.size() - 2), cut = true;
    else if (w.size() >= 2 && is(w, w.size() - 2, "for") && is(w, w.size() - 1, "me")) w.resize(w.size() - 2), cut = true;
  }
}

static bool timerWord(const Words &w, size_t i) { return isAny(w, i, {"timer", "countdown"}); }

static bool parseWords(Words w, VoiceCmd &out) {
  trim(w);
  if (w.empty()) return false;
  size_t n = w.size();

  // Stop: "stop the timer", "cancel my timer", "end focus", "turn off the timer".
  {
    size_t j = 0;
    if (isAny(w, j, {"stop", "cancel", "end", "clear", "kill", "reset", "dismiss", "finish"})) j++;
    else if (is(w, j, "turn") && is(w, j + 1, "off")) j += 2;
    else j = n + 1;
    if (j <= n) {
      if (isAny(w, j, {"the", "my", "this"})) j++;
      if ((timerWord(w, j) || isAny(w, j, {"focus", "pomodoro", "alarm"})) && j + 1 == n) return out.kind = VC_TIMER_STOP, true;
      if (j == n && n == 1 && is(w, 0, "stop")) return false;  // a bare "stop" is too little to go on
    }
  }

  // Add: "add 5 minutes", "add 5 minutes to the timer", "5 more minutes",
  // "another 5 minutes", "extend the timer by 5 minutes".
  {
    size_t j = 0;
    bool add = false;
    if (isAny(w, j, {"add", "plus"})) j++, add = true;
    else if (is(w, j, "extend")) {
      j++;
      if (isAny(w, j, {"the", "my"})) j++;
      if (!timerWord(w, j)) return false;
      j++;
      if (is(w, j, "by")) j++;
      add = true;
    }
    if (isAny(w, j, {"another"})) j++, add = true;
    int s;
    size_t k = j;
    // "5 more minutes": the number, "more", the unit.
    long n10;
    size_t m = k;
    if (number(w, m, n10) && is(w, m, "more")) {
      size_t u0 = m + 1;
      int u = unit(w, u0);
      if (u && u0 == n) return out.kind = VC_TIMER_ADD, out.seconds = (int)((n10 * u + 5) / 10), okLength(out.seconds);
    }
    if (add && duration(w, k, s, false)) {
      if (is(w, k, "more")) k++;
      if (is(w, k, "to") || is(w, k, "on")) {
        k++;
        if (isAny(w, k, {"the", "my"})) k++;
        if (timerWord(w, k)) k++;
        else return false;
      }
      if (k == n) return out.kind = VC_TIMER_ADD, out.seconds = s, okLength(s);
    }
  }

  // Focus: "focus", "start focus", "focus mode", "start a pomodoro".
  {
    size_t j = 0;
    if (isAny(w, j, {"start", "begin", "run", "go", "do"})) j++;
    if (is(w, j, "into") || is(w, j, "to")) j++;
    if (isAny(w, j, {"a", "the", "my"})) j++;
    if (isAny(w, j, {"focus", "pomodoro"})) {
      j++;
      if (isAny(w, j, {"mode", "timer", "session", "cycle", "time"})) j++;
      if (j == n) return out.kind = VC_FOCUS, true;
    }
  }

  // Timer: "5 minute timer", "set a timer for 10 minutes", "timer 1 hour 20",
  // "start a 90 second timer", "a timer for half an hour", "set a 5 minute timer for the pasta".
  {
    size_t j = 0;
    if (isAny(w, j, {"set", "start", "make", "create", "begin", "run", "put", "get"})) {
      j++;
      if (is(w, j, "up") || is(w, j, "on")) j++;
    } else if (is(w, j, "give") && is(w, j + 1, "me")) j += 2;
    if (is(w, j, "me")) j++;
    int s;
    if (isAny(w, j, {"a", "an", "the"}) && !(is(w, j + 1, "half") || is(w, j + 1, "couple"))) {
      // "a 5 minute timer", "a timer for": the article, unless it's the number ("a minute timer"? rare)
      size_t k = j + 1;
      int s2;
      if (timerWord(w, k) || duration(w, k, s2, false)) j++;
    }
    size_t k = j;
    if (duration(w, k, s, false) && timerWord(w, k)) {  // "5 minute timer"
      k++;
      if (k == n || is(w, k, "for")) return out.kind = VC_TIMER, out.seconds = s, okLength(s);  // "for the pasta": a label, not kept
    }
    k = j;
    if (timerWord(w, k)) {  // "timer for 10 minutes", "timer 10"
      k++;
      if (isAny(w, k, {"for", "of", "on", "at", "to"})) k++;
      if (duration(w, k, s, true) && k == n) return out.kind = VC_TIMER, out.seconds = s, okLength(s);
    }
  }

  // Open: "open weather", "show me the calendar", "go to transit", "open the smart home app".
  {
    size_t j = 0;
    if (isAny(w, j, {"open", "show", "launch", "display", "view"})) {
      j++;
      if (is(w, j, "me")) j++;
    } else if ((is(w, j, "go") || is(w, j, "switch")) && is(w, j + 1, "to")) j += 2;
    else if (is(w, j, "take") && is(w, j + 1, "me") && is(w, j + 2, "to")) j += 3;
    else if (is(w, j, "go") && is(w, j + 1, "home") && n == 2) return out.kind = VC_OPEN, strcpy(out.app, "home"), true;
    else return false;
    if (isAny(w, j, {"the", "my"})) j++;
    for (const auto &a : ALIASES) {
      Words said = split(a.said);
      size_t k = j;
      bool match = true;
      for (const std::string &s : said)
        if (!is(w, k++, s.c_str())) match = false;
      if (!match) continue;
      if (isAny(w, k, {"app", "screen", "page"})) k++;
      if (k != n) continue;
      out.kind = VC_OPEN;
      strncpy(out.app, a.app, sizeof out.app - 1);
      return true;
    }
  }
  return false;
}

bool voiceCmdParse(const char *text, VoiceCmd &out) {
  out = VoiceCmd();
  if (!text || strlen(text) > 120) return false;  // a long note is a note
  if (parseWords(split(text), out)) return true;
  out = VoiceCmd();
  return false;
}

bool voiceCmdFromAi(const char *word, const char *rest, VoiceCmd &out) {
  out = VoiceCmd();
  Words w = split(rest);
  if (!strcmp(word, "OPEN")) {
    if (w.size() != 1) return false;
    for (int a = 0; a < VOICE_APP_COUNT; a++)
      if (w[0] == VOICE_APPS[a]) return out.kind = VC_OPEN, strcpy(out.app, VOICE_APPS[a]), true;
    return false;
  }
  if (strcmp(word, "TIMER") || w.empty()) return false;
  if (w[0] == "stop" && w.size() == 1) return out.kind = VC_TIMER_STOP, true;
  if (w[0] == "focus" && w.size() == 1) return out.kind = VC_FOCUS, true;
  size_t i = w[0] == "add" ? 1 : 0;
  if (i + 1 != w.size()) return false;
  char *end;
  long s = strtol(w[i].c_str(), &end, 10);
  if (*end || !okLength((int)s)) return false;
  out.kind = i ? VC_TIMER_ADD : VC_TIMER;
  out.seconds = (int)s;
  return true;
}

bool voiceCmdFromTask(const char *task, const char *heard, VoiceCmd &out) {
  out = VoiceCmd();
  for (const std::string &w : split(heard))  // "add a task to start a 5 minute timer": they do want the task
    if (w == "task" || w == "tasks" || w == "todo" || w == "todos" || w == "list" || w == "note") return false;
  if (voiceCmdParse(task, out) && (out.kind == VC_TIMER || out.kind == VC_TIMER_STOP)) return true;
  out = VoiceCmd();
  return false;
}

int voiceTimerLeft(int seconds, long age) { return age < 0 || age >= seconds ? 0 : seconds - (int)age; }
