// Part of sticky-os.ino, split out by the fork to keep files readable: The Quote app.
// Arduino joins the sketch's .ino files in name order after sticky-os.ino, so the
// a01_ ... a11_ prefixes keep the original order (and everything declared above).

// ---------------------------------------------------------------- quote of the day

// Today's quote from ZenQuotes, kept in /quote.txt (quotes.h): fetched once
// a day, the first time after local midnight that the app is on the home
// screen and the board is online. "New quote" (or OK) asks for a random one.
// Without WiFi, with quotes.online off, or when ZenQuotes asks for a pause,
// the board's own list stands in, and a quiet line says so.
static Quote quoteNow;               // on screen
static bool quoteNowToday;           // quoteNow is the day's quote (not one asked for)
static String quoteNote;             // the quiet line: why this one is from the board's list
static Quote quoteCache;             // what /quote.txt holds (read once)
static bool quoteCacheRead;
static bool quoteFetching;           // a random one is on its way: the button says so
static uint32_t quoteAskedAt;        // millis() of the last request: 5 in 30 s at most
static uint32_t quoteLimitedUntil;   // ZenQuotes said "too many requests": none before this
static uint32_t quoteTodayAt;        // after a failure, today's isn't asked for again before this
static uint8_t quoteTodayFails;
static volatile bool quoteAskToday, quoteAskRandom, quoteGotReady;  // loop -> network task -> loop
static Quote quoteGot;               // the network task's answer, under dataLock
static uint8_t quoteGotKind;
static bool quoteGotToday;
static String quoteGotError;
static const uint32_t QUOTE_GAP_MS = 7000;  // one request in 7 s keeps under 5 in 30 s
static uint32_t backoffMs(uint8_t fails);  // the network task's: 1, 2, 4 ... 30 minutes

static bool quotesOnline() { return cfg::flag("quotes.online") && !demoMode; }
static void quoteReset() {
  if (!quoteFetching) quoteNow = Quote();
}
static long quoteToday() { return timeKnown() ? localDate(time(nullptr)) : 0; }

// The day's quote: the ZenQuote kept for today, else the board's own for the date.
static Quote todaysQuote(long today) {
  if (!quoteCacheRead) {
    quoteCacheRead = true;
    if (!quoteLoadCache(quoteCache)) quoteCache = Quote();
  }
  if (!demoMode && today && quoteCache.date == today && quoteCache.text.length()) return quoteCache;
  return today ? quoteOfflineForDay(today) : quoteOffline(0);
}

// The loop, at the app's start and once a minute: the day's quote on screen
// after midnight, and today's fetched once (when the app is on the home screen).
// True when what's on screen changed.
static bool quoteRefresh() {
  long today = quoteToday();
  bool changed = false;
  Quote t = todaysQuote(today);
  if (!quoteNow.text.length() || (quoteNowToday && (quoteNow.text != t.text || quoteNow.date != t.date)) || (quoteNow.date && quoteNow.date != today)) {
    quoteNow = t;
    quoteNowToday = true;
    quoteNote = "";
    changed = true;
  }
  if (!today || demoMode || !quotesOnline() || !appShown(APP_QUOTE) || quoteCache.date == today) return changed;
  if (!netUp()) {
    if (quoteNowToday && quoteNote != T(S_QUOTE_NO_WIFI)) quoteNote = T(S_QUOTE_NO_WIFI), changed = true;
    return changed;
  }
  bool waiting = quoteAskToday || quoteAskRandom || (int32_t)(millis() - quoteTodayAt) < 0 || (int32_t)(millis() - quoteLimitedUntil) < 0 ||
                 (quoteAskedAt && millis() - quoteAskedAt < QUOTE_GAP_MS);
  if (!waiting) {
    quoteAskedAt = millis();
    quoteAskToday = true;  // the network task fetches it and raises fetchDone
  }
  return changed;
}

// "New quote" and OK: a random one from ZenQuotes, or from the board's list.
static void quoteNew() {
  quoteRefresh();
  bool online = quotesOnline() && netUp();
  bool limited = (int32_t)(millis() - quoteLimitedUntil) < 0, tooSoon = quoteAskedAt && millis() - quoteAskedAt < QUOTE_GAP_MS;
  if (quoteFetching) return;
  if (online && !limited && !tooSoon && !quoteAskToday) {
    quoteAskedAt = millis();
    quoteFetching = quoteAskRandom = true;
    return render(false);  // the button says "Fetching..."
  }
  quoteNow = quoteOfflineRandom(quoteNow.text);
  quoteNow.date = quoteToday();
  quoteNowToday = false;
  quoteNote = !quotesOnline()      ? ""
              : !netUp()           ? T(S_QUOTE_NO_WIFI)
              : limited || tooSoon ? T(S_QUOTE_PAUSE)
                                   : "";
  render(false);
}

// The network task's answer, applied on the loop (the cache is written here).
static void quotePoll() {
  if (!quoteGotReady) return;
  xSemaphoreTake(dataLock, portMAX_DELAY);
  Quote got = quoteGot;
  uint8_t kind = quoteGotKind;
  bool today = quoteGotToday;
  String error = quoteGotError;
  quoteGotReady = false;
  xSemaphoreGive(dataLock);
  if (kind == QUOTE_LIMITED) quoteLimitedUntil = millis() + 30000;
  if (today) {
    if (kind == QUOTE_GOT) {
      quoteCache = got;
      quoteCacheRead = true;
      quoteSaveCache(got);
      quoteTodayFails = 0;
      if (quoteNowToday) quoteNow = got, quoteNote = "";
    } else {
      quoteTodayFails = min<uint8_t>(quoteTodayFails + 1, 6);
      quoteTodayAt = millis() + (kind == QUOTE_LIMITED ? 60000 : backoffMs(quoteTodayFails));
      if (quoteNowToday && kind == QUOTE_FAILED) quoteNote = error;
    }
  } else {
    quoteFetching = false;
    if (kind == QUOTE_GOT) quoteNow = got, quoteNowToday = false, quoteNote = "";
    else {
      quoteNow = quoteOfflineRandom(quoteNow.text);
      quoteNow.date = quoteToday();
      quoteNowToday = false;
      quoteNote = kind == QUOTE_LIMITED ? String(T(S_QUOTE_PAUSE)) : error;
    }
  }
  Serial.printf("quote: %s, %s: %s (%s)\n", today ? "today's" : "a new one", kind == QUOTE_GOT ? "from ZenQuotes" : kind == QUOTE_LIMITED ? "rate limited" : "failed",
                quoteNow.text.substring(0, 60).c_str(), quoteNow.author.c_str());
  if (screen == SCREEN_APP && app == APP_QUOTE) render(false);
}

// An AI job (a voice or typed note, a recipe, a quiz or a scene) is on the
// network: one TLS session at a time (each takes 40-50 KB of internal RAM),
// so the network task's own fetches wait for it.
static bool aiOnNetwork() { return voiceBusy || notesBusy(); }

// On the network task: a quote asked for, between other fetches.
static void serviceQuote() {
  if (!quoteAskToday && !quoteAskRandom) return;
  if (aiOnNetwork()) return;  // asked again once the AI's answer is in
  bool today = quoteAskToday;
  Quote q;
  String error;
  uint8_t kind = fetchQuote(today, q, error);
  xSemaphoreTake(dataLock, portMAX_DELAY);
  quoteGot = q;
  quoteGotKind = kind;
  quoteGotToday = today;
  quoteGotError = error;
  quoteGotReady = true;
  xSemaphoreGive(dataLock);
  if (today) quoteAskToday = false;
  else quoteAskRandom = false;
}

// An opening quote mark, shaped like a 6: its dot at x, y, radius r.
static void quoteMark(int x, int y, int r, uint16_t c) {
  canvas->fillCircle(x, y, r, c);
  canvas->fillTriangle(x - r, y, x - r * 2 / 10, y - r * 9 / 10, x + r * 7 / 10, y - r * 26 / 10, c);
  canvas->fillTriangle(x - r, y, x - r * 9 / 10, y - r * 9 / 10, x + r * 7 / 10, y - r * 26 / 10, c);
}
static void quoteMarks(int x, int y, int r, uint16_t c) {  // the pair, the first dot at x, y
  quoteMark(x, y, r, c);
  quoteMark(x + r * 27 / 10, y, r, c);
}

static int quoteButtonX, quoteButtonY, quoteButtonW;
static const int QUOTE_BUTTON_H = 58;

static const char *const ZENQUOTES_CREDIT = "Inspirational quotes provided by ZenQuotes API, zenquotes.io";

// Normal: the heading, the words, the author, then where it's from and New
// quote. Full screen (a double tap): only the words, larger (up to 40 pt),
// and the author; a quote from ZenQuotes keeps its credit, small, at the foot
// (their free API asks for it).
static void drawQuote() {
  quoteRefresh();
  const Quote &q = quoteNow;
  bool full = fullScreenOn();
  char line[64];
  int bottom, top;
  if (full) {
    quoteButtonX = quoteButtonY = 10000, quoteButtonW = 0;  // no button to tap
    bottom = H - 24;
    if (q.from != QUOTE_OFFLINE) {
      std::vector<String> foot = wrapped(&FreeSans9pt7b, ZENQUOTES_CREDIT, W - 48);
      for (size_t i = 0; i < foot.size(); i++) textCentre(W / 2, H - 14 - (foot.size() - 1 - i) * 20, &FreeSans9pt7b, foot[i].c_str());
      bottom = H - 14 - foot.size() * 20 - 16;
    }
    top = TALL ? 40 : 24;
  } else {
    // The foot: where it's from (the attribution ZenQuotes asks for), and the button.
    quoteButtonW = TALL ? W - 48 : 220;
    quoteButtonX = TALL ? 24 : W - quoteButtonW - 24;
    quoteButtonY = H - QUOTE_BUTTON_H - 16;
    pillButton(quoteButtonX, quoteButtonY, quoteButtonW, QUOTE_BUTTON_H, T(quoteFetching ? S_QUOTE_FETCHING : S_QUOTE_NEW), !quoteFetching, &FreeSansBold12pt7b);
    String source = q.from == QUOTE_OFFLINE ? String(T(S_QUOTE_OWN_LIST)) + (quoteNote.length() ? " " + quoteNote : String())
                                            : String(ZENQUOTES_CREDIT);
    int footW = TALL ? W - 48 : quoteButtonX - 48, footY = TALL ? quoteButtonY - 14 : quoteButtonY + 22;
    std::vector<String> foot = wrapped(&FreeSans9pt7b, source, footW);
    if (quoteNote.length() && q.from != QUOTE_OFFLINE)
      for (const String &l : wrapped(&FreeSans9pt7b, quoteNote, footW)) foot.push_back(l);
    if (!settings.fullTried && foot.size() < 3) foot.push_back(T(S_QUOTE_DOUBLE_TAP));  // until it's been used once
    if (foot.size() > 3) foot.resize(3);
    if (TALL) footY -= (foot.size() - 1) * 22;
    else if (foot.size() > 2) footY -= 12;
    for (size_t i = 0; i < foot.size(); i++) text(24, footY + i * 22, &FreeSans9pt7b, foot[i].c_str());
    bottom = (TALL ? footY - 22 : quoteButtonY) - 18;
    canvas->drawFastHLine(24, bottom + 6, W - 48, INK);

    // The heading: what this is, and the day.
    time_t t = time(nullptr);
    if (quoteNowToday && timeKnown()) tStrftime(line, sizeof line, T(S_QUOTE_OF_DAY_DATE), localtime(&t));
    else utf8Copy(line, T(quoteNowToday ? S_QUOTE_OF_DAY : S_QUOTE_ANOTHER), sizeof line);
    text(24, BODY_Y + 34, &FreeSansBold9pt7b, line);
    top = BODY_Y + 56;
  }

  // The words, as large as fits: serif italic, from 24 pt down (full screen 40); the author under them.
  int r = full ? (TALL ? 16 : 20) : TALL ? 13 : 16, markX = 24 + r, left = TALL ? 28 : 34 + r * 5;
  top += TALL ? 2 * r + 30 : 0;
  int width = W - left - (TALL ? 28 : 40), area = bottom - top;
  static const GFXfont *const fonts[] = {&FreeSerifItalic40pt7b, &FreeSerifItalic32pt7b, &FreeSerifItalic24pt7b,
                                         &FreeSerifItalic18pt7b, &FreeSerifItalic12pt7b, &FreeSerifItalic9pt7b};
  static const int lineHs[] = {90, 72, 54, 42, 31, 24};
  const int first = full ? 0 : 2, n = 6;
  const GFXfont *authorFont = full ? &FreeSansBold18pt7b : &FreeSansBold12pt7b;
  const int authorH = full ? 72 : 56;  // the gap and the author's line under the words
  int f = first;
  std::vector<String> lines;
  for (; f < n; f++) {
    lines = wrapped(fonts[f], q.text, width);
    if ((int)lines.size() * lineHs[f] + authorH <= area) break;
  }
  if (f == n) f = n - 1;
  int lineH = lineHs[f];
  int maxLines = max(1, (area - authorH) / lineH);
  int shown = min((int)lines.size(), maxLines), blockH = shown * lineH + authorH;
  int y = top + max(0, (area - blockH) / 2);  // centred in the space there is
  quoteMarks(markX, TALL ? y - r : y + lineH / 2 + r / 2, r, INK);  // portrait: just above the words
  for (int i = 0; i < shown; i++) {
    String s = i == shown - 1 && shown < (int)lines.size() ? fitted(fonts[f], lines[i] + "...", width) : lines[i];
    text(left, y + (i + 1) * lineH - lineH / 4, fonts[f], s.c_str());
  }
  int ay = y + shown * lineH + authorH - 20;
  canvas->fillRect(left, ay - (full ? 12 : 9), full ? 36 : 28, 3, INK);
  text(left + (full ? 52 : 40), ay, authorFont, fitted(authorFont, q.author, width - (full ? 52 : 40)).c_str());
}

static bool onQuoteButton(int x, int y) {
  return y >= quoteButtonY - 8 && x >= quoteButtonX - 8 && x < quoteButtonX + quoteButtonW + 8;
}
static void quoteTap(int x, int y) {
  if (onQuoteButton(x, y)) quoteNew();
}
