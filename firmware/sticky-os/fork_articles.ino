// Fork: the Articles app. Books' reader (books.ino) with its own library,
// the card's "articles" folder, and a way to fill it: Get new articles
// fetches the files of a GitHub folder (articles.source, articles.h) that
// the card doesn't have yet.
//
//   the library       as Books', with "Get new articles" on top instead of
//                     the statistics; an article opens at once when tapped
//   Get new articles  the network task lists the folder, then fetches the
//                     new files one at a time into PSRAM; the loop writes
//                     each to the card (the card shares the screen's bus)
//
// Memory: one TLS session at a time, on the network task (waits while an AI
// job has the network); a file is in PSRAM only until it's on the card.
// /sd/articles/.sticky/fetched.txt keeps "name<TAB>sha" for each file got,
// so a changed file comes again and an unchanged one doesn't.

static const char *const ART_FETCHED = ARTICLES_DIR "/.sticky/fetched.txt";

enum ArtPhase { AP_IDLE, AP_ASKED, AP_LISTING, AP_GETTING, AP_DONE, AP_FAILED };
static volatile int artPhase = AP_IDLE;
static volatile int artTotal, artDone, artFailed;  // this run: files to get, got, failed
static String artWhy;          // AP_FAILED, or a file that failed: why (under dataLock)
static String artKnown;        // loop -> network task: "name\tsha\n" of the files on the card (under dataLock)
static uint32_t artEndedAt;    // millis() of the last run's end
// One file on its way from the network task to the loop.
static volatile bool artReady;
static uint8_t *artBuf;
static size_t artLen;
static String artName, artSha;

static bool articlesConfigured() { return cfg::str("articles.source").length() > 0; }

// The card's fetched.txt, less the files no longer there.
static String articlesKnownOnCard() {
  String out;
  FILE *f = fopen(ART_FETCHED, "r");
  if (!f) return out;
  char line[200];
  while (fgets(line, sizeof line, f)) {
    char *tab = strchr(line, '\t');
    if (!tab) continue;
    *tab = 0;
    struct stat st;
    if (stat((String(ARTICLES_DIR "/") + line).c_str(), &st) != 0) continue;  // deleted since: get it again
    *tab = '\t';
    out += line;
    if (!out.endsWith("\n")) out += "\n";
  }
  fclose(f);
  return out;
}

static bool articlesKnows(const String &known, const ArticleRemote &r) {
  String want = String(r.name.c_str()) + "\t" + r.sha.c_str() + "\n";
  return known.startsWith(want) || known.indexOf("\n" + want) >= 0;
}

// Tapped: Get new articles. Checks what it can here, then the network task takes over.
void articlesGet() {
  beep(2600, 30);
  bool busy = artPhase == AP_ASKED || artPhase == AP_LISTING || artPhase == AP_GETTING;
  if (busy) return;
  String why;
  if (!articlesConfigured()) why = T(S_ART_NO_SOURCE);
  else if (!netUp()) why = T(S_N_NO_WIFI);
  else if (!cardMount()) why = T(S_BOOKS_NO_CARD);
  if (why.length()) {
    xSemaphoreTake(dataLock, portMAX_DELAY);
    artWhy = why;
    xSemaphoreGive(dataLock);
    artPhase = AP_FAILED;
    return render(false);
  }
  mkdir(ARTICLES_DIR, 0777);
  mkdir(ARTICLES_DIR "/.sticky", 0777);
  String known = articlesKnownOnCard();
  xSemaphoreTake(dataLock, portMAX_DELAY);
  artKnown = known;
  artWhy = "";
  xSemaphoreGive(dataLock);
  artTotal = artDone = artFailed = 0;
  artPhase = AP_ASKED;
  render(false);
}

// On the network task: a run, when asked. Waits for an AI job to finish
// first, so there's never a second TLS session because of it.
void articlesNetTick() {
  if (artPhase != AP_ASKED || aiOnNetwork()) return;
  artPhase = AP_LISTING;
  ArticleSource src;
  std::vector<ArticleRemote> files;
  String why;
  bool ok = articlesSourceParse(cfg::str("articles.source").c_str(), src);
  if (!ok) why = T(S_ART_BAD_SOURCE);
  else ok = articlesList(src, files, why);
  Serial.printf("articles: %s/%s/%s: %s%d files listed\n", src.owner.c_str(), src.repo.c_str(), src.path.c_str(), ok ? "" : "FAILED, ", (int)files.size());
  if (!ok) {
    xSemaphoreTake(dataLock, portMAX_DELAY);
    artWhy = why;
    xSemaphoreGive(dataLock);
    artPhase = AP_FAILED;
    artEndedAt = millis();
    return;
  }
  xSemaphoreTake(dataLock, portMAX_DELAY);
  String known = artKnown;
  xSemaphoreGive(dataLock);
  std::vector<ArticleRemote> want;
  for (const ArticleRemote &r : files)
    if (!articlesKnows(known, r)) want.push_back(r);
  artTotal = want.size();
  artPhase = AP_GETTING;
  for (const ArticleRemote &r : want) {
    if (!netUp()) break;
    String err;
    uint8_t *buf = nullptr;
    size_t len = 0;
    bool got = r.size <= ARTICLE_MAX_BYTES && articlesDownload(src, r, &buf, &len, err);
    if (r.size > ARTICLE_MAX_BYTES) err = T(S_ART_TOO_BIG);
    Serial.printf("articles: %s, %u bytes: %s\n", r.name.c_str(), (unsigned)len, got ? "got" : err.c_str());
    if (!got) {
      artFailed = artFailed + 1;
      xSemaphoreTake(dataLock, portMAX_DELAY);
      artWhy = String(r.name.c_str()) + ": " + err;
      xSemaphoreGive(dataLock);
      continue;
    }
    // To the loop, which writes it to the card; then the next.
    artBuf = buf, artLen = len, artName = r.name.c_str(), artSha = r.sha.c_str();
    artReady = true;
    uint32_t t = millis();
    while (artReady && millis() - t < 30000) delay(50);
    if (artReady) {  // the loop never took it (it's stuck): give up the run, keep the buffer theirs
      Serial.println("articles: the card didn't take the file in 30 s");
      break;
    }
  }
  artPhase = AP_DONE;
  artEndedAt = millis();
}

// On the loop: a fetched file onto the card (as name.part, then renamed, so a
// pulled card or a flat battery never leaves half an article), and the screen
// kept up with the run.
void articlesTick() {
  if (artReady) {
    String path = String(ARTICLES_DIR "/") + artName, part = path + ".part";
    bool ok = false;
    if (cardMount()) {
      FILE *f = fopen(part.c_str(), "wb");
      if (f) {
        ok = fwrite(artBuf, 1, artLen, f) == artLen;
        ok = fclose(f) == 0 && ok;
      }
      if (ok) {
        remove(path.c_str());
        ok = rename(part.c_str(), path.c_str()) == 0;
      }
      if (!ok) remove(part.c_str());
    }
    if (ok) {
      FILE *k = fopen(ART_FETCHED, "a");
      if (k) {
        fprintf(k, "%s\t%s\n", artName.c_str(), artSha.c_str());
        fclose(k);
      }
      artDone = artDone + 1;
    } else {
      artFailed = artFailed + 1;
      xSemaphoreTake(dataLock, portMAX_DELAY);
      artWhy = artName + ": " + T(S_BOOKERR_WRITE);
      xSemaphoreGive(dataLock);
    }
    Serial.printf("articles: %s onto the card: %s\n", artName.c_str(), ok ? "ok" : "FAILED");
    free(artBuf);
    artBuf = nullptr;
    artReady = false;
  }
  static int shownPhase = -1, shownDone = -1;
  bool here = screen == SCREEN_APP && app == APP_ARTICLES && bs && bs->mode == BM_LIBRARY;
  if (here && (artPhase != shownPhase || artDone != shownDone)) {
    bool ended = artPhase == AP_DONE && shownPhase != AP_DONE;
    shownPhase = artPhase, shownDone = artDone;
    if (ended && artDone) booksScan();  // the new ones into the list
    render(false);
  }
}

// What the Get row says on its right: the run, or how the last one went.
static String articlesStatus() {
  char s[64];
  switch (artPhase) {
    case AP_ASKED:
    case AP_LISTING: return T(S_ART_LOOKING);
    case AP_GETTING:
      snprintf(s, sizeof s, T(S_ART_GETTING), min((int)artDone + (int)artFailed + 1, (int)artTotal), (int)artTotal);
      return s;
    case AP_DONE:
      if (artDone) return TF(S_ART_GOT, (int)artDone);
      if (!artFailed) return T(S_ART_NOTHING_NEW);
      [[fallthrough]];  // say why
    case AP_FAILED: {
      xSemaphoreTake(dataLock, portMAX_DELAY);
      String why = artWhy;
      xSemaphoreGive(dataLock);
      return why;
    }
    default: return "";
  }
}

// The library's top line on the Articles shelf: Get new articles, and how it went.
void articlesGetRow(int m, int y) {
  canvas->drawRoundRect(m, y - 4, W - 2 * m, 40, 10, INK);
  canvas->drawRoundRect(m + 1, y - 3, W - 2 * m - 2, 38, 9, INK);
  thickLine(m + 20, y + 4, m + 20, y + 24, 3);  // an arrow down
  thickLine(m + 12, y + 16, m + 20, y + 24, 3);
  thickLine(m + 28, y + 16, m + 20, y + 24, 3);
  text(m + 40, y + 24, &FreeSansBold12pt7b, T(S_ART_GET));
  int left = m + 48 + textW(&FreeSansBold12pt7b, T(S_ART_GET));
  String st = articlesStatus();
  if (st.length()) textRight(W - m - 14, y + 23, &FreeSans9pt7b, fitted(&FreeSans9pt7b, st, W - m - 14 - left).c_str());
  if (bs->hitN < 24) bs->hits[bs->hitN++] = {(int16_t)(y - 8), (int16_t)(y + 40), -4};
}

// No articles on the card yet: what the app is, and the Get button.
void articlesDrawEmpty() {
  int cx = W / 2, y = BODY_Y + (TALL ? 110 : 60);
  articlesIcon(cx, y + 55, 110, 5);
  y += 150;
  textCentre(cx, y, &FreeSansBold18pt7b, T(S_ART_NONE));
  y += 40;
  const char *line = articlesConfigured() ? T(S_ART_NONE_1) : T(S_ART_NO_SOURCE);
  for (const String &s : wrapped(&FreeSans12pt7b, line, W - 80)) {
    textCentre(cx, y, &FreeSans12pt7b, s.c_str());
    y += 30;
  }
  y += 20;
  articlesGetRow(TALL ? 30 : 140, y);
}

// The app's icon: a page with lines of text and a corner turned down.
void articlesIcon(int cx, int cy, int s, int t) {
  int w = s * 70 / 100, h = s * 90 / 100, x = cx - w / 2, y = cy - h / 2, fold = w * 30 / 100;
  thickLine(x, y, x + w - fold, y, t);
  thickLine(x + w - fold, y, x + w, y + fold, t);
  thickLine(x + w, y + fold, x + w, y + h, t);
  thickLine(x + w, y + h, x, y + h, t);
  thickLine(x, y + h, x, y, t);
  thickLine(x + w - fold, y, x + w - fold, y + fold, max(2, t - 1));
  thickLine(x + w - fold, y + fold, x + w, y + fold, max(2, t - 1));
  canvas->fillRect(x + w * 18 / 100, y + h * 22 / 100, w * 40 / 100, max(3, t), INK);  // the title, bold
  for (int l = 0; l < 4; l++) canvas->fillRect(x + w * 18 / 100, y + h * (42 + l * 13) / 100, w * (l == 3 ? 40 : 64) / 100, 2, INK);
}
