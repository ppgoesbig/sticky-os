// Fork: Ask, a small AI chat on the same key and service as the notes
// (openai.api_key, ai.base_url, notes.ai_model).
//
//   hold OK, anywhere        Ask opens and listens until OK is let go (Settings > OK button)
//   the microphone button    listens until the screen is tapped again
//   the keyboard button      type a question
//   the + button             a new chat (the old one is forgotten)
//   a tap on the answer      its next page, when it has more than one
//
// The chat lives in RAM only: the last few questions and answers go with each
// new question, so "and tomorrow?" works. Asking to remember something
// ("remind me to call Sam") puts it on the Notes list too.
// askTyping is with the other apps' state in sticky-os.ino.

struct AskTurn {
  String q, a;
};
static std::vector<AskTurn> askTurns;  // oldest first
static const size_t ASK_KEEP = 6;      // turns kept, and sent with a question
static const int ASK_STRIP = 72;       // the bottom strip: the hint and the buttons
static bool askListening;              // the microphone is on: its button shows filled
static String askSay;                  // the strip's line: why it failed, "Cancelled."; empty: the hint
static int askPage, askPages = 1;      // the answer's page shown, and how many it had when drawn

static int askMicX() { return W - MIC_R - 24; }
static int askTypeX() { return W - 3 * MIC_R - 44; }
static int askNewX() { return W - 5 * MIC_R - 64; }

// A four-pointed star, the usual mark for AI.
static void sparkle(int cx, int cy, int r) {
  int w = max(2, r * 26 / 100);
  canvas->fillTriangle(cx, cy - r, cx - w, cy, cx + w, cy, INK);
  canvas->fillTriangle(cx, cy + r, cx - w, cy, cx + w, cy, INK);
  canvas->fillTriangle(cx - r, cy, cx, cy - w, cx, cy + w, INK);
  canvas->fillTriangle(cx + r, cy, cx, cy - w, cx, cy + w, INK);
}

static void askIcon(int cx, int cy, int s) {
  sparkle(cx - s * 8 / 100, cy + s * 8 / 100, s * 40 / 100);
  sparkle(cx + s * 32 / 100, cy - s * 30 / 100, s * 16 / 100);
}

// The answer as the fonts can draw it, its line breaks kept (textFold makes them spaces).
static String askFold(const String &s) {
  String out;
  int from = 0;
  while (from <= (int)s.length()) {
    int nl = s.indexOf('\n', from);
    if (nl < 0) nl = s.length();
    String part = textFold(s.substring(from, nl));
    part.trim();
    if (part.length()) out += (out.length() ? "\n" : "") + part;
    from = nl + 1;
  }
  return out;
}

// What the AI is told with each question: the time, the town, the chat so far.
static String askContext() {
  String c;
  if (timeKnown()) {
    time_t t = time(nullptr);
    char d[64];
    tStrftime(d, sizeof d, "%A %e %B %Y, %H:%M", localtime(&t));
    c += String("It is now ") + d + " where the person is.\n";
  }
  String place = cfg::str("weather.place");
  if (place.length()) c += "The person is in or near " + place + ".\n";
  if (askTurns.size()) {
    c += "The conversation so far:\n";
    for (const AskTurn &t : askTurns) c += "Person: " + t.q + "\nYou: " + t.a.substring(0, 800) + "\n";
  }
  return c;
}

static void askSend(int16_t *pcm, size_t samples, const String &typed) {
  String why;
  askPage = 0;
  if (!netUp()) {
    free(pcm);
    askSay = T(S_N_GAME_NO_WIFI);
  } else if (!notesStartAsk(pcm, samples, typed, askContext(), why)) askSay = why;
  else askSay = "";
  voiceBusy = notesBusy();
  render(false);
}

// Listening, from OK held (until it's let go) or the microphone button (until a tap).
static void askVoice(bool byTouch) {
  app = APP_ASK;
  screen = SCREEN_APP;
  askTyping = false;
  if (notesBusy()) {  // the last question (or note) is still on the network
    askSay = T(S_N_STILL_FINISHING);
    if (byTouch) waitForLift();
    render(false);
    return;
  }
  voiceBusy = true;  // no update check meanwhile
  askListening = true;
  listenHint = T(byTouch ? S_LISTEN_HINT : S_LISTEN_HINT_OK);
  render(false);
  int16_t *pcm = nullptr;
  micTapPhase = 0;
  size_t samples = byTouch ? micRecord(keepListeningTouch, &pcm) : micRecord([] { return digitalRead(PIN_BTN_OK) == LOW; }, &pcm);
  askListening = false;
  listenHint = nullptr;
  if (byTouch) waitForLift();
  beep(2000, 40);
  if (samples < 16000 / 2) {  // under half a second: a slip
    free(pcm);
    voiceBusy = notesBusy();
    askSay = samples ? T(S_TOO_SHORT_SENT) : micError();
    render(false);
    return;
  }
  askSend(pcm, samples, "");
}

static void askType() {
  keyboardBegin(noteKb, "", T(S_ASK_TYPE), T(S_ASK_TYPE_HINT), 300);
  askTyping = true;
  render(false);
}

static void askTypedResult(int r) {
  if (r == KB_CHANGED) return redrawSoon();
  if (r == KB_CANCEL) {
    askTyping = false;
    if (notesPending() && notesKind() == JOB_DICTATE) notesCancel();
    return render(false);
  }
  if (r != KB_DONE) return;
  if (notesBusy()) {  // dictation still on its way: keep what's typed
    noteKb.note = T(S_KB_STILL_SPEECH);
    return render(false);
  }
  askTyping = false;
  String typed = noteKb.text;
  typed.trim();
  if (!typed.length()) return render(false);
  askSend(nullptr, 0, typed);
}

// The answer is back (notesPoll), or why there's none.
static void askArrived(const String &say, const String &heard, const String &answer) {
  voiceBusy = notesBusy();
  if (say.length()) askSay = say;
  else {
    askTurns.push_back({textFold(heard), askFold(answer)});
    while (askTurns.size() > ASK_KEEP) askTurns.erase(askTurns.begin());
    askSay = "";
    askPage = 0;
  }
  if (screen == SCREEN_APP && app == APP_ASK) render(false);
}

static bool askThinking() { return notesPending() && notesJobIsAsk(notesKind()); }

static void askCancel() {
  notesCancel();
  askSay = T(S_CANCELLED);
  render(false);
}

static void askNewButton(int cx, int cy) {  // a circle with a plus: a new chat
  canvas->drawCircle(cx, cy, MIC_R, INK);
  canvas->drawCircle(cx, cy, MIC_R - 1, INK);
  canvas->fillRect(cx - 9, cy - 1, 19, 3, INK);
  canvas->fillRect(cx - 1, cy - 9, 3, 19, INK);
}

static void drawAsk() {
  if (askTyping) return keyboardDraw(noteKb, BODY_Y + 4);
  int stripY = H - ASK_STRIP, left = 30, width = W - 60;
  askPages = 1;
  if (askTurns.empty()) {
    int mid = BODY_Y + (stripY - BODY_Y) / 2;
    sparkle(W / 2, mid - 70, 34);
    textCentre(W / 2, mid + 10, &FreeSansBold24pt7b, T(S_ASK_EMPTY));
    textCentre(W / 2, mid + 52, &FreeSans12pt7b, fitted(&FreeSans12pt7b, T(S_ASK_EMPTY_HINT), width).c_str());
  } else {
    const AskTurn &turn = askTurns.back();
    // The question: bold, beside a bar, two lines at most.
    std::vector<String> q = wrapped(&FreeSansBold12pt7b, turn.q, width - 20);
    int nq = min<int>(2, q.size()), y = BODY_Y + 34;
    for (int i = 0; i < nq; i++) {
      String line = i == 1 && q.size() > 2 ? fitted(&FreeSansBold12pt7b, q[1] + " " + q[2], width - 20) : q[i];
      text(left + 18, y + 30 * i, &FreeSansBold12pt7b, line.c_str());
    }
    canvas->fillRect(left, y - 22, 5, 30 * nq - 2, INK);
    // The answer: 18 pt when it fits, else 12 pt, a page at a time.
    int top = y + 30 * (nq - 1) + 22, bottom = stripY - 8;
    const GFXfont *fonts[] = {&FreeSans18pt7b, &FreeSans12pt7b};
    const int lineH[] = {42, 31};
    std::vector<String> lines;
    int f = 0;
    for (; f < 2; f++) {
      lines.clear();
      int from = 0;
      while (from <= (int)turn.a.length()) {
        int nl = turn.a.indexOf('\n', from);
        if (nl < 0) nl = turn.a.length();
        for (const String &l : wrapped(fonts[f], turn.a.substring(from, nl), width)) lines.push_back(l);
        from = nl + 1;
      }
      if ((int)lines.size() * lineH[f] <= bottom - top) break;
    }
    if (f == 2) f = 1;
    int per = max(1, (bottom - top) / lineH[f]);
    askPages = max(1, ((int)lines.size() + per - 1) / per);
    if (askPage >= askPages) askPage = 0;
    for (int i = 0; i < per && askPage * per + i < (int)lines.size(); i++)
      text(left, top + lineH[f] * (i + 1) - 10, fonts[f], lines[askPage * per + i].c_str());
  }

  // The strip: the hint (or what went wrong), the page, and the buttons.
  canvas->drawFastHLine(30, stripY, W - 60, INK);
  int cy = stripY + ASK_STRIP / 2;
  micButton(askMicX(), cy, askListening);
  typeButton(askTypeX(), cy);
  int textEnd = askTypeX() - MIC_R - 20;
  if (!askTurns.empty()) {
    askNewButton(askNewX(), cy);
    textEnd = askNewX() - MIC_R - 20;
  }
  if (askPages > 1) {
    char page[24];
    snprintf(page, sizeof page, "%d / %d", askPage + 1, askPages);
    textRight(textEnd, cy + 8, &FreeSans12pt7b, page);
    textEnd -= textW(&FreeSans12pt7b, page) + 16;
  }
  String said = askSay.length() ? askSay : askTurns.empty() ? String() : String(T(S_ASK_HINT));
  if (!said.length()) return;
  if (textW(&FreeSans12pt7b, said.c_str()) <= textEnd - 30) return text(30, cy + 8, &FreeSans12pt7b, said.c_str());
  std::vector<String> l = wrapped(&FreeSans9pt7b, said, textEnd - 30);
  for (size_t i = 0; i < l.size() && i < 2; i++) {
    String line = i == 1 && l.size() > 2 ? fitted(&FreeSans9pt7b, l[1] + " " + l[2], textEnd - 30) : l[i];
    text(30, cy - 4 + 22 * i, &FreeSans9pt7b, line.c_str());
  }
}

static void askTap(int x, int y) {
  if (askTyping) return askTypedResult(keyboardTap(noteKb, x, y));
  if (askThinking()) return askCancel();  // the Thinking card says "tap to cancel"
  if (y > H - ASK_STRIP - 6) {
    if (abs(x - askMicX()) <= MIC_R + 12) return askVoice(true);
    if (abs(x - askTypeX()) <= MIC_R + 12) return askType();
    if (!askTurns.empty() && abs(x - askNewX()) <= MIC_R + 12) {
      askTurns.clear();
      askPage = 0;
      askSay = "";
      return render(false);
    }
    return;
  }
  if (askPages > 1) {
    askPage = (askPage + 1) % askPages;
    render(false);
  }
}

// OK pressed in Ask (with OK set to the app's action, or while typing or thinking).
static void askOk() {
  if (askTyping) return askTypedResult(KB_DONE);
  if (askThinking()) return askCancel();
  if (askPages > 1) askPage = (askPage + 1) % askPages;
  render(false);
}
