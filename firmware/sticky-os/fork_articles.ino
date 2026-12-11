// Fork: the Articles app. Books' reader (books.ino) with its own library,
// the card's "articles" folder, filled from a phone (articles.h):
//
//   the library        as Books', with "Add from your phone" on top instead
//                      of the statistics; an article opens at once when tapped
//   Add from your phone  a QR code to the board's page (fork_files.ino's
//                      server, behind its PIN): paste a link, or pick a file.
//                      A link waits in a short queue; the network task fetches
//                      it (Jina Reader, else the page itself), and the loop
//                      writes it to the card (the card shares the screen's bus).
//
// Memory: one TLS session at a time, on the network task, and it waits
// while an AI job has the network; a page is in PSRAM only until it's on
// the card. Nothing is fetched unless a link was sent.

static bool artAddOpen;              // the QR screen is up
static std::vector<String> artQueue; // links waiting (under dataLock)
static volatile bool artBusy;        // the network task is fetching one
static String artSaid;               // the last thing that happened, for the screens (under dataLock)
// One article on its way from the network task to the loop.
static volatile bool artReady;
static uint8_t *artBuf;
static size_t artLen;
static String artName;

static void artSay(const String &s) {
  xSemaphoreTake(dataLock, portMAX_DELAY);
  artSaid = s;
  xSemaphoreGive(dataLock);
}

static String artSaidNow() {
  xSemaphoreTake(dataLock, portMAX_DELAY);
  String s = artSaid;
  int waiting = artQueue.size();
  xSemaphoreGive(dataLock);
  if (artBusy || waiting) return TF(S_ART_GETTING, waiting + (artBusy ? 1 : 0));
  return s;
}

bool articlesAddShown() { return screen == SCREEN_APP && app == APP_ARTICLES && artAddOpen; }

// The card's articles folder, made if needed; "" without a card.
String articlesDir() {
  if (!cardMount()) return "";
  mkdir(ARTICLES_DIR, 0777);
  return ARTICLES_DIR;
}

// From the phone page (on the loop): a link to fetch. "" when it's queued,
// else why not, for the page.
String articlesAddLink(const String &link) {
  std::string clean;
  if (!articlesLinkOk(link.c_str(), clean)) return "That doesn't look like a web link (https://...).";
  if (!articlesDir().length()) return "No card in the board, or it can't be written.";
  xSemaphoreTake(dataLock, portMAX_DELAY);
  bool full = (int)artQueue.size() >= ARTICLE_QUEUE_MAX;
  if (!full) artQueue.push_back(clean.c_str());
  xSemaphoreGive(dataLock);
  if (full) return "A few links are still on their way: try again in a minute.";
  Serial.printf("articles: link queued: %s\n", clean.c_str());
  redrawSoon();
  return "";
}

// A file sent from the phone page is on the card (fork_files.ino).
void articlesGotFile(const String &name) {
  artSay(TF(S_ART_ADDED, name.c_str()));
  if (bs && bs->shelf == 1 && bs->mode == BM_LIBRARY) booksScan();
  redrawSoon();
}

// On the network task: the next link, when there is one and no AI job has the network.
void articlesNetTick() {
  if (artReady || aiOnNetwork()) return;
  xSemaphoreTake(dataLock, portMAX_DELAY);
  String link;
  if (!artQueue.empty()) link = artQueue.front(), artQueue.erase(artQueue.begin());
  xSemaphoreGive(dataLock);
  if (!link.length()) return;
  artBusy = true;
  uint8_t *buf = nullptr;
  size_t len = 0;
  std::string name;
  String why;
  bool ok = articlesFetchLink(link.c_str(), &buf, &len, name, why);
  Serial.printf("articles: %s: %s\n", link.c_str(), ok ? name.c_str() : why.c_str());
  if (!ok) {
    artSay(TF(S_ART_FAILED, why.c_str()));
    artBusy = false;
    redrawSoon();
    return;
  }
  artBuf = buf, artLen = len, artName = name.c_str();
  artReady = true;  // the loop writes it, then clears this
  artBusy = false;
}

// A name not taken yet in the folder: "Title.md", "Title 2.md", ...
static String articlesFreePath(const String &name) {
  int dot = name.lastIndexOf('.');
  String base = dot > 0 ? name.substring(0, dot) : name, ext = dot > 0 ? name.substring(dot) : String();
  for (int k = 1; k < 100; k++) {
    String p = String(ARTICLES_DIR "/") + base + (k > 1 ? " " + String(k) : String()) + ext;
    struct stat st;
    if (stat(p.c_str(), &st) != 0) return p;
  }
  return String(ARTICLES_DIR "/") + base + " " + String(millis()) + ext;
}

// On the loop: a fetched article onto the card (as .part, then renamed, so a
// pulled card or a flat battery never leaves half of one).
void articlesTick() {
  if (artAddOpen && !(screen == SCREEN_APP && app == APP_ARTICLES)) artAddOpen = false;  // left the app
  if (!artReady) return;
  bool ok = false;
  String path;
  if (articlesDir().length()) {
    path = articlesFreePath(artName);
    String part = path + ".part";
    FILE *f = fopen(part.c_str(), "wb");
    if (f) {
      ok = fwrite(artBuf, 1, artLen, f) == artLen;
      ok = fclose(f) == 0 && ok;
    }
    ok = ok && rename(part.c_str(), path.c_str()) == 0;
    if (!ok) remove(part.c_str());
  }
  Serial.printf("articles: %s onto the card: %s\n", path.c_str(), ok ? "ok" : "FAILED");
  free(artBuf);
  artBuf = nullptr;
  artReady = false;
  if (!ok) artSay(TF(S_ART_FAILED, T(S_BOOKERR_WRITE)));
  else articlesGotFile(path.substring(path.lastIndexOf('/') + 1));
}

// The library's top line on the Articles shelf: Add from your phone, and the latest news.
void articlesAddRow(int m, int y) {
  canvas->drawRoundRect(m, y - 4, W - 2 * m, 40, 10, INK);
  canvas->drawRoundRect(m + 1, y - 3, W - 2 * m - 2, 38, 9, INK);
  canvas->drawRoundRect(m + 12, y + 1, 16, 28, 3, INK);  // a phone
  canvas->drawRoundRect(m + 13, y + 2, 14, 26, 2, INK);
  canvas->fillRect(m + 17, y + 24, 6, 2, INK);
  text(m + 40, y + 24, &FreeSansBold12pt7b, T(S_ART_ADD));
  int left = m + 48 + textW(&FreeSansBold12pt7b, T(S_ART_ADD));
  String st = artSaidNow();
  if (st.length()) textRight(W - m - 14, y + 23, &FreeSans9pt7b, fitted(&FreeSans9pt7b, st, W - m - 14 - left).c_str());
  if (bs->hitN < 24) bs->hits[bs->hitN++] = {(int16_t)(y - 8), (int16_t)(y + 40), -4};
}

// No articles on the card yet: what the app is, and the Add button.
void articlesDrawEmpty() {
  int cx = W / 2, y = BODY_Y + (TALL ? 110 : 60);
  articlesIcon(cx, y + 55, 110, 5);
  y += 150;
  textCentre(cx, y, &FreeSansBold18pt7b, T(S_ART_NONE));
  y += 40;
  for (const String &s : wrapped(&FreeSans12pt7b, T(S_ART_NONE_1), W - 80)) {
    textCentre(cx, y, &FreeSans12pt7b, s.c_str());
    y += 30;
  }
  y += 20;
  articlesAddRow(TALL ? 30 : 140, y);
}

// Add from your phone: the QR code, the address and the PIN, and what came.
void articlesDrawAdd() {
  int x = TALL ? 30 : 40, y = BODY_Y + 40;
  bs->hitN = 0;
  bs->hits[bs->hitN++] = {(int16_t)BODY_Y, (int16_t)(BODY_Y + 56), -5};  // the back row
  thickLine(x + 12, y - 17, x + 3, y - 8, 3);  // a chevron, back
  thickLine(x + 3, y - 8, x + 12, y + 1, 3);
  text(x + 26, y, &FreeSansBold12pt7b, T(S_ART_ADD));
  y += 50;
  String link = filesArticlesLink();  // "" while the server isn't up
  if (!link.length()) {
    for (const String &l : wrapped(&FreeSans12pt7b, T(netUp() ? S_FILES_STARTING : S_FILES_NO_WIFI), W - 2 * x)) {
      text(x, y, &FreeSans12pt7b, l.c_str());
      y += 30;
    }
    return;
  }
  int qr = TALL ? 240 : 220, width = TALL ? W - 2 * x : W - qr - 3 * x;
  int qx = TALL ? (W - qr) / 2 : W - qr - x, qy = TALL ? y : y - 20;
  drawQr(qx, qy, qr, link.c_str());
  if (TALL) y += qr + 40;
  for (const String &l : wrapped(&FreeSans12pt7b, T(S_ART_SCAN), width)) {
    text(x, y, &FreeSans12pt7b, l.c_str());
    y += 30;
  }
  y += 16;
  String shown = link.substring(7, link.indexOf('/', 7));
  text(x, y, &FreeSans12pt7b, fitted(&FreeSans12pt7b, shown, width).c_str());
  y += 40;
  text(x, y, &FreeSans12pt7b, T(S_FILES_PIN));
  text(x + textW(&FreeSans12pt7b, T(S_FILES_PIN)) + 16, y + 6, &FreeSansBold24pt7b, filesPinNow().c_str());
  y += 50;
  String said = artSaidNow();
  for (const String &l : wrapped(&FreeSansBold12pt7b, said, width)) {
    if (y > H - 20) break;
    text(x, y, &FreeSansBold12pt7b, l.c_str());
    y += 30;
  }
}

void articlesOpenAdd(bool open) {
  artAddOpen = open;
  if (!open && bs && bs->shelf == 1) booksScan();  // what came while it was up
  render(false);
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
