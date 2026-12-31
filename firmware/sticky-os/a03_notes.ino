// Part of sticky-os.ino, split out by the fork to keep files readable: The Notes app.
// Arduino joins the sketch's .ino files in name order after sticky-os.ino, so the
// a01_ ... a11_ prefixes keep the original order (and everything declared above).

// ---------------------------------------------------------------- notes and to-dos

// Fork: the filter buttons (chips) take a row over the list.
static const int NOTE_ROW = 52, CHIP_Y = BODY_Y + 8, CHIP_H = 40, NOTE_TOP = CHIP_Y + CHIP_H + 6, MIC_R = 24;
// The strip under the list, line and all, at its least; and clear under its buttons, off the edge of the screen.
static const int NOTE_STRIP = 66, NOTE_LIFT = 14;
static bool notesListening;  // the microphone is on: the button shows filled

// A round button with a microphone drawn in it; filled while listening.
static void micButton(int cx, int cy, bool on) {
  uint16_t fg = on ? PAPER : INK;
  if (on) canvas->fillCircle(cx, cy, MIC_R, INK);
  else {
    canvas->drawCircle(cx, cy, MIC_R, INK);
    canvas->drawCircle(cx, cy, MIC_R - 1, INK);
  }
  micGlyph(cx, cy, fg);
}

// A round button with a keyboard in it: type a note.
static void typeButton(int cx, int cy) {
  canvas->drawCircle(cx, cy, MIC_R, INK);
  canvas->drawCircle(cx, cy, MIC_R - 1, INK);
  keyboardGlyph(cx, cy, INK);
}

#define NOTE_ROWS ((H - NOTE_TOP - NOTE_STRIP) / NOTE_ROW)  // 6 wide, 12 tall
// Is (x, y) on the microphone button, or the keyboard one left of it?
// Generous, so a fingertip finds them.
static int noteStripY() { return NOTE_TOP + NOTE_ROWS * NOTE_ROW + 4; }
static int noteStripMid() { return (noteStripY() + H - NOTE_LIFT) / 2; }  // the middle of its buttons
static bool onMicButton(int x, int y) { return x > W - 2 * MIC_R - 34 && y > noteStripY() - 6; }
static bool onTypeButton(int x, int y) { return x > W - 4 * MIC_R - 66 && x <= W - 2 * MIC_R - 34 && y > noteStripY() - 6; }
// Fork: the Select button, left of the keyboard one (shown when there's something to select).
static bool onSelectButton(int x, int y) {
  return !notesItems().empty() && x > W - 6 * MIC_R - 98 && x <= W - 4 * MIC_R - 66 && y > noteStripY() - 6;
}
static bool notesTyping;  // the keyboard is up for a typed note
// Fork: Select mode. Tapping rows ticks them; the bottom strip then has
// Group, All / None, Delete (tap twice) and Done. Leaving Notes ends it.
static bool notesSelecting;
static int noteMenu = -1;          // fork: the item whose menu is up (held down); -1: none (fork_notemenu.ino)
static bool noteMenuTypes, noteMenuDelete;  // it shows the types; Delete in it was tapped once
static bool notesSelDeleteArmed;  // Delete was tapped once: the next tap on it deletes them

// A round button with a small ticked list in it: Select.
static void selectButton(int cx, int cy) {
  canvas->drawCircle(cx, cy, MIC_R, INK);
  canvas->drawCircle(cx, cy, MIC_R - 1, INK);
  for (int r = 0; r < 3; r++) {
    int y = cy - 9 + r * 9;
    canvas->drawRect(cx - 12, y - 3, 7, 7, INK);
    if (r < 2) canvas->fillRect(cx - 10, y - 1, 3, 3, INK);  // the first two ticked
    canvas->fillRect(cx - 1, y - 1, 13, 3, INK);
  }
}

// Fork: a round pick mark, 28 across, top-left at x, y: filled with a tick when picked.
static void pickMark(int x, int y, bool on) {
  int cx = x + 14, cy = y + 14;
  if (on) {
    canvas->fillCircle(cx, cy, 14, INK);
    for (int k = 0; k < 3; k++) {
      canvas->drawLine(cx - 7, cy + k, cx - 2, cy + 5 + k, PAPER);
      canvas->drawLine(cx - 2, cy + 5 + k, cx + 7, cy - 5 + k, PAPER);
    }
  } else {
    canvas->drawCircle(cx, cy, 14, INK);
    canvas->drawCircle(cx, cy, 13, INK);
  }
}

static void notesSelectEnd() {
  notesSelecting = notesSelDeleteArmed = false;
  notesClearPicks();
}
static int noteRowItem[16];  // which item each row on screen shows, -1: none
static const int VOICE_ITEM = -2;  // fork: -2, -3...: the first, second... stored recording (fork_voiceq.ino)

static int notesFilter = -1;  // fork: the one kind the list shows (NoteKind); -1: every kind

// Fork: where an item sorts: open tasks, shopping still to buy, notes,
// measurements, feature requests (the NoteKind order), then finished tasks
// and bought shopping.
static int noteRank(const NoteItem &it) {
  if (it.task && it.done) return it.kind == NK_SHOP ? NK_KINDS + 1 : NK_KINDS;
  return it.kind < NK_KINDS ? it.kind : NK_NOTE;
}

// The items a list shows, sorted: the subnotes of item `parent`, or with
// parent -1 the list itself: its top level, or with a filter on, every item
// of that kind, subnotes too. The order the full-screen view steps through.
static std::vector<int> notesOrderOf(int parent) {
  std::vector<NoteItem> &items = notesItems();
  std::vector<int> order;
  uint16_t under = parent >= 0 && parent < (int)items.size() ? items[parent].id : 0;
  if (parent >= 0 && !under) return order;  // a note with no subnotes
  for (int i = 0; i < (int)items.size(); i++) {
    const NoteItem &it = items[i];
    if (parent >= 0 ? it.parent == under : notesFilter < 0 ? !it.parent : it.kind == notesFilter) order.push_back(i);
  }
  // Each kind newest first (what one answer added stays as it was said); a note's subnotes in the order they were added.
  std::stable_sort(order.begin(), order.end(), [&items, parent](int a, int b) {
    int ra = noteRank(items[a]), rb = noteRank(items[b]);
    return ra != rb ? ra < rb : parent < 0 && items[a].added > items[b].added;
  });
  return order;
}
static std::vector<int> notesOrder() { return notesOrderOf(-1); }

// Fork: the items an open one steps through: the list it was opened from, or
// its fellow subnotes; itself alone when it's in neither (its type changed).
static std::vector<int> noteSiblings(int item) {
  std::vector<int> order = notesOrder();
  if (std::find(order.begin(), order.end(), item) != order.end()) return order;
  int parent = notesParentOf(item);
  order = parent >= 0 ? notesOrderOf(parent) : std::vector<int>();
  if (std::find(order.begin(), order.end(), item) == order.end()) order.insert(order.begin(), item);
  return order;
}

// Breaks `s` into lines no wider than `width` in `font`, at spaces where it can.
static std::vector<String> wrapped(const GFXfont *font, const String &s, int width) {
  std::vector<String> lines;
  String line;
  int from = 0;
  while (from < (int)s.length()) {
    int space = s.indexOf(' ', from);
    String word = s.substring(from, space < 0 ? s.length() : space);
    from = space < 0 ? s.length() : space + 1;
    String tryLine = line.length() ? line + " " + word : word;
    if (textW(font, tryLine.c_str()) <= width) {
      line = tryLine;
      continue;
    }
    if (line.length()) lines.push_back(line);
    while (textW(font, word.c_str()) > width) {  // one word wider than the line: cut it
      int n = word.length();
      while (textW(font, word.substring(0, n).c_str()) > width) {  // whole characters, at least one
        int back = utf8Back(word.c_str(), n);
        if (back <= 0) break;
        n = back;
      }
      lines.push_back(word.substring(0, n));
      word = word.substring(n);
    }
    line = word;
  }
  if (line.length()) lines.push_back(line);
  return lines;
}

static void checkBox(int x, int y, bool done) {  // 28 x 28, top-left at x, y
  canvas->drawRoundRect(x, y, 28, 28, 5, INK);
  canvas->drawRoundRect(x + 1, y + 1, 26, 26, 4, INK);
  if (done)
    for (int k = 0; k < 3; k++) {
      canvas->drawLine(x + 6, y + 14 + k, x + 12, y + 20 + k, INK);
      canvas->drawLine(x + 12, y + 20 + k, x + 22, y + 6 + k, INK);
    }
}

// ---- fork: a measurement's diagram (measure.h reads the sizes from its words)

static void boldLine(int x0, int y0, int x1, int y1) {
  canvas->drawLine(x0, y0, x1, y1, INK);
  if (abs(x1 - x0) > abs(y1 - y0)) canvas->drawLine(x0, y0 + 1, x1, y1 + 1, INK);
  else canvas->drawLine(x0 + 1, y0, x1 + 1, y1, INK);
}

// The edges at the back, which the front hides: dashes about 5 pixels long.
static void dashLine(int x0, int y0, int x1, int y1) {
  int n = max(1, (int)(hypotf(x1 - x0, y1 - y0) / 5));
  for (int k = 0; k < n; k += 2) {
    int k1 = min(k + 1, n);
    canvas->drawLine(x0 + (x1 - x0) * k / n, y0 + (y1 - y0) * k / n, x0 + (x1 - x0) * k1 / n, y0 + (y1 - y0) * k1 / n, INK);
  }
}

// Half an ellipse round cx, cy: the front (lower) half, or the back half.
static void ellipseHalf(int cx, int cy, int rx, int ry, bool front, bool dashed, bool bold) {
  const int N = 24;
  int px = 0, py = 0;
  for (int k = 0; k <= N; k++) {
    float a = (front ? 0 : PI) + PI * k / N;
    int x = cx + lroundf(rx * cosf(a)), y = cy + lroundf(ry * sinf(a));
    if (k && (!dashed || k % 2)) {
      canvas->drawLine(px, py, x, y, INK);
      if (bold) canvas->drawLine(px, py + 1, x, y + 1, INK);
    }
    px = x, py = y;
  }
}

// Each size at least a fifth of the largest, so a thin shelf or a long pipe still reads as one.
static void measureProportions(const Measure &m, int count, float *out) {
  float top = 0;
  for (int i = 0; i < count; i++) top = max(top, m.mm[i]);
  for (int i = 0; i < count; i++) out[i] = max(m.mm[i], top / 5);
}

// The box, cylinder or rectangle, as large as fits the area x, y, w, h with its
// sizes written beside its edges. Box: oblique, its depth going back up to the right.
static void drawMeasure(const Measure &m, int x, int y, int w, int h) {
  const GFXfont *f = &FreeSans12pt7b;
  float d[3];
  measureProportions(m, m.shape == MS_BOX ? 3 : 2, d);
  if (m.shape == MS_CYLINDER) {
    int right = textW(f, m.label[1]) + 30, top = 36, aw = w - right - 10, ah = h - top - 6;
    float s = min(aw / d[0], ah / (d[1] + 0.36f * d[0]));
    int rx = d[0] * s / 2, ry = max(4, (int)(0.18f * d[0] * s)), ch = d[1] * s;
    int cx = x + 10 + aw / 2, ty = y + top + ry + (ah - ch - 2 * ry) / 2, by = ty + ch;
    for (int k = 0; k < 2; k++) canvas->drawEllipse(cx, ty, rx - k, ry - k, INK);
    boldLine(cx - rx, ty, cx - rx, by);
    boldLine(cx + rx - 1, ty, cx + rx - 1, by);
    ellipseHalf(cx, by, rx, ry, true, false, true);
    ellipseHalf(cx, by, rx, ry, false, true, false);
    // The diameter across the top, the height up the right side.
    dashLine(cx - rx, ty, cx + rx, ty);
    String dia = String("\xc3\x98 ") + m.label[0];
    textCentre(cx, ty - ry - 10, f, dia.c_str());
    int hx = cx + rx + 14;
    canvas->drawFastVLine(hx, ty, ch, INK);
    canvas->drawFastHLine(hx - 5, ty, 11, INK), canvas->drawFastHLine(hx - 5, by, 11, INK);
    text(hx + 10, ty + ch / 2 + 8, f, m.label[1]);
    return;
  }
  int iw = m.shape == MS_BOX ? 2 : 1;  // which size is the height
  int left = textW(f, m.label[iw]) + 18, bottom = 36, right = m.shape == MS_BOX ? textW(f, m.label[1]) + 16 : 10;
  int aw = w - left - right, ah = h - bottom - 10;
  float depth = m.shape == MS_BOX ? d[1] : 0;
  float s = min(aw / (d[0] + 0.5f * depth), ah / (d[iw] + 0.35f * depth));
  int fw = d[0] * s, fh = d[iw] * s, ox = 0.5f * depth * s, oy = -(int)(0.35f * depth * s);
  int bx = x + left + (aw - fw - ox) / 2, by = y + 10 + (ah - fh + oy) / 2 + fh - oy;
  if (m.shape == MS_BOX) {
    dashLine(bx + ox, by + oy, bx, by);  // the three edges at the back corner, hidden
    dashLine(bx + ox, by + oy, bx + ox, by - fh + oy);
    dashLine(bx + ox, by + oy, bx + fw + ox, by + oy);
    boldLine(bx, by - fh, bx + ox, by - fh + oy);  // the top, and the right side
    boldLine(bx + fw, by - fh, bx + fw + ox, by - fh + oy);
    boldLine(bx + ox, by - fh + oy, bx + fw + ox, by - fh + oy);
    boldLine(bx + fw, by, bx + fw + ox, by + oy);
    boldLine(bx + fw + ox, by - fh + oy, bx + fw + ox, by + oy);
    text(bx + fw + ox / 2 + 10, by + oy / 2 + 22, f, m.label[1]);  // the depth, by the edge going back
  }
  for (int k = 0; k < 2; k++) canvas->drawRect(bx + k, by - fh + k, fw - 2 * k, fh - 2 * k + 1, INK);  // the front
  textCentre(bx + fw / 2, by + 30, f, m.label[0]);
  textRight(bx - 12, by - fh / 2 + 8, f, m.label[iw]);
}

// A measurement's mark in a list: a small box or cylinder, else a ruler (28 x 28 at x, y).
static void measureIcon(const NoteItem &it, int x, int y) {
  Measure m;
  measureParse(it.text.c_str(), m);
  if (m.shape == MS_BOX) {
    canvas->drawRect(x + 2, y + 10, 16, 16, INK), canvas->drawRect(x + 3, y + 11, 14, 14, INK);
    canvas->drawLine(x + 2, y + 10, x + 10, y + 2, INK), canvas->drawLine(x + 18, y + 10, x + 26, y + 2, INK);
    canvas->drawLine(x + 18, y + 25, x + 26, y + 17, INK);
    canvas->drawFastHLine(x + 10, y + 2, 17, INK), canvas->drawFastVLine(x + 26, y + 2, 16, INK);
  } else if (m.shape == MS_CYLINDER) {
    canvas->drawEllipse(x + 14, y + 6, 10, 4, INK);
    canvas->drawFastVLine(x + 4, y + 6, 16, INK), canvas->drawFastVLine(x + 24, y + 6, 16, INK);
    ellipseHalf(x + 14, y + 22, 10, 4, true, false, true);
  } else noteicons::ruler(*canvas, x, y, INK);
}

// Fork: an item's mark, in the 28 x 28 square whose top-left is x, y: a tick
// box, a bag (shopping; ticked once bought), a page, a bulb (or a beetle: a
// title starting "Bug:"), a question mark, a box, cylinder or ruler.
static void kindMark(const NoteItem &it, int x, int y) {
  if (it.kind == NK_MEASURE) return measureIcon(it, x, y);
  kindIcon(it.kind, x, y, it.done, notetitle::isBug(it.text.c_str()));
}

// The mark of a kind (the chips, the list of types).
static void kindIcon(int kind, int x, int y, bool done, bool bug) {
  switch (kind) {
    case NK_TASK: return checkBox(x, y, done);
    case NK_SHOP: return noteicons::bag(*canvas, x, y, done, INK, PAPER);
    case NK_MEASURE: return noteicons::ruler(*canvas, x, y, INK);
    case NK_FEATURE: return bug ? noteicons::beetle(*canvas, x, y, INK, PAPER) : noteicons::bulb(*canvas, x, y, INK, PAPER);
    case NK_QUESTION: return noteicons::question(*canvas, x, y, INK);
    default: return noteicons::page(*canvas, x, y, INK);
  }
}

// Fork: what the open item is, bold over its words.
static const char *noteKindLabel(const NoteItem &it) {
  switch (it.kind) {
    case NK_TASK: return T(it.done ? S_NOTE_TASK_DONE : S_NOTE_TASK);
    case NK_SHOP: return T(it.done ? S_NOTE_SHOP_DONE : S_NOTE_SHOP);
    case NK_MEASURE: return T(S_NOTE_MEASURE);
    case NK_FEATURE: return T(S_NOTE_FEATURE);
    case NK_QUESTION: return T(S_NOTE_QUESTION);
    default: return T(S_NOTE_NOTE);
  }
}

static void render(bool full);

// What the last AI answer did to an item, as its pill says it; nullptr: nothing.
static const char *noteMarkLabel(const NoteItem &it) {
  if (it.mark == NOTE_NEW) return T(S_NOTE_NEW);
  if (it.mark == NOTE_CHANGED) return T(it.done ? S_NOTE_DONE_CAPS : S_NOTE_OPEN_CAPS);
  return nullptr;
}

// A rounded pill, 30 tall: black with white words (new), or outlined (changed).
static void notePill(int x, int y, int w, bool filled, const char *label) {
  if (filled) canvas->fillRoundRect(x, y, w, 30, 15, INK);
  else canvas->drawRoundRect(x, y, w, 30, 15, INK), canvas->drawRoundRect(x + 1, y + 1, w - 2, 28, 14, INK);
  canvas->setTextColor(filled ? PAPER : INK);
  textCentre(x + w / 2, y + 21, &FreeSansBold9pt7b, label);
  canvas->setTextColor(INK);
}

// The marks go when the person leaves Notes, or two minutes after the answer.
static void notesMarksTick() {
  static bool wasIn;
  bool in = screen == SCREEN_APP && app == APP_NOTES;
  if (wasIn && !in && notesMarked()) notesClearMarks();
  if (wasIn && !in && notesSelecting) notesSelectEnd();  // fork: Select mode ends with Notes
  if (wasIn && !in) noteMenu = -1;                          // fork: and a held note's menu
  if (wasIn && !in) notesFilter = -1;                       // fork: and so does a filter
  wasIn = in;
  if (notesMarked() && millis() - notesMarkedAt() > 120000UL) {
    notesClearMarks();
    if (in && !notesTyping) render(false);
  }
}

// One row of a list, NOTE_ROW tall, its top at y: the mark (or in Select mode
// the pick), the words, and on the right what the last answer did, how many
// subnotes it holds (fork), and an arrow when there's more to see.
static void drawNoteRow(int index, int y, bool line) {
  if (line) canvas->drawFastHLine(76, y + NOTE_ROW - 1, W - 106, INK);
  y += (NOTE_ROW - 46) / 2;  // what follows is laid out in 46
  const NoteItem &it = notesItems()[index];
  if (notesSelecting) pickMark(30, y + 8, it.picked);  // fork: Select mode
  else kindMark(it, 30, y + 8);
  const GFXfont *font = it.task && !it.done ? &FreeSansBold12pt7b : &FreeSans12pt7b;
  const char *mark = noteMarkLabel(it);
  int subs = notesChildCount(index);
  char count[8];
  snprintf(count, sizeof count, "%d", subs);
  int markW = mark ? textW(&FreeSansBold9pt7b, mark) + 20 : 0;
  int countW = subs ? textW(&FreeSansBold12pt7b, count) + 24 : 0;
  int room = W - 130 - (mark ? markW + 10 : 0) - (subs ? countW + 10 : 0);
  bool longer = textW(font, it.text.c_str()) > room, arrow = longer || subs;
  String shown = fitted(font, it.text, arrow ? room : room + 20);
  text(76, y + 31, font, shown.c_str());
  if (it.done) canvas->drawFastHLine(76, y + 23, textW(font, shown.c_str()), INK);
  int right = arrow ? W - 54 : W - 34;
  if (subs) {  // a small list and the number: a note that holds subnotes
    int gx = right - countW;
    for (int k = 0; k < 3; k++) canvas->fillRect(gx, y + 15 + 7 * k, 14, 3, INK);
    text(gx + 22, y + 31, &FreeSansBold12pt7b, count);
    right = gx - 10;
  }
  if (mark) notePill(right - markW, y + 8, markW, it.mark == NOTE_NEW, mark);
  if (arrow) {  // there's more: a small arrow says tap to read it all
    int ax = W - 44, ay = y + 22;
    for (int k = 0; k < 3; k++) {
      canvas->drawLine(ax + k, ay - 8, ax + 7 + k, ay, INK);
      canvas->drawLine(ax + 7 + k, ay, ax + k, ay + 8, INK);
    }
  }
}

// ---- fork: the filter chips over the list: All, then each kind it holds

static int chipKinds(int *kinds) {  // -1 (All) first, then the kinds present; how many
  int n = 0;
  kinds[n++] = -1;
  for (int k = 0; k < NK_KINDS; k++)
    for (const NoteItem &it : notesItems())
      if (it.kind == k) {
        kinds[n++] = k;
        break;
      }
  return n;
}

static const char *chipLabel(int kind, bool brief) {
  switch (kind) {
    case NK_TASK: return T(S_NOTE_CHIP_TASK);
    case NK_SHOP: return T(brief ? S_NOTE_CHIP_SHOP_S : S_NOTE_CHIP_SHOP);
    case NK_NOTE: return T(S_NOTE_CHIP_NOTE);
    case NK_MEASURE: return T(brief ? S_NOTE_CHIP_MEASURE_S : S_NOTE_CHIP_MEASURE);
    case NK_FEATURE: return T(brief ? S_NOTE_CHIP_FEATURE_S : S_NOTE_CHIP_FEATURE);
    case NK_QUESTION: return T(S_NOTE_CHIP_QUESTION);
    default: return T(S_NOTE_CHIP_ALL);
  }
}

// The chips' boxes, left to right from x 30, as wide as their words in the
// biggest style that fits the row: full words, short words, then the kinds'
// marks, with words only on All and the one that's on.
static const GFXfont *chipFont;
static bool chipBrief, chipMarks;
static bool chipMark(int kind) { return chipMarks && kind >= 0 && kind != notesFilter; }
static int chipLayout(int *kinds, int *xs, int *ws) {
  int n = chipKinds(kinds);
  const GFXfont *fonts[] = {&FreeSansBold12pt7b, &FreeSansBold12pt7b, &FreeSansBold9pt7b};
  for (int style = 0; style < 3; style++) {
    chipFont = fonts[style], chipBrief = style > 0, chipMarks = style == 2;
    int pad = 26, x = 30;
    for (int i = 0; i < n; i++) {
      xs[i] = x, ws[i] = chipMark(kinds[i]) ? 44 : textW(chipFont, chipLabel(kinds[i], chipBrief)) + pad;
      x += ws[i] + 8;
    }
    if (x - 8 <= W - 30) break;
  }
  return n;
}

static void drawChips() {
  int kinds[NK_KINDS + 1], xs[NK_KINDS + 1], ws[NK_KINDS + 1];
  int n = chipLayout(kinds, xs, ws);
  for (int i = 0; i < n; i++) {
    bool on = kinds[i] == notesFilter;
    if (on) canvas->fillRoundRect(xs[i], CHIP_Y, ws[i], CHIP_H, CHIP_H / 2, INK);
    else canvas->drawRoundRect(xs[i], CHIP_Y, ws[i], CHIP_H, CHIP_H / 2, INK);
    if (chipMark(kinds[i])) {
      kindIcon(kinds[i], xs[i] + (ws[i] - 28) / 2, CHIP_Y + (CHIP_H - 28) / 2, false, false);
      continue;
    }
    canvas->setTextColor(on ? PAPER : INK);
    textCentre(xs[i] + ws[i] / 2, CHIP_Y + CHIP_H / 2 + (chipFont == &FreeSansBold9pt7b ? 6 : 8), chipFont, chipLabel(kinds[i], chipBrief));
    canvas->setTextColor(INK);
  }
}

// A tap on the chips' row: that kind alone, or All. Picks are dropped, so
// Select never deletes what the list no longer shows. False: not on the row.
static bool notesChipTap(int x, int y) {
  if (y < CHIP_Y - 6 || y > CHIP_Y + CHIP_H + 6 || notesItems().empty()) return false;
  int kinds[NK_KINDS + 1], xs[NK_KINDS + 1], ws[NK_KINDS + 1];
  int n = chipLayout(kinds, xs, ws);
  for (int i = 0; i < n; i++) {
    if (x < xs[i] - 4 || x > xs[i] + ws[i] + 4 || notesFilter == kinds[i]) continue;
    notesFilter = kinds[i];
    notesPage = 0;
    notesClearPicks();
    notesSelDeleteArmed = false;
    render(false);
    break;
  }
  return true;
}

// ---- one item, full screen

static int noteOpen = -1;          // the item shown full screen; -1: the list
static bool noteDeleteArmed;       // Delete was tapped once: the next tap on it deletes
static const int NOTE_BUTTON_H = 64;
static const char *noteButtons[4];
static char noteDeleteAll[32];     // fork: "Delete all 4?", a note and its subnotes
static int noteSubPage;            // fork: the page of the open note's subnotes
static int noteSubRow[16];         // fork: which subnote each of its rows shows, -1: none
static int noteSubTop, noteSubRows;  // fork: where those rows were drawn (0 rows: none), for taps
static int noteKbParent = -1;      // fork: the keyboard is for a subnote under this item
static int noteKbEdit = -1;        // fork: the keyboard has this item's words, to change them...
static String noteKbWas;           // ...which were these
static bool noteKbGroup;           // fork: the keyboard is for the name of a group (Select mode)

// Fork: Back, OK and a swipe down: a subnote goes back to its note, the rest to the list.
static void noteBack() {
  noteOpen = notesParentOf(noteOpen);
  noteDeleteArmed = false;
}

// Back | Done (tasks and shopping) or Add subnote (the rest) | Change type | Delete.
// Fork: a note that holds subnotes adds more instead of Done (its tick box
// at the top still ticks it); a subnote holds none.
static void noteButtonsFor(int index) {
  const NoteItem &it = notesItems()[index];
  int subs = notesChildCount(index);
  noteButtons[0] = T(S_BACK);
  noteButtons[1] = it.task && !subs ? T(it.done ? S_NOTE_NOT_DONE : S_NOTE_DONE) : !it.parent ? T(S_NOTE_ADD_SUB) : "";
  noteButtons[2] = T(S_NOTE_CHANGE_TYPE);
  if (noteDeleteArmed && subs) snprintf(noteDeleteAll, sizeof noteDeleteAll, T(S_NOTE_DELETE_ALL_N), subs + 1);
  noteButtons[3] = !noteDeleteArmed ? T(S_NOTE_DELETE) : subs ? noteDeleteAll : T(S_NOTE_TAP_DELETE);
}

static void noteButtonBox(int i, int &x, int &y, int &w) {
  w = (W - 40) / 4;
  x = 20 + i * w;
  y = H - NOTE_BUTTON_H - NOTE_LIFT;
}

// Fork: the open note's words as a title (two lines at most), how many
// subnotes, then a row for each, a page of them at a time.
static void drawNoteSubnotes(const NoteItem &it, int top, int bottom) {
  int width = W - 60;
  std::vector<String> lines = wrapped(&FreeSansBold18pt7b, it.text, width);
  int n = min((int)lines.size(), 2);
  for (int i = 0; i < n; i++) {
    String shown = i == 1 && lines.size() > 2 ? fitted(&FreeSansBold18pt7b, lines[1] + " " + lines[2], width) : lines[i];
    text(30, top + 40 * (i + 1) - 8, &FreeSansBold18pt7b, shown.c_str());
    if (it.done) canvas->drawFastHLine(30, top + 40 * (i + 1) - 20, textW(&FreeSansBold18pt7b, shown.c_str()), INK);
  }
  std::vector<int> kids = notesOrderOf(noteOpen);
  int listTop = top + 40 * n + 34;
  noteSubRows = max(1, (bottom - listTop) / NOTE_ROW);
  int pages = max(1, ((int)kids.size() + noteSubRows - 1) / noteSubRows);
  noteSubPage = constrain(noteSubPage, 0, pages - 1);
  noteSubTop = listTop;
  String said = TP(S_NOTE_N_SUBS, (long)kids.size());
  if (pages > 1) said += "   " + String(noteSubPage + 1) + " / " + String(pages);
  text(30, listTop - 10, &FreeSans9pt7b, said.c_str());
  for (int row = 0; row < noteSubRows; row++) {
    int at = noteSubPage * noteSubRows + row;
    if (at >= (int)kids.size()) break;
    noteSubRow[row] = kids[at];
    drawNoteRow(kids[at], listTop + row * NOTE_ROW, row < noteSubRows - 1 && at < (int)kids.size() - 1);
  }
}

// The open measurement: its words and volume, and the diagram (sideways: the
// words on the left, the diagram on the right; upright: one over the other).
static void drawMeasureOpen(const NoteItem &it, const Measure &m, int top, int bottom) {
  char vol[24], line[48] = "";
  if (measureVolume(m, vol, sizeof vol)) snprintf(line, sizeof line, T(S_NOTE_VOLUME), vol);
  bool wide = W > H;
  int width = wide ? W / 2 - 60 : W - 60;
  int room = wide ? bottom - top - (*line ? 40 : 0) : 2 * 40;
  const GFXfont *font = &FreeSansBold18pt7b;
  int lineH = 40;
  std::vector<String> lines = wrapped(font, it.text, width);
  if ((int)lines.size() * lineH > room) font = &FreeSans12pt7b, lineH = 30, lines = wrapped(font, it.text, width);
  int n = min((int)lines.size(), max(1, room / lineH));
  for (int i = 0; i < n; i++) {
    String shown = i == n - 1 && (int)lines.size() > n ? fitted(font, lines[i] + " " + lines[i + 1], width) : lines[i];
    text(30, top + lineH * (i + 1) - 8, font, shown.c_str());
  }
  int below = top + n * lineH;
  if (wide) {
    if (*line) text(30, below + 34, &FreeSans12pt7b, line);
    drawMeasure(m, W / 2, top, W / 2 - 30, bottom - top);
  } else {
    if (*line) text(30, bottom - 6, &FreeSans12pt7b, line);
    drawMeasure(m, 30, below + 10, W - 60, bottom - below - 10 - (*line ? 36 : 0));
  }
}

static void drawNoteOpen() {
  std::vector<NoteItem> &items = notesItems();
  if (noteOpen < 0 || noteOpen >= (int)items.size()) {
    noteOpen = -1;
    return;
  }
  std::vector<int> order = noteSiblings(noteOpen);
  int at = std::find(order.begin(), order.end(), noteOpen) - order.begin();
  const NoteItem &it = items[noteOpen];
  char line[160];
  for (int &r : noteSubRow) r = -1;
  noteSubRows = 0;

  // What it is, when it was added (fork: or the note it's under), and where it sits in the list.
  int y = BODY_Y + 40;
  kindMark(it, 30, y - 24);
  const char *kind = noteKindLabel(it);
  text(76, y, &FreeSansBold12pt7b, kind);
  if (const char *mark = noteMarkLabel(it)) {
    int markW = textW(&FreeSansBold9pt7b, mark) + 20;
    notePill(76 + textW(&FreeSansBold12pt7b, kind) + 14, y - 22, markW, it.mark == NOTE_NEW, mark);
  }
  snprintf(line, sizeof line, T(S_N_OF_N), at + 1, (int)order.size());
  textRight(W - 30, y, &FreeSans12pt7b, line);
  int parent = notesParentOf(noteOpen);
  if (parent >= 0) {
    String name = fitted(&FreeSans12pt7b, items[parent].text, W - 200);
    snprintf(line, sizeof line, T(S_NOTE_IN), name.c_str());
    text(76, y + 32, &FreeSans12pt7b, line);
  } else if (it.added) {
    time_t t = it.added;
    tStrftime(line, sizeof line, T(S_NOTE_ADDED), localtime(&t));
    text(76, y + 32, &FreeSans12pt7b, line);
  }
  canvas->drawFastHLine(30, y + 48, W - 60, INK);

  int top = y + 62, bottom = H - NOTE_BUTTON_H - NOTE_LIFT - 14, width = W - 60;
  Measure measure;
  if (notesChildCount(noteOpen)) drawNoteSubnotes(it, top, bottom);
  else if (it.kind == NK_MEASURE && measureParse(it.text.c_str(), measure)) drawMeasureOpen(it, measure, top, bottom);  // fork
  else {
    // Fork: under the title, the words it came from, in half the room at most.
    std::vector<String> said = it.said.length() ? wrapped(&FreeSans12pt7b, it.said, width) : std::vector<String>();
    int saidLines = min((int)said.size(), ((bottom - top) / 2 - 40) / 28), saidH = said.empty() ? 0 : saidLines * 28 + 40;
    bottom -= saidH;
    // The words, as large as fits: big and bold when they're short.
    const GFXfont *fonts[] = {&FreeSansBold24pt7b, &FreeSans18pt7b, &FreeSans12pt7b, &FreeSans9pt7b};
    const int lineH[] = {58, 44, 32, 24};
    const int FONTS = 4;
    int f = 0;
    std::vector<String> lines;
    for (; f < FONTS; f++) {
      lines = wrapped(fonts[f], it.text, width);
      if ((int)lines.size() * lineH[f] <= bottom - top) break;
    }
    if (f == FONTS) f = FONTS - 1;
    int maxLines = (bottom - top) / lineH[f];
    for (int i = 0; i < (int)lines.size() && i < maxLines; i++) {
      String shown = i == maxLines - 1 && (int)lines.size() > maxLines ? lines[i] + "..." : lines[i];
      text(30, top + lineH[f] * (i + 1) - 10, fonts[f], shown.c_str());
      if (it.done) canvas->drawFastHLine(30, top + lineH[f] * (i + 1) - 10 - lineH[f] / 3, textW(fonts[f], shown.c_str()), INK);
    }
    if (saidLines > 0) {
      int y = top + lineH[f] * min((int)lines.size(), maxLines) + 24;
      text(30, y, &FreeSansBold9pt7b, T(S_NOTE_SAID));
      for (int i = 0; i < saidLines; i++) {
        String shown = i == saidLines - 1 && (int)said.size() > saidLines ? fitted(&FreeSans12pt7b, said[i] + " " + said[i + 1], width) : said[i];
        text(30, y + 28 * (i + 1), &FreeSans12pt7b, shown.c_str());
      }
    }
  }

  // The buttons.
  noteButtonsFor(noteOpen);
  for (int i = 0; i < 4; i++) {
    if (!*noteButtons[i]) continue;
    int bx, by, bw;
    noteButtonBox(i, bx, by, bw);
    bool armed = i == 3 && noteDeleteArmed;
    if (armed) canvas->fillRoundRect(bx + 6, by, bw - 12, NOTE_BUTTON_H, 12, INK);
    else canvas->drawRoundRect(bx + 6, by, bw - 12, NOTE_BUTTON_H, 12, INK), canvas->drawRoundRect(bx + 7, by + 1, bw - 14, NOTE_BUTTON_H - 2, 11, INK);
    canvas->setTextColor(armed ? PAPER : INK);
    buttonLabel(bx + bw / 2, by + NOTE_BUTTON_H / 2, bw - 12, noteButtons[i], &FreeSansBold12pt7b);
    canvas->setTextColor(INK);
  }
}

// Steps the full-screen view to the next (+1) or previous (-1) item: in list
// order, or (fork) among a subnote's fellow subnotes.
static void noteStep(int by) {
  if (noteOpen < 0) return;
  std::vector<int> order = noteSiblings(noteOpen);
  int at = std::find(order.begin(), order.end(), noteOpen) - order.begin();
  at = ((at + by) % (int)order.size() + order.size()) % order.size();
  noteOpen = order[at];
  noteDeleteArmed = false;
  if (!notesItems()[noteOpen].parent) noteSubPage = 0;  // a subnote's note keeps its page
}

// Fork: a swipe while an item is open. Sideways: the next or previous item.
// Up and down turn the pages of a note's subnotes; down from the first page
// goes back, as before.
static void noteOpenSwipe(int dx, int dy, bool vertical) {
  int subs = notesChildCount(noteOpen);
  if (!vertical) noteStep(dx > 0 ? 1 : -1);
  else if (dy < 0) {
    if (noteSubRows && (noteSubPage + 1) * noteSubRows < subs) noteSubPage++;
  } else if (subs && noteSubPage > 0) noteSubPage--;
  else noteBack();
  render(false);
}

// Fork: the keyboard, for a subnote under `parent` or the name of a group.
static void typeSubnote(int parent) {
  keyboardBegin(noteKb, "", T(S_NOTE_SUB_TYPE), T(S_NOTE_SUB_HINT), 200);
  noteKbParent = parent, noteKbGroup = false, noteKbEdit = -1;
  notesTyping = true;
  render(false);
}

static void typeGroupName() {
  keyboardBegin(noteKb, "", T(S_NOTE_GROUP_TYPE), T(S_NOTE_GROUP_HINT), 120);
  noteKbParent = -1, noteKbGroup = true, noteKbEdit = -1;
  notesTyping = true;
  render(false);
}

// Fork: the keyboard's words for a subnote or a group's name go straight in,
// with no AI. False: they're a typed note, for the AI as before.
static bool notesKbDone(const String &typed) {
  if (noteKbGroup) {
    noteKbGroup = false;
    int at = typed.length() ? notesGroupPicked(typed) : -1;
    if (at >= 0) notesSelectEnd(), noteOpen = at, noteSubPage = 0, noteDeleteArmed = false;
    return true;
  }
  if (noteKbEdit >= 0) {
    int at = noteKbEdit;
    noteKbEdit = -1;
    // An answer may have moved the list meanwhile: found by its words. Gone: what was typed is a new note.
    std::vector<NoteItem> &items = notesItems();
    if (at >= (int)items.size() || items[at].text != noteKbWas)
      for (at = items.size() - 1; at >= 0 && items[at].text != noteKbWas;) at--;
    if (at < 0) return !typed.length();
    notesSetText(at, typed);  // nothing typed: it stays as it was
    return true;
  }
  if (noteKbParent < 0) return false;
  int parent = noteKbParent;
  noteKbParent = -1;
  if (!typed.length()) return true;
  // The same kind as the last subnote added there, or as the note itself.
  std::vector<int> kids = notesOrderOf(parent);
  uint8_t kind = kids.empty() ? notesItems()[parent].kind : notesItems()[*std::max_element(kids.begin(), kids.end())].kind;
  int at = notesAddChild(parent, typed, kind);
  if (at < 0) return true;
  noteOpen = notesParentOf(at);
  kids = notesOrderOf(noteOpen);
  noteSubPage = (std::find(kids.begin(), kids.end(), at) - kids.begin()) / max(1, noteSubRows);  // the page it's on
  noteDeleteArmed = false;
  return true;
}

// A tap while one item is open: the buttons; fork: the tick box at the top,
// and a note's subnotes (the tick box, or the words to open one).
static void noteOpenTap(int x, int y) {
  std::vector<NoteItem> &items = notesItems();
  if (y < H - NOTE_BUTTON_H - NOTE_LIFT) {
    bool wasArmed = noteDeleteArmed;
    noteDeleteArmed = false;
    if (y < BODY_Y + 64 && x < 76 && items[noteOpen].task) {
      notesToggle(noteOpen);
      return render(false);
    }
    if (noteSubRows && y >= noteSubTop && y < noteSubTop + noteSubRows * NOTE_ROW) {
      int sub = noteSubRow[(y - noteSubTop) / NOTE_ROW];
      if (sub >= 0) {
        if (x < 70 && items[sub].task) notesToggle(sub);
        else noteOpen = sub;
        return render(false);
      }
    }
    if (wasArmed) render(false);
    return;
  }
  int i = constrain((x - 20) / ((W - 40) / 4), 0, 3);
  noteButtonsFor(noteOpen);
  if (!*noteButtons[i]) return;
  if (i != 3) noteDeleteArmed = false;
  NoteItem &it = items[noteOpen];
  switch (i) {
    case 0: noteBack(); break;
    case 1:
      if (it.task && !notesChildCount(noteOpen)) notesToggle(noteOpen);
      else return typeSubnote(noteOpen);
      break;
    case 2: return noteMenuOpen(noteOpen, true);  // the list of types (fork_notemenu.ino)
    case 3: {
      if (!noteDeleteArmed) {
        noteDeleteArmed = true;
        break;
      }
      int parent = notesParentOf(noteOpen);  // a subnote goes back to its note
      notesDelete(noteOpen);
      if (parent > noteOpen) parent--;  // one item fewer before it
      noteDeleteArmed = false;
      noteOpen = parent;
      notesSay = T(S_NOTE_DELETED);
      break;
    }
  }
  render(false);
}

// ---- the list

// Fork: Select mode's buttons in the bottom strip, right to left: Done,
// Delete (its count), All / None, Group. Their boxes, for drawing and for taps.
enum { SEL_DONE, SEL_DELETE, SEL_ALL, SEL_GROUP, SEL_BUTTONS };

// Every item the list shows is picked (All then reads None).
static bool notesAllPicked() {
  std::vector<int> order = notesOrder();
  for (int i : order)
    if (!notesItems()[i].picked) return false;
  return !order.empty();
}

static const char *selLabel(int b, char *buf, size_t n) {
  int picked = notesPickedCount();
  switch (b) {
    case SEL_DONE: return T(S_NOTE_DONE);
    case SEL_DELETE:
      if (!picked) return T(S_NOTE_DELETE);
      snprintf(buf, n, T(notesSelDeleteArmed ? S_NOTE_DELETE_N_SURE : S_NOTE_DELETE_N), picked);
      return buf;
    case SEL_GROUP: return T(S_NOTE_GROUP);
    default: return T(notesAllPicked() ? S_NOTE_SEL_NONE : S_NOTE_SEL_ALL);
  }
}

// The words' type: small when all four wouldn't fit across (upright, "Delete 12?").
static const GFXfont *selFont() {
  char buf[32];
  int total = 24 + 8;
  for (int i = 0; i < SEL_BUTTONS; i++) {
    int w = max(textW(&FreeSansBold12pt7b, selLabel(i, buf, sizeof buf)) + 28, 80);
    if (i == SEL_DELETE) w = max(w, textW(&FreeSansBold12pt7b, T(S_NOTE_DELETE_N_SURE)) + 28);
    total += w + (i ? 10 : 0);
  }
  return total <= W ? &FreeSansBold12pt7b : &FreeSansBold9pt7b;
}

static void selBox(int b, int stripY, int &x, int &y, int &w, int &h) {
  char buf[32];
  int right = W - 24;
  const GFXfont *f = selFont();
  h = 44, y = noteStripMid() - h / 2;
  for (int i = 0; i <= b; i++) {
    const char *label = selLabel(i, buf, sizeof buf);
    w = max(textW(f, label) + 28, 80);
    if (i == SEL_DELETE) w = max(w, textW(f, T(S_NOTE_DELETE_N_SURE)) + 28);  // steady when it arms
    x = right - w;
    right = x - 10;
  }
}

static void drawSelectStrip(int stripY, int pages) {
  char buf[32];
  int left = W;
  for (int b = 0; b < SEL_BUTTONS; b++) {
    int x, y, w, h;
    selBox(b, stripY, x, y, w, h);
    left = x;
    bool filled = b == SEL_DELETE && notesSelDeleteArmed;
    bool dim = (b == SEL_DELETE || b == SEL_GROUP) && !notesPickedCount();
    if (filled) canvas->fillRoundRect(x, y, w, h, 10, INK);
    else {
      canvas->drawRoundRect(x, y, w, h, 10, INK);
      if (!dim) canvas->drawRoundRect(x + 1, y + 1, w - 2, h - 2, 9, INK);
    }
    canvas->setTextColor(filled ? PAPER : INK);
    bool small = selFont() == &FreeSansBold9pt7b;
    textCentre(x + w / 2, y + h / 2 + (small ? 6 : 8), small ? (dim ? &FreeSans9pt7b : &FreeSansBold9pt7b) : dim ? &FreeSans12pt7b : &FreeSansBold12pt7b,
               selLabel(b, buf, sizeof buf));
    canvas->setTextColor(INK);
  }
  // Left of them: how many are picked (and the page), as room allows.
  String said = notesPickedCount() ? TP(S_NOTE_N_SELECTED, notesPickedCount()) : String(T(S_NOTE_SELECT_HINT));
  if (pages > 1) said += "  " + String(notesPage + 1) + " / " + String(pages);
  int width = left - 16 - 30;
  if (width < 40) return;
  const GFXfont *font = &FreeSans12pt7b;
  if (textW(font, said.c_str()) > width) font = &FreeSans9pt7b;
  std::vector<String> lines = wrapped(font, said, width);
  for (size_t i = 0; i < lines.size() && i < 2; i++)
    text(30, stripY + (lines.size() > 1 ? 22 + 22 * i : 34), font, lines[i].c_str());
}

// Fork: a tap in Select mode. A row ticks or unticks its item; the strip's buttons act.
static void notesSelectTap(int x, int y) {
  if (notesChipTap(x, y)) return;
  int stripY = noteStripY();
  if (y > stripY - 6) {
    for (int b = 0; b < SEL_BUTTONS; b++) {
      int bx, by, bw, bh;
      selBox(b, stripY, bx, by, bw, bh);
      if (x < bx - 5 || x > bx + bw + 5) continue;
      if (b != SEL_DELETE) notesSelDeleteArmed = false;
      if (b == SEL_DONE) notesSelectEnd();
      else if (b == SEL_ALL) {
        bool all = notesAllPicked();
        notesClearPicks();
        if (!all)
          for (int i : notesOrder()) notesItems()[i].picked = true;
      } else if (b == SEL_GROUP) {
        if (notesPickedCount()) return typeGroupName();
      } else if (notesPickedCount()) {
        if (!notesSelDeleteArmed) notesSelDeleteArmed = true;
        else {
          int gone = notesDeletePicked();
          notesSelectEnd();
          notesPage = 0;
          notesSay = TP(S_NOTE_N_DELETED, gone);
        }
      }
      return render(false);
    }
    return;
  }
  if (y < NOTE_TOP || y >= NOTE_TOP + NOTE_ROWS * NOTE_ROW) return;
  int item = noteRowItem[(y - NOTE_TOP) / NOTE_ROW];
  if (item < 0) return;
  notesItems()[item].picked = !notesItems()[item].picked;
  notesSelDeleteArmed = false;
  render(false);
}

static void drawNotes(const char *busy = nullptr) {
  if (notesTyping && !busy) return keyboardDraw(noteKb, BODY_Y + 4);
  if (!busy && noteJobPending()) busy = T(S_THINKING_CANCEL);  // OK cancels too
  if (noteOpen >= 0 && !busy) {
    drawNoteOpen();
    if (noteOpen >= 0) return;
  }
  for (int &r : noteRowItem) r = -1;
  std::vector<int> order = notesOrder();
  if (order.empty() && notesFilter >= 0) notesFilter = -1, order = notesOrder();  // fork: its kind has gone
  bool anyNotes = !order.empty();
  if (notesFilter < 0 && !notesSelecting && !demoMode)  // fork: recordings still to transcribe come first
    for (int k = voiceQueueCount() - 1; k >= 0; k--) order.insert(order.begin(), VOICE_ITEM - k);
  int pages = max(1, ((int)order.size() + NOTE_ROWS - 1) / NOTE_ROWS);
  if (notesPage >= pages) notesPage = 0;

  if (order.empty()) textCentre(W / 2, H / 2 - 30, &FreeSansBold18pt7b, T(S_NOTES_EMPTY));
  else if (anyNotes) drawChips();  // fork
  for (int row = 0; row < NOTE_ROWS; row++) {
    int at = notesPage * NOTE_ROWS + row;
    if (at >= (int)order.size()) break;
    noteRowItem[row] = order[at];
    int y = NOTE_TOP + row * NOTE_ROW;
    if (order[at] <= VOICE_ITEM) drawVoiceRow(VOICE_ITEM - order[at], y, row < NOTE_ROWS - 1);  // fork
    else drawNoteRow(order[at], y, row < NOTE_ROWS - 1);
  }

  // The bottom strip: what the AI said last, or what the board is doing now,
  // and the microphone button on the right.
  int stripY = NOTE_TOP + NOTE_ROWS * NOTE_ROW + 4;
  canvas->drawFastHLine(30, stripY, W - 60, INK);
  if (notesSelecting && !busy) return drawSelectStrip(stripY, pages);
  micButton(W - MIC_R - 24, noteStripMid(), notesListening);
  typeButton(W - 3 * MIC_R - 44, noteStripMid());
  int textRightEdge = W - 4 * MIC_R - 64;
  if (anyNotes) {  // fork: Select, to delete several at once
    selectButton(W - 5 * MIC_R - 64, noteStripMid());
    textRightEdge -= 2 * MIC_R + 20;
  }
  if (pages > 1) {
    char page[24];
    snprintf(page, sizeof page, "%d / %d", notesPage + 1, pages);
    textRight(textRightEdge, stripY + 34, &FreeSans12pt7b, page);
    textRightEdge -= textW(&FreeSans12pt7b, page) + 16;
  }
  const GFXfont *font = busy ? &FreeSansBold12pt7b : &FreeSans12pt7b;
  String said = busy ? String(busy) : notesSay.length() ? notesSay : voiceQueueCount() ? TP(S_VQ_WAITING, voiceQueueCount()) : String(T(S_NOTES_HINT));  // fork: the queue
  int width = textRightEdge - 30;
  if (textW(font, said.c_str()) <= width) return text(30, stripY + 34, font, said.c_str());
  // Too long for one line (portrait's strip is narrow): two smaller lines.
  font = busy ? &FreeSansBold9pt7b : &FreeSans9pt7b;
  std::vector<String> lines = wrapped(font, said, width);
  for (size_t i = 0; i < lines.size() && i < 2; i++) {
    String line = i == 1 && lines.size() > 2 ? fitted(font, lines[1] + " " + lines[2], width) : lines[i];
    text(30, stripY + 22 + 22 * i, font, line.c_str());
  }
}
