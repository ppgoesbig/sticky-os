// Part of sticky-os.ino, split out by the fork to keep files readable: The Notes app.
// Arduino joins the sketch's .ino files in name order after sticky-os.ino, so the
// a01_ ... a11_ prefixes keep the original order (and everything declared above).

// ---------------------------------------------------------------- notes and to-dos

static const int NOTE_ROW = 46, NOTE_TOP = BODY_Y + 10, MIC_R = 24;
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

// Is (x, y) on the microphone button, or the keyboard one left of it?
// Generous, so a fingertip finds them.
static int noteStripY() { return NOTE_TOP + ((H - NOTE_TOP - 52) / NOTE_ROW) * NOTE_ROW + 4; }
static bool onMicButton(int x, int y) { return x > W - 2 * MIC_R - 34 && y > noteStripY() - 6; }
static bool onTypeButton(int x, int y) { return x > W - 4 * MIC_R - 66 && x <= W - 2 * MIC_R - 34 && y > noteStripY() - 6; }
// Fork: the Select button, left of the keyboard one (shown when there's something to select).
static bool onSelectButton(int x, int y) {
  return !notesItems().empty() && x > W - 6 * MIC_R - 98 && x <= W - 4 * MIC_R - 66 && y > noteStripY() - 6;
}
static bool notesTyping;  // the keyboard is up for a typed note
#define NOTE_ROWS ((H - NOTE_TOP - 52) / NOTE_ROW)  // 8 wide, 15 tall
// Fork: Select mode. Tapping rows ticks them; the bottom strip then has
// All / None, Delete (tap twice) and Done. Leaving Notes ends it.
static bool notesSelecting;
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

// Open tasks first, then notes, then feature requests (fork), then finished
// tasks: the order the list and the full-screen view both step through.
static std::vector<int> notesOrder() {
  std::vector<NoteItem> &items = notesItems();
  std::vector<int> order;
  for (int kind = 0; kind < 4; kind++)
    for (int i = 0; i < (int)items.size(); i++) {
      const NoteItem &it = items[i];
      if ((kind == 0 && it.task && !it.done) || (kind == 1 && !it.task && !it.feature) || (kind == 2 && it.feature) ||
          (kind == 3 && it.task && it.done))
        order.push_back(i);
    }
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

// Fork: a feature request's mark, a small light bulb, centred on cx, cy (about 16 x 24).
static void featureMark(int cx, int cy) {
  canvas->fillCircle(cx, cy - 4, 8, INK);
  canvas->fillCircle(cx, cy - 4, 4, PAPER);
  canvas->fillRect(cx - 4, cy + 4, 9, 3, INK);
  canvas->fillRect(cx - 3, cy + 8, 7, 3, INK);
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
  wasIn = in;
  if (notesMarked() && millis() - notesMarkedAt() > 120000UL) {
    notesClearMarks();
    if (in && !notesTyping) render(false);
  }
}

// ---- one item, full screen

static int noteOpen = -1;          // the item shown full screen; -1: the list
static bool noteDeleteArmed;       // Delete was tapped once: the next tap on it deletes
static const int NOTE_BUTTON_H = 64;
static const char *noteButtons[4];

static void noteButtonsFor(const NoteItem &it) {
  noteButtons[0] = T(S_BACK);
  noteButtons[1] = T(it.task ? (it.done ? S_NOTE_NOT_DONE : S_NOTE_DONE) : S_NOTE_MAKE_TASK);
  noteButtons[2] = T(it.task || it.feature ? S_NOTE_MAKE_NOTE : S_NOTE_MAKE_FEATURE);  // fork: a note can be a feature request
  noteButtons[3] = T(noteDeleteArmed ? S_NOTE_TAP_DELETE : S_NOTE_DELETE);
}

static void noteButtonBox(int i, int &x, int &y, int &w) {
  w = (W - 40) / 4;
  x = 20 + i * w;
  y = H - NOTE_BUTTON_H - 10;
}

static void drawNoteOpen() {
  std::vector<NoteItem> &items = notesItems();
  std::vector<int> order = notesOrder();
  int at = std::find(order.begin(), order.end(), noteOpen) - order.begin();
  if (noteOpen < 0 || noteOpen >= (int)items.size() || at >= (int)order.size()) {
    noteOpen = -1;
    return;
  }
  const NoteItem &it = items[noteOpen];
  char line[64];

  // What it is, when it was added, and where it sits in the list.
  int y = BODY_Y + 40;
  if (it.task) checkBox(30, y - 24, it.done);
  else if (it.feature) featureMark(44, y - 8);
  else canvas->fillCircle(44, y - 10, 6, INK);
  const char *kind = T(it.task ? (it.done ? S_NOTE_TASK_DONE : S_NOTE_TASK) : it.feature ? S_NOTE_FEATURE : S_NOTE_NOTE);
  text(76, y, &FreeSansBold12pt7b, kind);
  if (const char *mark = noteMarkLabel(it)) {
    int markW = textW(&FreeSansBold9pt7b, mark) + 20;
    notePill(76 + textW(&FreeSansBold12pt7b, kind) + 14, y - 22, markW, it.mark == NOTE_NEW, mark);
  }
  snprintf(line, sizeof line, T(S_N_OF_N), at + 1, (int)order.size());
  textRight(W - 30, y, &FreeSans12pt7b, line);
  if (it.added) {
    time_t t = it.added;
    tStrftime(line, sizeof line, T(S_NOTE_ADDED), localtime(&t));
    text(76, y + 32, &FreeSans12pt7b, line);
  }
  canvas->drawFastHLine(30, y + 48, W - 60, INK);

  // The words, as large as fits: big and bold when they're short.
  int top = y + 62, bottom = H - NOTE_BUTTON_H - 24, width = W - 60;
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

  // The buttons.
  noteButtonsFor(it);
  for (int i = 0; i < 4; i++) {
    if (!*noteButtons[i]) continue;
    int bx, by, bw;
    noteButtonBox(i, bx, by, bw);
    bool armed = i == 3 && noteDeleteArmed;
    if (armed) canvas->fillRoundRect(bx + 6, by, bw - 12, NOTE_BUTTON_H, 12, INK);
    else canvas->drawRoundRect(bx + 6, by, bw - 12, NOTE_BUTTON_H, 12, INK), canvas->drawRoundRect(bx + 7, by + 1, bw - 14, NOTE_BUTTON_H - 2, 11, INK);
    canvas->setTextColor(armed ? PAPER : INK);
    const GFXfont *bf = textW(&FreeSansBold12pt7b, noteButtons[i]) <= bw - 24 ? &FreeSansBold12pt7b : &FreeSans9pt7b;
    textCentre(bx + bw / 2, by + NOTE_BUTTON_H / 2 + 8, bf, noteButtons[i]);
    canvas->setTextColor(INK);
  }
}

// Steps the full-screen view to the next (+1) or previous (-1) item in list order.
static void noteStep(int by) {
  std::vector<int> order = notesOrder();
  if (order.empty()) return;
  int at = std::find(order.begin(), order.end(), noteOpen) - order.begin();
  at = ((at + by) % (int)order.size() + order.size()) % order.size();
  noteOpen = order[at];
  noteDeleteArmed = false;
}

// A tap while one item is open: the buttons; elsewhere does nothing.
static void noteOpenTap(int x, int y) {
  if (y < H - NOTE_BUTTON_H - 10) {
    if (noteDeleteArmed) noteDeleteArmed = false, render(false);
    return;
  }
  NoteItem &it = notesItems()[noteOpen];
  int i = constrain((x - 20) / ((W - 40) / 4), 0, 3);
  noteButtonsFor(it);
  if (!*noteButtons[i]) return;
  if (i != 3) noteDeleteArmed = false;
  switch (i) {
    case 0: noteOpen = -1; break;
    case 1:
      if (it.task) notesToggle(noteOpen);
      else notesSetTask(noteOpen, true);
      break;
    case 2:
      if (it.task || it.feature) notesSetTask(noteOpen, false);
      else notesSetFeature(noteOpen);
      break;
    case 3:
      if (!noteDeleteArmed) {
        noteDeleteArmed = true;
        break;
      }
      notesDelete(noteOpen);
      noteDeleteArmed = false;
      noteOpen = -1;
      notesSay = T(S_NOTE_DELETED);
      break;
  }
  render(false);
}

// ---- the list

// Fork: Select mode's buttons in the bottom strip, right to left: Done,
// Delete (its count), All / None. Their boxes, for drawing and for taps.
enum { SEL_DONE, SEL_DELETE, SEL_ALL, SEL_BUTTONS };
static const char *selLabel(int b, char *buf, size_t n) {
  int picked = notesPickedCount();
  switch (b) {
    case SEL_DONE: return T(S_NOTE_DONE);
    case SEL_DELETE:
      if (!picked) return T(S_NOTE_DELETE);
      snprintf(buf, n, T(notesSelDeleteArmed ? S_NOTE_DELETE_N_SURE : S_NOTE_DELETE_N), picked);
      return buf;
    default: return T(picked == (int)notesItems().size() ? S_NOTE_SEL_NONE : S_NOTE_SEL_ALL);
  }
}

static void selBox(int b, int stripY, int &x, int &y, int &w, int &h) {
  char buf[32];
  int right = W - 24;
  h = 44, y = stripY + (H - stripY - h) / 2;
  for (int i = 0; i <= b; i++) {
    const char *label = selLabel(i, buf, sizeof buf);
    w = max(textW(&FreeSansBold12pt7b, label) + 28, 80);
    if (i == SEL_DELETE) w = max(w, textW(&FreeSansBold12pt7b, T(S_NOTE_DELETE_N_SURE)) + 28);  // steady when it arms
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
    bool dim = b == SEL_DELETE && !notesPickedCount();
    if (filled) canvas->fillRoundRect(x, y, w, h, 10, INK);
    else {
      canvas->drawRoundRect(x, y, w, h, 10, INK);
      if (!dim) canvas->drawRoundRect(x + 1, y + 1, w - 2, h - 2, 9, INK);
    }
    canvas->setTextColor(filled ? PAPER : INK);
    textCentre(x + w / 2, y + h / 2 + 8, dim ? &FreeSans12pt7b : &FreeSansBold12pt7b, selLabel(b, buf, sizeof buf));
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
  int stripY = noteStripY();
  if (y > stripY - 6) {
    for (int b = 0; b < SEL_BUTTONS; b++) {
      int bx, by, bw, bh;
      selBox(b, stripY, bx, by, bw, bh);
      if (x < bx - 5 || x > bx + bw + 5) continue;
      if (b != SEL_DELETE) notesSelDeleteArmed = false;
      if (b == SEL_DONE) notesSelectEnd();
      else if (b == SEL_ALL) {
        bool all = notesPickedCount() == (int)notesItems().size();
        for (NoteItem &it : notesItems()) it.picked = !all;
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
  std::vector<NoteItem> &items = notesItems();
  for (int &r : noteRowItem) r = -1;
  std::vector<int> order = notesOrder();
  int pages = max(1, ((int)order.size() + NOTE_ROWS - 1) / NOTE_ROWS);
  if (notesPage >= pages) notesPage = 0;

  if (order.empty()) textCentre(W / 2, H / 2 - 30, &FreeSansBold18pt7b, T(S_NOTES_EMPTY));
  for (int row = 0; row < NOTE_ROWS; row++) {
    int at = notesPage * NOTE_ROWS + row;
    if (at >= (int)order.size()) break;
    const NoteItem &it = items[order[at]];
    noteRowItem[row] = order[at];
    int y = NOTE_TOP + row * NOTE_ROW;
    if (notesSelecting) pickMark(30, y + 8, it.picked);  // fork: Select mode
    else if (it.task) checkBox(30, y + 8, it.done);
    else if (it.feature) featureMark(44, y + 24);
    else canvas->fillCircle(44, y + 22, 5, INK);
    const GFXfont *font = it.task && !it.done ? &FreeSansBold12pt7b : &FreeSans12pt7b;
    const char *mark = noteMarkLabel(it);
    int markW = mark ? textW(&FreeSansBold9pt7b, mark) + 20 : 0, room = W - 130 - (mark ? markW + 10 : 0);
    bool longer = textW(font, it.text.c_str()) > room;
    String shown = fitted(font, it.text, longer ? room : room + 20);
    text(76, y + 31, font, shown.c_str());
    if (it.done) canvas->drawFastHLine(76, y + 23, textW(font, shown.c_str()), INK);
    if (mark) notePill((longer ? W - 54 : W - 34) - markW, y + 8, markW, it.mark == NOTE_NEW, mark);
    if (longer) {  // there's more: a small arrow says tap to read it all
      int ax = W - 44, ay = y + 22;
      for (int k = 0; k < 3; k++) {
        canvas->drawLine(ax + k, ay - 8, ax + 7 + k, ay, INK);
        canvas->drawLine(ax + 7 + k, ay, ax + k, ay + 8, INK);
      }
    }
    if (row < NOTE_ROWS - 1) canvas->drawFastHLine(76, y + NOTE_ROW - 1, W - 106, INK);
  }

  // The bottom strip: what the AI said last, or what the board is doing now,
  // and the microphone button on the right.
  int stripY = NOTE_TOP + NOTE_ROWS * NOTE_ROW + 4;
  canvas->drawFastHLine(30, stripY, W - 60, INK);
  if (notesSelecting && !busy) return drawSelectStrip(stripY, pages);
  micButton(W - MIC_R - 24, stripY + (H - stripY) / 2, notesListening);
  typeButton(W - 3 * MIC_R - 44, stripY + (H - stripY) / 2);
  int textRightEdge = W - 4 * MIC_R - 64;
  if (!order.empty()) {  // fork: Select, to delete several at once
    selectButton(W - 5 * MIC_R - 64, stripY + (H - stripY) / 2);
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
