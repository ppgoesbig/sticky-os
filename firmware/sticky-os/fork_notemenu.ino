// Fork: a note held down (Notes' list, a note's subnotes, or an open item's
// words): a menu over the page with Edit, Change type, Done (what has a tick
// box) and Delete. Change type, here and on an open item, lists the types.

enum { NM_EDIT, NM_TYPE, NM_DONE, NM_DELETE };
static const int NM_ROW = 54, NM_HEAD = 54;

// Its rows, top to bottom: NM_..., or a NoteKind in the list of types.
static int noteMenuRows(int *rows) {
  int n = 0;
  if (noteMenuTypes)
    for (int k = 0; k < NK_KINDS; k++) rows[n++] = k;
  else {
    rows[n++] = NM_EDIT, rows[n++] = NM_TYPE;
    if (notesItems()[noteMenu].task) rows[n++] = NM_DONE;
    rows[n++] = NM_DELETE;
  }
  return n;
}

static void noteMenuBox(int count, int &x, int &y, int &w, int &h) {
  w = min(W - 60, 420), h = NM_HEAD + count * NM_ROW + 6;
  x = (W - w) / 2, y = BODY_Y + (H - BODY_Y - h) / 2;
}

static const char *noteMenuLabel(int row, char *buf, size_t n) {
  if (noteMenuTypes) switch (row) {
      case NK_TASK: return T(S_NOTE_TASK);
      case NK_SHOP: return T(S_NOTE_SHOP);
      case NK_MEASURE: return T(S_NOTE_MEASURE);
      case NK_FEATURE: return T(S_NOTE_FEATURE);
      case NK_QUESTION: return T(S_NOTE_QUESTION);
      default: return T(S_NOTE_NOTE);
    }
  int subs = notesChildCount(noteMenu);
  switch (row) {
    case NM_EDIT: return T(S_NOTE_EDIT);
    case NM_TYPE: return T(S_NOTE_CHANGE_TYPE);
    case NM_DONE: return T(notesItems()[noteMenu].done ? S_NOTE_NOT_DONE : S_NOTE_DONE);
    default:
      if (!noteMenuDelete) return T(S_NOTE_DELETE);
      if (!subs) return T(S_NOTE_TAP_DELETE);
      snprintf(buf, n, T(S_NOTE_DELETE_ALL_N), subs + 1);
      return buf;
  }
}

// Over the page, after it's drawn.
static void drawNoteMenu() {
  if (noteMenu < 0 || notesTyping) return;
  if (noteMenu >= (int)notesItems().size()) return void(noteMenu = -1);
  const NoteItem &it = notesItems()[noteMenu];
  int rows[NK_KINDS + 1], count = noteMenuRows(rows), x, y, w, h;
  char buf[40];
  noteMenuBox(count, x, y, w, h);
  canvas->fillRoundRect(x - 6, y - 6, w + 12, h + 12, 20, PAPER);  // clear of the page round it
  for (int k = 0; k < 3; k++) canvas->drawRoundRect(x + k, y + k, w - 2 * k, h - 2 * k, 14 - k, INK);
  text(x + 20, y + 35, &FreeSans12pt7b, fitted(&FreeSans12pt7b, it.text, w - 40).c_str());
  for (int i = 0; i < count; i++) {
    int top = y + NM_HEAD + i * NM_ROW;
    bool on = !noteMenuTypes && rows[i] == NM_DELETE && noteMenuDelete;
    if (on) canvas->fillRoundRect(x + 8, top + 4, w - 16, NM_ROW - 6, 10, INK);
    canvas->drawFastHLine(x + 3, top, w - 6, INK);
    if (noteMenuTypes) {
      kindIcon(rows[i], x + 20, top + 13, false, false);
      if (rows[i] == it.kind) pickMark(x + w - 48, top + 13, true);  // what it is now
    }
    canvas->setTextColor(on ? PAPER : INK);
    text(x + (noteMenuTypes ? 64 : 20), top + 36, &FreeSansBold12pt7b, noteMenuLabel(rows[i], buf, sizeof buf));
    canvas->setTextColor(INK);
  }
}

static void noteMenuOpen(int item, bool types) {
  noteMenu = item, noteMenuTypes = types, noteMenuDelete = noteDeleteArmed = false;
  render(false);
}

static void noteMenuClose() {
  noteMenu = -1;
  render(false);
}

static void noteMenuErase() {
  int item = noteMenu, stay = noteOpen == item ? notesParentOf(item) : noteOpen;  // the open one gone: its note, or the list
  if (stay > item) stay--;  // one item fewer before it (a note with subnotes is never deleted under an open one)
  notesDelete(item);
  noteOpen = stay;
  notesSay = T(S_NOTE_DELETED);
}

static void noteMenuTap(int x, int y) {
  if (noteMenu >= (int)notesItems().size()) return noteMenuClose();
  int rows[NK_KINDS + 1], count = noteMenuRows(rows), bx, by, w, h;
  noteMenuBox(count, bx, by, w, h);
  if (x < bx || x > bx + w || y < by || y > by + h) return noteMenuClose();  // off it
  if (y < by + NM_HEAD) return;
  int row = rows[min((y - by - NM_HEAD) / NM_ROW, count - 1)];
  if (noteMenuTypes) {
    if (row != notesItems()[noteMenu].kind) notesSetKind(noteMenu, row);
    return noteMenuClose();
  }
  switch (row) {
    case NM_EDIT:
      noteKbEdit = noteMenu, noteKbWas = notesItems()[noteMenu].text;
      noteKbParent = -1, noteKbGroup = false, noteMenu = -1;
      keyboardBegin(noteKb, noteKbWas, T(S_NOTE_EDIT), "", max(300, (int)noteKbWas.length()));
      notesTyping = true;
      return render(false);
    case NM_TYPE: return noteMenuOpen(noteMenu, true);
    case NM_DONE: notesToggle(noteMenu); break;
    default:
      if (!noteMenuDelete) {
        noteMenuDelete = true;
        return render(false);
      }
      noteMenuErase();
  }
  noteMenuClose();
}

// A finger resting at x, y. True: that opened an item's menu, and lifting it does nothing more.
static bool noteHold(int x, int y) {
  if (setupMode || revertNotice || screen != SCREEN_APP || app != APP_NOTES || notesTyping || notesSelecting || noteMenu >= 0 || noteJobPending()) return false;
  int item = -1;
  if (noteOpen >= 0) {
    if (y < BODY_Y + 10 || y >= H - NOTE_BUTTON_H - NOTE_LIFT) return false;
    item = noteOpen;
    if (noteSubRows && y >= noteSubTop && y < noteSubTop + noteSubRows * NOTE_ROW && noteSubRow[(y - noteSubTop) / NOTE_ROW] >= 0)
      item = noteSubRow[(y - noteSubTop) / NOTE_ROW];
  } else if (y >= NOTE_TOP && y < NOTE_TOP + NOTE_ROWS * NOTE_ROW) item = noteRowItem[(y - NOTE_TOP) / NOTE_ROW];
  if (item < 0) return false;  // no item there, or a stored recording
  Serial.printf("touch: held at %d, %d\n", x, y);
  noteMenuOpen(item, false);
  return true;
}
