// Fork: the Habits app. A few daily habits, each with the last seven days as
// circles: tap one to tick it (or untick it), today on the right. The number
// after the circles is the streak: days in a row up to today (or yesterday,
// while today isn't ticked yet).
//
// Kept in LittleFS, /habits.txt: one habit a line, its name, a tab, then the
// days it was done (localDate: 20261201), comma separated, newest first.
//
//   tap a circle                    tick or untick that day
//   tap a name                      "tap again to delete"; a second tap deletes it
//   tap "+ Add a habit"             the keyboard: type its name, Done
//   OK                              tick today for the first habit not done yet
//   UP / DOWN, sideways swipes      the next app, as everywhere

#include <LittleFS.h>
#include "habits.h"

static const int HABITS_MAX = 6;
static const int HABIT_DAYS_KEPT = 400;
static const char *const HABITS_FILE = "/habits.txt";

static std::vector<Habit> habits;
static bool habitsLoaded;
// habitsTyping and habitDeleteArmed are with the other apps' screens in sticky-os.ino.

// Day k before today (0: today), as localDate(); at noon so a DST change can't skip one.
static long habitDay(int k) {
  time_t t = time(nullptr);
  struct tm tm = *localtime(&t);
  tm.tm_hour = 12, tm.tm_min = 0, tm.tm_sec = 0;
  tm.tm_mday -= k;
  return localDate(mktime(&tm));
}

static bool habitDone(const Habit &h, long day) {
  for (long d : h.done)
    if (d == day) return true;
  return false;
}

static int habitStreak(const Habit &h) {
  int k = habitDone(h, habitDay(0)) ? 0 : 1, n = 0;
  while (k + n < HABIT_DAYS_KEPT && habitDone(h, habitDay(k + n))) n++;
  return n;
}

static void habitsLoad() {
  if (habitsLoaded) return;
  habitsLoaded = true;
  habits.clear();
  File f = LittleFS.open(HABITS_FILE, "r");
  if (!f) return;
  while (f.available() && (int)habits.size() < HABITS_MAX) {
    String line = f.readStringUntil('\n');
    int tab = line.indexOf('\t');
    if (tab <= 0) continue;
    Habit h;
    h.name = line.substring(0, tab);
    String days = line.substring(tab + 1);
    int from = 0;
    while (from < (int)days.length()) {
      int comma = days.indexOf(',', from);
      if (comma < 0) comma = days.length();
      long d = days.substring(from, comma).toInt();
      if (d > 20000000) h.done.push_back(d);
      from = comma + 1;
    }
    habits.push_back(h);
  }
  f.close();
  Serial.printf("habits: %d loaded\n", (int)habits.size());
}

static void habitsSave() {
  File f = LittleFS.open(HABITS_FILE, "w");
  if (!f) return (void)Serial.println("habits: can't write /habits.txt");
  for (auto &h : habits) {
    f.print(h.name);
    f.print('\t');
    for (size_t i = 0; i < h.done.size() && i < (size_t)HABIT_DAYS_KEPT; i++) {
      if (i) f.print(',');
      f.print(h.done[i]);
    }
    f.print('\n');
  }
  f.close();
}

static void habitToggle(int i, long day) {
  Habit &h = habits[i];
  for (size_t k = 0; k < h.done.size(); k++)
    if (h.done[k] == day) {
      h.done.erase(h.done.begin() + k);
      habitsSave();
      return;
    }
  h.done.push_back(day);
  std::sort(h.done.begin(), h.done.end(), [](long a, long b) { return a > b; });
  habitsSave();
}

static HabitsLayout habitsLayout() {
  HabitsLayout L;
  L.top = BODY_Y + 58;
  L.rowH = TALL ? 78 : 56;
  L.r = TALL ? 17 : 18;
  L.step = TALL ? 44 : 50;
  int streakW = 56;
  L.circlesX = W - 16 - streakW - 7 * L.step + L.step / 2;
  L.nameW = L.circlesX - L.step / 2 - 28;
  return L;
}

static void drawHabits() {
  habitsLoad();
  if (habitsTyping) return keyboardDraw(noteKb, BODY_Y + 4);
  HabitsLayout L = habitsLayout();
  bool known = timeKnown();
  // The heading: the days' initials, today's underlined.
  text(20, BODY_Y + 34, &FreeSansBold12pt7b, T(S_APP_HABITS));
  for (int c = 0; c < 7; c++) {
    int k = 6 - c, cx = L.circlesX + c * L.step;
    time_t t = time(nullptr) - k * 86400L;
    int wday = localtime(&t)->tm_wday;
    String initial = known ? TItem(S_DAYS_INITIAL, wday) : String("");
    textCentre(cx, BODY_Y + 34, &FreeSans12pt7b, initial.c_str());
    if (!k) canvas->fillRect(cx - 9, BODY_Y + 40, 18, 2, INK);
  }
  canvas->fillRect(16, BODY_Y + 46, W - 32, 2, INK);

  if (!known) return (void)textCentre(W / 2, H / 2 + 20, &FreeSansBold12pt7b, T(S_HABITS_NO_TIME));
  for (int i = 0; i < (int)habits.size(); i++) {
    const Habit &h = habits[i];
    int y = L.top + i * L.rowH, cy = y + L.rowH / 2;
    const GFXfont *nf = &FreeSans12pt7b;
    String name = habitDeleteArmed == i ? String(T(S_HABITS_DELETE)) : h.name;
    if (habitDeleteArmed == i) nf = &FreeSansBold12pt7b;
    text(20, cy + 8, nf, fitted(nf, name, L.nameW).c_str());
    for (int c = 0; c < 7; c++) {
      int cx = L.circlesX + c * L.step;
      if (habitDone(h, habitDay(6 - c))) canvas->fillCircle(cx, cy, L.r, INK);
      else {
        canvas->drawCircle(cx, cy, L.r, INK);
        canvas->drawCircle(cx, cy, L.r - 1, INK);
        if (c == 6) canvas->drawCircle(cx, cy, L.r - 2, INK);  // today, a little bolder
      }
    }
    int streak = habitStreak(h);
    char s[12];
    snprintf(s, sizeof s, "%d", streak);
    textRight(W - 16, cy + 8, streak ? &FreeSansBold12pt7b : &FreeSans12pt7b, s);
    if (i + 1 < (int)habits.size()) canvas->drawFastHLine(20, y + L.rowH, W - 40, INK);
  }
  int y = L.top + habits.size() * L.rowH;
  if ((int)habits.size() < HABITS_MAX && y + 40 < H) text(20, y + 36, &FreeSansBold12pt7b, T(S_HABITS_ADD));
  if (habits.empty()) {
    std::vector<String> lines = wrapped(&FreeSans12pt7b, T(S_HABITS_EMPTY), W - 40);
    for (size_t k = 0; k < lines.size() && k < 3; k++) text(20, y + 84 + 28 * k, &FreeSans12pt7b, lines[k].c_str());
  }
}

static void habitsTap(int x, int y) {
  habitsLoad();
  if (habitsTyping) {
    int r = keyboardTap(noteKb, x, y);
    if (r == KB_CHANGED) return redrawSoon();
    if (r == KB_CANCEL) {
      habitsTyping = false;
      return render(false);
    }
    if (r != KB_DONE) return;
    String name = noteKb.text;
    name.trim();
    name.replace("\t", " ");
    name.replace("\n", " ");
    habitsTyping = false;
    if (name.length() && (int)habits.size() < HABITS_MAX) {
      habits.push_back({name, {}});
      habitsSave();
      Serial.printf("habits: added %s\n", name.c_str());
    }
    return render(false);
  }
  if (!timeKnown()) return;
  HabitsLayout L = habitsLayout();
  int i = (y - L.top) / L.rowH;
  if (y < L.top) return;
  if (i == (int)habits.size() && i < HABITS_MAX) {
    habitDeleteArmed = -1;
    keyboardBegin(noteKb, "", T(S_HABITS_NEW), T(S_HABITS_NEW_HINT), 32);
    habitsTyping = true;
    return render(false);
  }
  if (i < 0 || i >= (int)habits.size()) return;
  if (x < L.circlesX - L.step / 2) {  // the name: delete, after a second tap
    if (habitDeleteArmed == i) {
      Serial.printf("habits: deleted %s\n", habits[i].name.c_str());
      habits.erase(habits.begin() + i);
      habitsSave();
      habitDeleteArmed = -1;
    } else habitDeleteArmed = i;
    return render(false);
  }
  habitDeleteArmed = -1;
  int c = (x - (L.circlesX - L.step / 2)) / L.step;
  if (c < 0 || c > 6) return;
  habitToggle(i, habitDay(6 - c));
  beep(2600, 30);
  render(false);
}

static void habitsOk() {
  habitsLoad();
  if (habitsTyping || !timeKnown()) return render(false);
  long today = habitDay(0);
  for (int i = 0; i < (int)habits.size(); i++)
    if (!habitDone(habits[i], today)) {
      habitToggle(i, today);
      break;
    }
  render(false);
}

// How many habits aren't done today: the home screen's badge.
static int habitsLeftToday() {
  habitsLoad();
  if (!timeKnown()) return 0;
  long today = habitDay(0);
  int n = 0;
  for (auto &h : habits) n += !habitDone(h, today);
  return n;
}

// The icon: a tick inside a circle, and a row of dots under it.
static void habitsIcon(int cx, int cy, int s, int t) {
  int r = s * 32 / 100;
  ring(cx, cy - s * 10 / 100, r, t);
  thickLine(cx - r / 2, cy - s * 10 / 100, cx - r / 8, cy - s * 10 / 100 + r * 4 / 10, t);
  thickLine(cx - r / 8, cy - s * 10 / 100 + r * 4 / 10, cx + r / 2, cy - s * 10 / 100 - r * 4 / 10, t);
  for (int k = 0; k < 5; k++) canvas->fillCircle(cx - s * 36 / 100 + k * s * 18 / 100, cy + s * 40 / 100, max(2, t - 1), INK);
}
