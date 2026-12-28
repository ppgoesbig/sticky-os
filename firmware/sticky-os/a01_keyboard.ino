// Part of sticky-os.ino, split out by the fork to keep files readable: The on-screen keyboard.
// Arduino joins the sketch's .ino files in name order after sticky-os.ino, so the
// a01_ ... a11_ prefixes keep the original order (and everything declared above).

// ---------------------------------------------------------------- the on-screen keyboard

// Typing on e-paper: a refresh takes 0.6 s and blocks, so a key doesn't
// redraw at once. It marks the screen, and loop() draws it once the taps
// stop for a moment (REDRAW_AFTER_MS), so quick typing isn't lost.
static const uint32_t REDRAW_AFTER_MS = 350;
static bool keyboardShown;     // the picture on screen has a keyboard: taps may come quickly
static bool redrawDue;         // typed since the last redraw
static uint32_t redrawAskedAt;
static void redrawSoon() {
  redrawDue = true;
  redrawAskedAt = millis();
}

// Recording started by a tap stops at the next tap (or a press of OK).
static int micTapPhase;  // 0: the starting finger is still down, 1: lifted, so the next touch stops it
static bool keepListeningTouch() {
  if (digitalRead(PIN_BTN_OK) == LOW) return false;
  GTPoint points[GT911::kMaxTouchPoints];
  int8_t count = touch.read_points(points);
  if (count == 0) micTapPhase = 1;
  else if (count > 0 && micTapPhase == 1) return false;
  return true;
}

// The finger that stopped a recording is still down: let it lift, so it isn't also taken as a tap.
static void waitForLift() {
  GTPoint points[GT911::kMaxTouchPoints];
  for (uint32_t t = millis(); millis() - t < 1500 && touch.read_points(points) != 0;) delay(20);
  okPresses = 0;
}

// A microphone, about 22 x 32 around cx, cy.
static void micGlyph(int cx, int cy, uint16_t fg) {
  canvas->fillRoundRect(cx - 6, cy - 15, 12, 20, 6, fg);  // the capsule
  for (int k = 0; k < 2; k++) {
    canvas->drawCircleHelper(cx, cy - 2 + k, 10, 4 | 8, fg);  // the cradle, lower half
    canvas->drawFastVLine(cx - 10 + k, cy - 6, 5, fg);
    canvas->drawFastVLine(cx + 9 + k, cy - 6, 5, fg);
  }
  canvas->fillRect(cx - 1, cy + 8, 3, 6, fg);  // the stand
  canvas->fillRect(cx - 7, cy + 13, 15, 3, fg);
}

// A small keyboard, about 32 x 22 around cx, cy.
static void keyboardGlyph(int cx, int cy, uint16_t fg) {
  canvas->drawRoundRect(cx - 16, cy - 11, 32, 22, 4, fg);
  canvas->drawRoundRect(cx - 15, cy - 10, 30, 20, 3, fg);
  for (int r = 0; r < 2; r++)
    for (int c = 0; c < 5; c++) canvas->fillRect(cx - 11 + c * 5, cy - 6 + r * 5, 3, 3, fg);
  canvas->fillRect(cx - 7, cy + 5, 14, 2, fg);  // the space bar
}

enum KeyCode { K_SHIFT = 1, K_BACK, K_LAYER, K_MIC, K_DONE, K_MORE, K_ACCENTS, K_GLOBE };
// The other keys' codes are the characters they type (Unicode code points).

static int keyRowPitch() { return TALL ? 80 : 68; }
static const int KB_NOTE_H = 26;  // a line above the keys for what the microphone says
// The keys and the line above them, from the bottom of the screen up.
static int keyboardHeight() { return KB_NOTE_H + 4 * keyRowPitch() + 2; }

// The letters for the board's language: three rows, and the accented letters
// of its own page (the key left of "." opens it; its label is the first two).
// Russian has its own letters, and a globe key for the Latin ones.
static const KbLetters KB_LATIN = {{"qwertyuiop", "asdfghjkl", "zxcvbnm"}, ""};
static const KbLetters KB_GERMAN = {{"qwertzuiop", "asdfghjkl", "yxcvbnm"}, "äöüß"};
static const KbLetters KB_CYRILLIC = {{"йцукенгшщзхъ", "фывапролджэ", "ячсмитьбюё"}, ""};
static const char *const KB_ACCENTS[LANG_COUNT] = {
    "",                     // English
    "áéíóúñü¿¡",            // Spanish
    "áàâãçéêíóôõú",         // Portuguese
    "àâæçéèêëîïôœùûüÿ«»",   // French
    "äöüß",                 // German
    "àèéìíòóùú",            // Italian
    "",                     // Russian: its own letters
    "çğıöşü",               // Turkish
    "ąćęłńóśźż",            // Polish
    "ăâîșț„”",              // Romanian
};
static bool kbCyrillic(const Keyboard &kb) { return i18nLang() == L_RU && !kb.alt; }
static const char *kbAccents() { return i18nLang() == L_DE ? KB_GERMAN.accents : KB_ACCENTS[i18nLang()]; }
static const char *const *kbLetterRows(const Keyboard &kb) { return (kbCyrillic(kb) ? KB_CYRILLIC : i18nLang() == L_DE ? KB_GERMAN : KB_LATIN).rows; }

// A row's characters as code points; returns how many.
static int kbRow(const char *row, uint16_t *out, int max) {
  int n = 0;
  for (int i = 0; row[i] && n < max;) out[n++] = utf8Next(row, i);
  return n;
}

// Where every key is for the layer on show; keysY is the top of the first row.
// The three rows of characters share a grid as wide as the longest row (ten
// keys for QWERTY, twelve for Russian), each row centred, shift and delete
// at the ends of the third. Then the bottom row, in twentieths of the width:
// ?123, the microphone, ",", space, the accents or globe key (when the
// language has one), "." and Done. Between the layers every printable ASCII
// character is there, which a WiFi password may use.
static const int KB_MAX_KEYS = 48;
static int keyboardKeys(const Keyboard &kb, int keysY, KeyBox *out) {
  static const char *const SYMBOLS[] = {"1234567890", "@#&-+()/:", "?!'\";%*"};
  static const char *const MORE[] = {"[]{}<>^~|\\", "*$_=`@#&+", "-()/:;%"};
  const int M = 2, GAP = 5, pitch = keyRowPitch(), kh = pitch - 8;
  uint16_t rows[3][16];  // code points (all below U+FFFF); a small stack: this runs inside the drawing
  int len[3] = {0, 0, 0};
  if (kb.layer == 3) {  // the accented letters, ten a row, the rest between shift and delete
    uint16_t all[30];
    int n = kbRow(kbAccents(), all, 30);
    for (int k = 0; k < n; k++) {
      int r = k < 10 ? 0 : k < 20 ? 1 : 2;
      rows[r][len[r]++] = all[k];
    }
  } else {
    const char *const *src = kb.layer == 2 ? MORE : kb.layer == 1 ? SYMBOLS : kbLetterRows(kb);
    for (int r = 0; r < 3; r++) len[r] = kbRow(src[r], rows[r], 16);
  }
  int cols = max(10, max(len[0], max(len[1], len[2] + 2)));
  int n = 0;
  auto px = [&](int half, int halves) { return M + half * (W - 2 * M) / halves; };
  auto add = [&](int row, int from, int to, int halves, int code) {
    if (n >= KB_MAX_KEYS) return;
    KeyBox &k = out[n++];
    k.x = px(from, halves) + GAP / 2;
    k.w = px(to, halves) - px(from, halves) - GAP;
    k.y = keysY + row * pitch;
    k.h = kh;
    k.code = code;
  };
  const int H2 = 2 * cols;  // the grid in half keys
  for (int r = 0; r < 2; r++)
    for (int i = 0; i < len[r]; i++) add(r, cols - len[r] + 2 * i, cols - len[r] + 2 * i + 2, H2, rows[r][i]);
  int side = min(3, cols - len[2]);
  add(2, 0, side, H2, kb.layer == 1 || kb.layer == 2 ? K_MORE : K_SHIFT);
  for (int i = 0; i < len[2]; i++) add(2, cols - len[2] + 2 * i, cols - len[2] + 2 * i + 2, H2, rows[2][i]);
  add(2, H2 - side, H2, H2, K_BACK);
  int extra = i18nLang() == L_RU ? K_GLOBE : *kbAccents() ? K_ACCENTS : 0;
  add(3, 0, 3, 20, K_LAYER);
  add(3, 3, 5, 20, kb.masked ? '_' : K_MIC);  // no dictating a password
  add(3, 5, 7, 20, ',');
  add(3, 7, extra ? 12 : 14, 20, ' ');
  if (extra) add(3, 12, 14, 20, extra);
  add(3, 14, 16, 20, '.');
  add(3, 16, 20, 20, K_DONE);
  return n;
}

// A small globe: the keyboard's other alphabet.
static void globeGlyph(int cx, int cy, uint16_t fg) {
  for (int k = 0; k < 2; k++) canvas->drawCircle(cx, cy, 13 - k, fg);
  canvas->drawEllipse(cx, cy, 5, 12, fg);
  canvas->drawFastHLine(cx - 12, cy, 25, fg);
  canvas->drawFastHLine(cx - 10, cy - 6, 21, fg);
  canvas->drawFastHLine(cx - 10, cy + 6, 21, fg);
}

// Starts the keyboard on `typed`; a new sentence starts with a capital.
// Fork: not named `text`: arduino-cli 1.6 takes a function's name after & (text() here) for the
// place where its prototypes go, which put them above the types they need (Keyboard, ListRow...).
static void keyboardBegin(Keyboard &kb, const String &typed, const char *label, const char *hint, int maxLen) {
  kb.text = typed;
  kb.label = label;
  kb.hint = hint;
  kb.note = "";
  kb.layer = 0;
  kb.alt = false;
  kb.shift = typed.length() ? 0 : 1;
  kb.shiftAt = 0;
  kb.erased = false;
  kb.maxLen = maxLen;
  kb.listening = false;
  kb.labelTop = -1;
  kb.masked = kb.reveal = false;
}

// For a password: dots, a Show key, no capitals unless asked for.
static void keyboardSecret(Keyboard &kb) {
  kb.masked = true;
  kb.alt = true;  // a password: the Latin letters first, also in Russian
  kb.reveal = false;
  kb.shift = 0;
}

// Capital after the start or the end of a sentence (caps lock stays as it is).
static void keyboardAutoShift(Keyboard &kb) {
  if (kb.shift == 2 || kb.masked) return;
  String t = kb.text;
  kb.shift = !t.length() || t.endsWith(". ") || t.endsWith("? ") || t.endsWith("! ") ? 1 : 0;
  kb.shiftAt = 0;
}

// The text field: the words wrapped, the last lines when they're long, and a
// cursor at the end. An empty field shows the hint.
static void keyboardField(Keyboard &kb, int x, int y, int w, int h) {
  canvas->drawRoundRect(x, y, w, h, 10, INK);
  canvas->drawRoundRect(x + 1, y + 1, w - 2, h - 2, 9, INK);
  const GFXfont *f = &FreeSans12pt7b;
  const int LINE = 30, tx = x + 14, tw = w - 32;
  int maxLines = max(1, (h - 10) / LINE), top = maxLines == 1 ? y + (h - LINE) / 2 : y + 6;
  if (kb.masked && !kb.reveal) {  // a dot for each character, the last lines when they're long
    const int DOT = 18, perLine = max(1, (tw - 8) / DOT);
    int n = kb.text.length(), lines = max(1, (n + perLine - 1) / perLine), first = max(0, lines - maxLines);
    int baseline = top + 21, cx = tx;
    for (int i = first * perLine; i < n; i++) {
      int row = i / perLine - first, col = i % perLine;
      baseline = top + row * LINE + 21;
      canvas->fillCircle(tx + col * DOT + 6, baseline - 7, 6, INK);
      cx = tx + (col + 1) * DOT;
    }
    if (!n) text(tx + 8, baseline, f, fitted(f, kb.hint, tw - 8).c_str());
    canvas->fillRect(cx, baseline - 19, 3, 25, INK);
    return;
  }
  std::vector<String> lines = wrapped(f, kb.text, tw);
  if (kb.text.endsWith(" ") && lines.size()) lines.back() += " ";  // so the cursor sits after the space
  if (lines.empty()) lines.push_back("");
  int first = max(0, (int)lines.size() - maxLines);
  int baseline = top;
  for (int i = first; i < (int)lines.size(); i++) {
    baseline = top + (i - first) * LINE + 21;
    text(tx, baseline, f, lines[i].c_str());
  }
  int cx = canvas->getCursorX() + 1;
  if (!kb.text.length()) {
    cx = tx;
    text(tx + 8, baseline, f, fitted(f, kb.hint, tw - 8).c_str());
  }
  canvas->fillRect(cx, baseline - 19, 3, 25, INK);
}

static void keyLabel(int cx, int cy, const GFXfont *f, const char *s, int lift) { textCentre(cx, cy + lift, f, s); }

// The keys, with the microphone's line above them. Shift (and caps lock),
// the microphone while it listens, and Done are filled.
static void keyboardDrawKeys(Keyboard &kb, int top) {
  keyboardShown = true;
  catchTaps = typingOn;  // fork: keys tapped during this refresh count too
  if (kb.note.length()) text(12, top + 19, &FreeSansBold9pt7b, fitted(&FreeSansBold9pt7b, kb.note, W - 24).c_str());
  kb.keysTop = top + KB_NOTE_H;
  KeyBox keys[KB_MAX_KEYS];
  int n = keyboardKeys(kb, kb.keysTop, keys);
  for (int i = 0; i < n; i++) {
    const KeyBox &k = keys[i];
    bool filled = (k.code == K_SHIFT && kb.shift) || k.code == K_DONE || (k.code == K_MIC && kb.listening);
    if (filled) canvas->fillRoundRect(k.x, k.y, k.w, k.h, 8, INK);
    else {
      canvas->drawRoundRect(k.x, k.y, k.w, k.h, 8, INK);
      canvas->drawFastHLine(k.x + 6, k.y + k.h, k.w - 12, INK);  // a key's shadow
      canvas->drawFastHLine(k.x + 8, k.y + k.h + 1, k.w - 16, INK);
    }
    uint16_t fg = filled ? PAPER : INK;
    canvas->setTextColor(fg);
    int cx = k.x + k.w / 2, cy = k.y + k.h / 2;
    switch (k.code) {
      case K_SHIFT:
        canvas->fillTriangle(cx - 12, cy + 1, cx, cy - 13, cx + 12, cy + 1, fg);
        canvas->fillRect(cx - 5, cy, 11, 10, fg);
        if (kb.shift == 2) canvas->fillRect(cx - 9, cy + 14, 19, 3, fg);
        break;
      case K_BACK:
        for (int t = 0; t < 2; t++) {
          canvas->drawLine(cx - 17 + t, cy, cx - 8 + t, cy - 11, fg);
          canvas->drawLine(cx - 17 + t, cy, cx - 8 + t, cy + 11, fg);
        }
        canvas->drawFastHLine(cx - 8, cy - 11, 24, fg);
        canvas->drawFastHLine(cx - 8, cy - 10, 24, fg);
        canvas->drawFastHLine(cx - 8, cy + 10, 24, fg);
        canvas->drawFastHLine(cx - 8, cy + 11, 24, fg);
        canvas->drawFastVLine(cx + 15, cy - 11, 23, fg);
        canvas->drawFastVLine(cx + 14, cy - 11, 23, fg);
        for (int t = 0; t < 2; t++) {
          canvas->drawLine(cx - 2 + t, cy - 5, cx + 8 + t, cy + 5, fg);
          canvas->drawLine(cx + 8 + t, cy - 5, cx - 2 + t, cy + 5, fg);
        }
        break;
      case K_LAYER: keyLabel(cx, cy, &FreeSansBold12pt7b, kb.layer == 1 || kb.layer == 2 ? T(S_KB_ABC) : "?123", 8); break;
      case K_MORE: keyLabel(cx, cy, &FreeSansBold12pt7b, kb.layer == 2 ? "?123" : "=\\<", 8); break;
      case K_GLOBE: globeGlyph(cx, cy, fg); break;
      case K_ACCENTS: {  // the first two accented letters, or back to abc
        String label;
        if (kb.layer == 3) label = "abc";
        else {
          const char *a = kbAccents();
          int i = 0;
          utf8Next(a, i);
          utf8Next(a, i);
          label = String(a).substring(0, i);
        }
        keyLabel(cx, cy, &FreeSansBold12pt7b, label.c_str(), 7);
        break;
      }
      case K_MIC: micGlyph(cx, cy, fg); break;
      case K_DONE: {  // the smaller type before cutting a longer word ("Готово" upright)
        const GFXfont *df = textW(&FreeSansBold12pt7b, T(S_KB_DONE)) <= k.w - 10 ? &FreeSansBold12pt7b : &FreeSansBold9pt7b;
        keyLabel(cx, cy, df, fitted(df, T(S_KB_DONE), k.w - 8).c_str(), df == &FreeSansBold9pt7b ? 6 : 8);
        break;
      }
      case ' ': keyLabel(cx, cy, &FreeSans9pt7b, fitted(&FreeSans9pt7b, T(S_KB_SPACE), k.w - 10).c_str(), 5); break;
      default: {
        uint32_t c = kb.shift ? cpUpper(k.code, i18nLang() == L_TR) : k.code;
        String s;
        utf8Append(s, c);
        bool lower = c >= 'a' && c <= 'z';
        keyLabel(cx, cy, &FreeSans18pt7b, s.c_str(), lower ? 7 : 12);
      }
    }
    canvas->setTextColor(INK);
  }
}

// The whole keyboard on its own: a label with Cancel (and Show / Hide for a
// password), the field, the keys.
static void keyboardDraw(Keyboard &kb, int top) {
  kb.labelTop = top;
  const GFXfont *bf = &FreeSansBold12pt7b;
  // Cancel, and Show / Hide, as wide as their words need (the wider of Show and Hide, so it doesn't jump).
  int cw = constrain(textW(bf, T(S_KB_CANCEL)) + 28, 112, 170);
  int sw = constrain(max(textW(bf, T(S_KB_SHOW)), textW(bf, T(S_KB_HIDE))) + 28, 102, 160);
  kb.cancelX = W - 12 - cw, kb.showX = kb.masked ? kb.cancelX - 12 - sw : kb.cancelX;
  text(16, top + 32, bf, fitted(bf, kb.label, kb.showX - 30).c_str());
  canvas->drawRoundRect(kb.cancelX, top + 6, cw, 40, 20, INK);
  canvas->drawRoundRect(kb.cancelX + 1, top + 7, cw - 2, 38, 19, INK);
  textCentre(kb.cancelX + cw / 2, top + 33, bf, fitted(bf, T(S_KB_CANCEL), cw - 12).c_str());
  if (kb.masked) {
    canvas->drawRoundRect(kb.showX, top + 6, sw, 40, 20, INK);
    canvas->drawRoundRect(kb.showX + 1, top + 7, sw - 2, 38, 19, INK);
    textCentre(kb.showX + sw / 2, top + 33, bf, fitted(bf, T(kb.reveal ? S_KB_HIDE : S_KB_SHOW), sw - 12).c_str());
  }
  int keysAt = H - keyboardHeight(), fieldY = top + 54;
  int fieldH = constrain(keysAt - fieldY - 4, 52, 4 * 30 + 12);
  keyboardField(kb, 12, fieldY, W - 24, fieldH);
  keyboardDrawKeys(kb, keysAt);
}

// Speaks into the field: tap the microphone, speak, tap again to stop.
static void keyboardDictate(Keyboard &kb) {
  kb.listening = true;
  kb.note = T(S_KB_LISTENING);
  listenHint = T(S_LISTEN_HINT);
  render(false);
  int16_t *pcm = nullptr;
  micTapPhase = 0;
  size_t samples = voiceRecord(keepListeningTouch, &pcm);
  kb.listening = false;
  listenHint = nullptr;
  waitForLift();
  voiceNotes++;
  if (samples < 16000 / 2) {
    free(pcm);
    kb.note = samples ? T(S_KB_TOO_SHORT) : micError();
    render(false);
    return;
  }
  // On the notes task; the loop puts the words in the field (notesPoll). Only Notes' keyboard has a microphone.
  String why;
  if (!netUp()) free(pcm), kb.note = T(S_NO_WIFI_SPEECH);
  else if (&kb != &noteKb) free(pcm), kb.note = "";
  else if (!notesStart(JOB_DICTATE, pcm, samples, "", why)) kb.note = why;
  else kb.note = T(S_KB_TRANSCRIBING);
  render(false);
}

// Fork: the key a tap is for (-1: none). In English the letters likely to come
// next reach a little further (kbpredict.h). Not in a password, on the other
// layers, or right after a backspace, when a guess may be what went wrong.
static int keyboardPick(const Keyboard &kb, const KeyBox *keys, int n, int x, int y) {
  if (kb.masked || kb.layer || kb.erased || i18nLang() != L_EN) return kbpredict::nearest(keys, n, x, y);
  int len = kb.text.length();
  return kbpredict::pick(keys, n, x, y, len > 1 ? kb.text[len - 2] : 0, len ? kb.text[len - 1] : 0);
}

// A tap on the keyboard (the nearest key counts, so a tap between two isn't lost).
static int keyboardTap(Keyboard &kb, int x, int y) {
  if (kb.labelTop >= 0 && y >= kb.labelTop && y < kb.labelTop + 52 && x > kb.cancelX - 16) return KB_CANCEL;
  if (kb.masked && kb.labelTop >= 0 && y >= kb.labelTop && y < kb.labelTop + 52 && x > kb.showX - 8) {
    kb.reveal = !kb.reveal;
    return KB_CHANGED;
  }
  if (y < kb.keysTop - 8) return KB_NONE;
  KeyBox keys[KB_MAX_KEYS];
  int n = keyboardKeys(kb, kb.keysTop, keys), best = keyboardPick(kb, keys, n, x, y);
  if (best < 0) return KB_NONE;
  int code = keys[best].code;
  kb.erased = code == K_BACK;
  if (code != K_MIC) kb.note = "";
  switch (code) {
    case K_SHIFT:
      if (kb.shift == 2) kb.shift = 0;
      else if (kb.shift == 1) kb.shift = kb.shiftAt && millis() - kb.shiftAt < 450 ? 2 : 0;
      else kb.shift = 1;
      kb.shiftAt = millis();
      return KB_CHANGED;
    case K_BACK:
      if (!kb.text.length()) return KB_NONE;
      {  // a whole UTF-8 character
        int i = kb.text.length() - 1;
        while (i > 0 && (kb.text[i] & 0xC0) == 0x80) i--;
        kb.text.remove(i);
      }
      keyboardAutoShift(kb);
      return KB_CHANGED;
    case K_LAYER: kb.layer = kb.layer == 1 || kb.layer == 2 ? 0 : 1; return KB_CHANGED;
    case K_MORE: kb.layer = kb.layer == 2 ? 1 : 2; return KB_CHANGED;
    case K_ACCENTS: kb.layer = kb.layer == 3 ? 0 : 3; return KB_CHANGED;
    case K_GLOBE: kb.alt = !kb.alt, kb.layer = 0; return KB_CHANGED;
    case K_MIC: keyboardDictate(kb); return KB_NONE;  // it has drawn itself
    case K_DONE: return KB_DONE;
  }
  if (utf8Count(kb.text.c_str()) >= kb.maxLen) return KB_NONE;
  uint32_t c = kb.shift ? cpUpper(code, i18nLang() == L_TR) : code;
  utf8Append(kb.text, c);
  if (kb.shift == 1) kb.shift = 0;
  if (c == ' ') {
    if (kb.layer) kb.layer = 0;  // after a space, back to the letters (from the accents too)
    keyboardAutoShift(kb);
  }
  return KB_CHANGED;
}
