// Fork: Files over WiFi (Settings > Files over WiFi). While its page is on
// screen, the board serves a small web page on the WiFi it is on,
// http://<its address>/, behind a 4-digit PIN shown on the screen (the QR
// code's link carries it). From a computer or a phone:
//
//   download   the tasks and notes, the feature requests, the Ask chats, and
//              the battery and room readings as a spreadsheet (fork_battery.ino)
//   upload     books and documents (EPUB, PDF, MOBI, FB2, text, Markdown,
//              HTML) to the card's books folder, for Books
//   the books on the card, to download one again
//
// It runs on the loop (filesTick), since the screen and the card share a bus,
// and stops when the page is left. Plain HTTP on the home network: the PIN
// keeps out other people's phones, not someone who can watch the network.

#include <WebServer.h>
#include <dirent.h>
#include <sys/stat.h>

static WebServer *filesServer;
static String filesPin;          // this time's PIN
static String filesSaid;         // the screen's last line: what was sent or received
static FILE *filesUpFile;        // the upload being written, as <name>.part
static String filesUpPath;       // its final path; "" when the upload was refused
static String filesUpError;      // why it was refused or failed
static String filesNotesIn;      // a notes file being received, to bring into Notes
static bool filesNotesTooBig;    // it went past the limit (64 KB)

static bool filesWanted() { return ((screen == SCREEN_APP && app == APP_SETTINGS && settingsPage == SP_FILES) || articlesAddShown()) && netUp(); }  // fork: Articles' Add from your phone too

static String filesUrl() { return "http://" + netAddress() + "/"; }

static String filesHtml(const String &s) {
  String o;
  o.reserve(s.length() + 8);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '<') o += "&lt;";
    else if (c == '>') o += "&gt;";
    else if (c == '&') o += "&amp;";
    else if (c == '"') o += "&quot;";
    else o += c;
  }
  return o;
}

static String filesUrlEnc(const String &s) {
  String o;
  char h[4];
  for (size_t i = 0; i < s.length(); i++) {
    unsigned char c = s[i];
    if (isalnum(c) || strchr("-_.~/", c)) o += (char)c;
    else snprintf(h, sizeof h, "%%%02X", c), o += h;
  }
  return o;
}

// Chunks of a reply, for answers too big for one String.
class FilesOut : public Print {
 public:
  String buf;
  size_t write(uint8_t c) override {
    buf += (char)c;
    if (buf.length() >= 1400) flush();
    return 1;
  }
  size_t write(const uint8_t *p, size_t n) override {
    for (size_t i = 0; i < n; i++) write(p[i]);
    return n;
  }
  void flush() override {
    if (buf.length()) filesServer->sendContent(buf);
    buf = "";
  }
};

static void filesBegin(const char *type, const char *name) {
  lastActivity = millis();  // someone is using it: no sleep
  filesServer->sendHeader("Content-Disposition", String("attachment; filename=\"") + name + "\"");
  filesServer->sendHeader("Cache-Control", "no-store");
  filesServer->setContentLength(CONTENT_LENGTH_UNKNOWN);
  filesServer->send(200, type, "");
}

static void filesEnd(Print &out, const char *name) {  // out: a FilesOut (a Print here: the sketch's prototypes come before the class)
  out.flush();
  filesServer->sendContent("");  // the chunked reply's end
  filesSaid = TF(S_FILES_SENT, name);
  Serial.printf("files: sent %s\n", name);
  redrawSoon();
}

static bool filesAllowed() {
  if (filesServer->arg("pin") == filesPin) return true;
  lastActivity = millis();
  String page = "<!doctype html><meta name=viewport content='width=device-width'><title>Sticky</title>"
                "<style>body{font:18px system-ui,sans-serif;max-width:30em;margin:3em auto;padding:0 1em}"
                "input{font:inherit;padding:.4em;width:6em}button{font:inherit;padding:.4em 1em}</style>"
                "<h1>Sticky</h1><p>The PIN is on the board's screen, in Settings, Files over WiFi.</p>"
                "<form><input name=pin inputmode=numeric autofocus> <button>Open</button></form>";
  if (filesServer->hasArg("pin")) page += "<p><b>That PIN isn't right.</b></p>";
  filesServer->send(403, "text/html; charset=utf-8", page);
  return false;
}

// ---- the card's books folder

// The folder Books lists: books or ebooks (any case) at the card's top; else
// the top itself when books lie there; else a new "books" folder.
static String filesBooksDir(bool make) {
  if (!cardMount()) return "";
  String found;
  bool looseBooks = false;
  if (DIR *d = opendir(CARD_ROOT)) {
    while (struct dirent *e = readdir(d)) {
      if (e->d_name[0] == '.') continue;
      String n = e->d_name, lower = n;
      lower.toLowerCase();
      String path = String(CARD_ROOT) + "/" + n;
      struct stat st;
      bool dir = stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
      if (dir && (lower == "books" || lower == "ebooks") && !found.length()) found = path;
      if (!dir && bookFormatOfName(e->d_name) != BF_UNKNOWN) looseBooks = true;
    }
    closedir(d);
  }
  if (found.length()) return found;
  if (looseBooks) return CARD_ROOT;
  String path = String(CARD_ROOT) + "/books";
  if (make && mkdir(path.c_str(), 0777) != 0) return "";
  return make ? path : String(CARD_ROOT);
}

// The books under `dir`, two folders down, as paths under the card (at most 300).
static void filesListBooks(const String &dir, const String &rel, int depth, std::vector<String> &out) {
  DIR *d = opendir(dir.c_str());
  if (!d) return;
  while (struct dirent *e = readdir(d)) {
    if (out.size() >= 300) break;
    if (e->d_name[0] == '.' || !strcmp(e->d_name, "System Volume Information")) continue;
    String path = dir + "/" + e->d_name, name = rel + e->d_name;
    struct stat st;
    if (stat(path.c_str(), &st) != 0) continue;
    if (S_ISDIR(st.st_mode)) {
      if (depth < 2) filesListBooks(path, name + "/", depth + 1, out);
    } else if (bookFormatOfName(e->d_name) != BF_UNKNOWN) {
      out.push_back(path.substring(strlen(CARD_ROOT) + 1));
    }
  }
  closedir(d);
}

// ---- the pages

static void filesIndex() {
  if (!filesAllowed()) return;
  lastActivity = millis();
  String q = "?pin=" + filesPin, done = filesServer->arg("done"), err = filesServer->arg("err");
  FilesOut out;
  filesServer->setContentLength(CONTENT_LENGTH_UNKNOWN);
  filesServer->send(200, "text/html; charset=utf-8", "");
  out.print("<!doctype html><meta name=viewport content='width=device-width'><title>Sticky files</title>"
            "<style>body{font:17px system-ui,sans-serif;max-width:40em;margin:2em auto;padding:0 1em;line-height:1.5}"
            "h2{margin-top:1.6em;border-bottom:2px solid;padding-bottom:.2em}a{color:inherit}"
            "li{margin:.2em 0}.note{color:#555}button{font:inherit;padding:.4em 1.2em}"
            ".ok{border:2px solid;padding:.5em}</style><h1>Sticky</h1>");
  if (done.length()) out.print("<p class=ok>Received " + filesHtml(done) + ". It's in Books now.</p>");
  if (err.length()) out.print("<p class=ok><b>" + filesHtml(err) + "</b></p>");
  String notes = filesServer->arg("notes");
  if (notes.length()) out.print("<p class=ok>" + filesHtml(notes) + "</p>");
  out.print("<h2>Download</h2><ul>"
            "<li><a href='/notes.md" + q + "'>Tasks and notes</a></li>"
            "<li><a href='/sticky-notes-backup.txt" + q + "'>Notes backup</a> <span class=note>(everything in Notes, "
            "to bring back below)</span></li>"
            "<li><a href='/feature-requests.md" + q + "'>Feature requests</a></li>"
            "<li><a href='/ask-chats.md" + q + "'>Ask chats</a></li>"
            "<li><a href='/readings.csv" + q + "'>Battery and room readings</a> <span class=note>(a spreadsheet: "
            "a line every 10 minutes)</span></li></ul>");
  out.print("<h2>Add to Notes</h2>"
            "<form method=post enctype=multipart/form-data action='/notes-import" + q + "'>"
            "<p><input type=file name=f accept='.txt,.md,.markdown,text/plain,text/markdown'> <button>Add</button></p></form>"
            "<form method=post action='/notes-import" + q + "'>"
            "<p><textarea name=text rows=5 style='width:100%;font:inherit' placeholder='Or paste a list, one item a line'></textarea></p>"
            "<p><button>Add</button></p></form>"
            "<p class=note>A notes backup, the Tasks and notes download, or any list. Items Notes already has are left as "
            "they are, and nothing is deleted. Headings like Shopping or Tasks say what the items under them are; "
            "<code>[ ]</code> makes a task; indented items go under the one above.</p>");
  out.print("<h2>Send books and documents</h2>"
            "<form method=post enctype=multipart/form-data action='/upload" + q + "'>"
            "<p><input type=file name=f multiple accept='.epub,.pdf,.mobi,.azw,.azw3,.prc,.fb2,.txt,.md,.markdown,.html,.htm,.xhtml'></p>"
            "<p><button>Send to Sticky</button></p></form>"
            "<p class=note>EPUB, PDF, MOBI, FB2, text, Markdown or HTML. They go to the card's books folder.</p>");
  String dir = filesBooksDir(false);
  if (!dir.length()) out.print("<p class=note>No card in the board: put one in to send books.</p>");
  else {
    std::vector<String> books;
    filesListBooks(dir, "", 0, books);
    std::sort(books.begin(), books.end(), [](const String &a, const String &b) { return strcasecmp(a.c_str(), b.c_str()) < 0; });
    out.print("<h2>Books on the card</h2>");
    if (books.empty()) out.print("<p class=note>None yet.</p>");
    else {
      out.print("<ul>");
      for (const String &b : books)
        out.print("<li><a href='/book" + q + "&amp;path=" + filesUrlEnc(b) + "'>" + filesHtml(b.substring(b.lastIndexOf('/') + 1)) + "</a></li>");
      out.print("</ul>");
    }
  }
  out.flush();
  filesServer->sendContent("");
}

static void filesNotes(bool features) {
  if (!filesAllowed()) return;
  const char *name = features ? "feature-requests.md" : "notes.md";
  filesBegin("text/markdown; charset=utf-8", name);
  FilesOut out;
  auto &items = notesItems();
  auto when = [](uint32_t t) {
    char d[24] = "";
    time_t tt = t;
    if (t) strftime(d, sizeof d, " (%Y-%m-%d)", localtime(&tt));
    return String(d);
  };
  if (features) {
    out.print("# Feature requests\n\n");
    for (const NoteItem &i : items)
      if (i.feature) out.print("- " + i.text + when(i.added) + "\n");
  } else {
    // By kind, as the list sorts them (open before done); a note's subnotes
    // indented under it, whatever their kind.
    static const char *heads[NK_KINDS] = {"Tasks", "Shopping", "Notes", "Measurements", "Feature requests"};
    auto line = [&](const NoteItem &i, const char *indent) {
      out.print(String(indent) + "- " + (i.task ? (i.done ? "[x] " : "[ ] ") : "") + i.text + when(i.added) + "\n");
    };
    bool first = true;
    for (int kind = 0; kind < NK_KINDS; kind++) {
      bool head = false;
      for (int done = 0; done < 2; done++)
        for (const NoteItem &i : items) {
          if (i.parent || i.kind != kind || (int)i.done != done) continue;
          if (!head) out.print(String(first ? "" : "\n") + "# " + heads[kind] + "\n\n"), head = true, first = false;
          line(i, "");
          if (i.id)
            for (const NoteItem &c : items)
              if (c.parent == i.id) line(c, "  ");
        }
    }
    if (first) out.print("# Notes\n\nNothing yet.\n");
  }
  filesEnd(out, name);
}

// Fork: Notes as the flash keeps it, to bring back with Add to Notes.
static void filesNotesBackup() {
  if (!filesAllowed()) return;
  const char *name = "sticky-notes-backup.txt";
  filesBegin("text/plain; charset=utf-8", name);
  FilesOut out;
  out.print(notesBackup());
  filesEnd(out, name);
}

// Fork: a notes file to add, a piece at a time (at most 64 KB; Notes holds 60 items).
static void filesNotesPart() {
  HTTPUpload &u = filesServer->upload();
  lastActivity = millis();
  if (u.status == UPLOAD_FILE_START) filesNotesIn = "", filesNotesTooBig = false;
  else if (u.status == UPLOAD_FILE_WRITE && filesServer->arg("pin") == filesPin && !filesNotesTooBig) {
    if (filesNotesIn.length() + u.currentSize > 65536) filesNotesTooBig = true, filesNotesIn = "";
    else filesNotesIn.concat((const char *)u.buf, u.currentSize);
  }
}

static void filesNotesDone() {
  String to = "/?pin=" + filesPin;
  String in = filesNotesIn.length() ? filesNotesIn : filesServer->arg("text");
  bool big = filesNotesTooBig;
  filesNotesIn = "", filesNotesTooBig = false;
  if (filesServer->arg("pin") != filesPin) to += "&err=" + filesUrlEnc("That PIN isn't right.");
  else if (big) to += "&err=" + filesUrlEnc("That file is too big for Notes (64 KB at most).");
  else {
    in.trim();
    int added = 0, same = 0, full = 0;
    if (in.length()) notesImport(in, added, same, full);
    String said = !in.length() ? String("Nothing to add: the file or the box was empty.")
                               : "Added " + String(added) + (added == 1 ? " item" : " items") + " to Notes.";
    if (same) said += " " + String(same) + (same == 1 ? " was" : " were") + " already there.";
    if (full) said += " " + String(full) + " didn't fit: Notes holds 60 items, so delete some first.";
    to += "&notes=" + filesUrlEnc(said);
    if (added) {
      filesSaid = TP(S_FILES_NOTES_ADDED, (long)added);
      redrawSoon();
    }
  }
  filesServer->sendHeader("Location", to);
  filesServer->send(303, "text/plain", "");
}

static void filesChats() {
  if (!filesAllowed()) return;
  filesBegin("text/markdown; charset=utf-8", "ask-chats.md");
  FilesOut out;
  out.print("# Ask chats\n");
  for (int id : askChatIds()) {
    File f = LittleFS.open(askPath(id), "r");
    if (!f) continue;
    auto head = askHeadFields(f.readStringUntil('\n'));
    if (head.size() < 6 || head[0] != "v1") continue;
    char d[32] = "";
    time_t t = strtoul(head[2].c_str(), nullptr, 10);
    if (t) strftime(d, sizeof d, "%Y-%m-%d %H:%M, ", localtime(&t));
    out.print("\n## " + askUnesc(head[5]) + "\n\n_" + d + askModelName(head[1]) + "_\n\n");
    int q = 0;
    while (f.available()) {
      String line = f.readStringUntil('\n');
      if (line.startsWith("Q\t")) out.print("**Q" + String(++q) + ":** " + askUnesc(line.substring(2)) + "\n\n");
      else if (line.startsWith("A\t")) out.print(askUnesc(line.substring(2)) + "\n\n");
      else if (line.startsWith("R\t")) out.print("_(A reply to Q" + String(line.substring(2).toInt() + 1) + ")_\n\n");
    }
  }
  filesEnd(out, "ask-chats.md");
}

static void filesReadings() {
  if (!filesAllowed()) return;
  filesBegin("text/csv; charset=utf-8", "sticky-readings.csv");
  FilesOut out;
  batteryCsv(out);
  filesEnd(out, "sticky-readings.csv");
}

static void filesBook() {
  if (!filesAllowed()) return;
  String rel = filesServer->arg("path");
  if (!rel.length() || rel.indexOf("..") >= 0 || bookFormatOfName(rel.c_str()) == BF_UNKNOWN || !cardMount())
    return filesServer->send(404, "text/plain", "Not found");
  String name = rel.substring(rel.lastIndexOf('/') + 1);
  FILE *f = fopen((String(CARD_ROOT) + "/" + rel).c_str(), "rb");
  if (!f) return filesServer->send(404, "text/plain", "Not found");
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  fseek(f, 0, SEEK_SET);
  lastActivity = millis();
  filesServer->sendHeader("Content-Disposition", "attachment; filename=\"" + name + "\"");
  filesServer->setContentLength(size);
  filesServer->send(200, "application/octet-stream", "");
  static uint8_t buf[2048];
  size_t n;
  NetworkClient client = filesServer->client();
  while ((n = fread(buf, 1, sizeof buf, f)) > 0)
    if (client.write(buf, n) != n) break;
  fclose(f);
  filesSaid = TF(S_FILES_SENT, name.c_str());
  redrawSoon();
}

// An upload, a piece at a time: to <name>.part in the books folder, renamed when whole.
static void filesUploadPart() {
  HTTPUpload &u = filesServer->upload();
  lastActivity = millis();
  if (u.status == UPLOAD_FILE_START) {
    filesUpPath = "";
    if (filesUpFile) fclose(filesUpFile), filesUpFile = nullptr;
    if (filesServer->arg("pin") != filesPin) return void(filesUpError = "That PIN isn't right.");
    String name = u.filename;
    name = name.substring(max(name.lastIndexOf('/'), name.lastIndexOf('\\')) + 1);
    String clean;
    for (size_t i = 0; i < name.length(); i++)
      if ((unsigned char)name[i] >= 0x20 && !strchr("\"*:<>?|", name[i])) clean += name[i];
    while (clean.startsWith(".") || clean.startsWith(" ")) clean.remove(0, 1);
    if (!clean.length()) return;  // the form sent no file
    if (bookFormatOfName(clean.c_str()) == BF_UNKNOWN) return void(filesUpError = "Books can't open " + clean + ".");
    bool article = filesServer->arg("to") == "articles";  // fork: from the Articles page
    String dir = article ? articlesDir() : filesBooksDir(true);
    if (!dir.length()) return void(filesUpError = "No card in the board, or it can't be written.");
    filesUpPath = dir + "/" + clean;
    filesUpFile = fopen((filesUpPath + ".part").c_str(), "wb");
    if (!filesUpFile) {
      filesUpError = "Couldn't write " + clean + " to the card.";
      filesUpPath = "";
    }
    Serial.printf("files: receiving %s\n", clean.c_str());
  } else if (u.status == UPLOAD_FILE_WRITE) {
    if (filesUpFile && fwrite(u.buf, 1, u.currentSize, filesUpFile) != u.currentSize) {
      fclose(filesUpFile), filesUpFile = nullptr;
      remove((filesUpPath + ".part").c_str());
      filesUpError = "The card is full, or can't be written.";
      filesUpPath = "";
    }
  } else if (u.status == UPLOAD_FILE_END || u.status == UPLOAD_FILE_ABORTED) {
    if (!filesUpFile) return;
    fclose(filesUpFile), filesUpFile = nullptr;
    String part = filesUpPath + ".part";
    if (u.status == UPLOAD_FILE_ABORTED) {
      remove(part.c_str());
      filesUpError = "The upload stopped before the end.";
      filesUpPath = "";
      return;
    }
    remove(filesUpPath.c_str());  // FAT won't rename over a file
    if (rename(part.c_str(), filesUpPath.c_str()) != 0) {
      remove(part.c_str());
      filesUpError = "Couldn't write the book to the card.";
      filesUpPath = "";
      return;
    }
    String name = filesUpPath.substring(filesUpPath.lastIndexOf('/') + 1);
    Serial.printf("files: received %s, %u bytes\n", name.c_str(), (unsigned)u.totalSize);
    filesSaid = TF(S_FILES_GOT, name.c_str());
    if (filesUpPath.startsWith(ARTICLES_DIR "/")) articlesGotFile(name);
    redrawSoon();
  }
}

static void filesUploadDone() {
  String to = String(filesServer->arg("to") == "articles" ? "/add" : "/") + "?pin=" + filesPin;
  if (filesUpError.length()) to += "&err=" + filesUrlEnc(filesUpError);
  else if (filesUpPath.length()) to += "&done=" + filesUrlEnc(filesUpPath.substring(filesUpPath.lastIndexOf('/') + 1));
  filesUpError = filesUpPath = "";
  filesServer->sendHeader("Location", to);
  filesServer->send(303, "text/plain", "");
}

// ---- fork: Articles' page (the QR code in Articles opens it)

static void filesArticlesPage() {
  if (!filesAllowed()) return;
  lastActivity = millis();
  String q = "?pin=" + filesPin, done = filesServer->arg("done"), err = filesServer->arg("err");
  FilesOut out;
  filesServer->setContentLength(CONTENT_LENGTH_UNKNOWN);
  filesServer->send(200, "text/html; charset=utf-8", "");
  out.print("<!doctype html><meta name=viewport content='width=device-width'><title>Send to Sticky</title>"
            "<style>body{font:18px system-ui,sans-serif;max-width:34em;margin:1.5em auto;padding:0 1em;line-height:1.5}"
            "h2{margin-top:1.4em}input[type=url]{font:inherit;width:100%;box-sizing:border-box;padding:.5em}"
            "button{font:inherit;padding:.5em 1.4em;margin-top:.6em}.note{color:#555;font-size:16px}"
            ".ok{border:2px solid;padding:.5em}</style><h1>Send to Sticky</h1>");
  if (done.length()) out.print("<p class=ok>" + filesHtml(done) + "</p>");
  if (err.length()) out.print("<p class=ok><b>" + filesHtml(err) + "</b></p>");
  out.print("<h2>A link</h2><form method=post action='/link" + q + "'>"
            "<input type=url name=u placeholder='https://...' required autofocus>"
            "<br><button>Send</button></form>"
            "<p class=note>The Sticky gets the article's text through Jina Reader (r.jina.ai), "
            "which reads the page for it. It shows up in Articles in a few seconds.</p>"
            "<h2>A file</h2><form method=post enctype=multipart/form-data action='/upload" + q + "&amp;to=articles'>"
            "<input type=file name=f multiple accept='.md,.markdown,.txt,.html,.htm,.xhtml,.epub,.pdf'>"
            "<br><button>Send</button></form>"
            "<p class=note>Markdown, text, HTML, EPUB or PDF.</p>");
  out.flush();
  filesServer->sendContent("");
}

static void filesArticlesPost() {
  String to = "/add?pin=" + filesPin;
  if (filesServer->arg("pin") != filesPin) to += "&err=" + filesUrlEnc("That PIN isn't right.");
  else {
    lastActivity = millis();
    String why = articlesAddLink(filesServer->arg("u"));
    to += why.length() ? "&err=" + filesUrlEnc(why) : "&done=" + filesUrlEnc("Sent. It will be in Articles in a few seconds.");
  }
  filesServer->sendHeader("Location", to);
  filesServer->send(303, "text/plain", "");
}

// For Articles' screen: the page's link with the PIN ("" while the server is off), and the PIN.
String filesArticlesLink() { return filesServer ? filesUrl() + "add?pin=" + filesPin : String(); }
String filesPinNow() { return filesPin; }

// ---- on and off

static void filesStart() {
  filesServer = new WebServer(80);
  filesPin = String(1000 + esp_random() % 9000);
  filesSaid = "";
  filesServer->on("/", HTTP_GET, filesIndex);
  filesServer->on("/notes.md", HTTP_GET, [] { filesNotes(false); });
  filesServer->on("/feature-requests.md", HTTP_GET, [] { filesNotes(true); });
  filesServer->on("/sticky-notes-backup.txt", HTTP_GET, filesNotesBackup);
  filesServer->on("/notes-import", HTTP_POST, filesNotesDone, filesNotesPart);
  filesServer->on("/ask-chats.md", HTTP_GET, filesChats);
  filesServer->on("/readings.csv", HTTP_GET, filesReadings);
  filesServer->on("/book", HTTP_GET, filesBook);
  filesServer->on("/upload", HTTP_POST, filesUploadDone, filesUploadPart);
  filesServer->on("/add", HTTP_GET, filesArticlesPage);  // fork: Articles
  filesServer->on("/link", HTTP_POST, filesArticlesPost);
  filesServer->onNotFound([] { filesServer->send(404, "text/plain", "Not found"); });
  filesServer->begin();
  Serial.printf("files: serving %s\n", filesUrl().c_str());
}

static void filesStop() {
  if (filesUpFile) fclose(filesUpFile), filesUpFile = nullptr;
  filesServer->stop();
  delete filesServer;
  filesServer = nullptr;
  Serial.println("files: stopped");
}

// On the loop: the server runs while the page is on screen and the WiFi is up.
static void filesTick() {
  bool want = filesWanted();
  if (want && !filesServer) {
    filesStart();
    render(false);
  } else if (!want && filesServer) {
    filesStop();
    if (screen == SCREEN_APP && app == APP_SETTINGS && settingsPage == SP_FILES) render(false);
    if (screen == SCREEN_APP && app == APP_ARTICLES) render(false);  // fork
  }
  if (filesServer) filesServer->handleClient();
}

// Settings > Files over WiFi, under its back row: the address, the PIN, a QR code.
static void drawFiles() {
  int top = BODY_Y + 6 + 58, x = LIST_LEFT + 4;
  if (!filesServer) {
    std::vector<String> l = wrapped(&FreeSans12pt7b, T(netUp() ? S_FILES_STARTING : S_FILES_NO_WIFI), W - 2 * x);
    for (size_t i = 0; i < l.size(); i++) text(x, top + 40 + 30 * i, &FreeSans12pt7b, l[i].c_str());
    return;
  }
  String url = filesUrl(), link = url + "?pin=" + filesPin, shown = url.substring(7, url.length() - 1);
  int qr = TALL ? 220 : 200, width = TALL ? W - 2 * x : W - qr - 3 * x;
  int y = top + 34;
  for (const String &l : wrapped(&FreeSans12pt7b, T(S_FILES_OPEN), width)) {
    text(x, y, &FreeSans12pt7b, l.c_str());
    y += 30;
  }
  y += 34;
  text(x, y, &FreeSansBold24pt7b, fitted(&FreeSansBold24pt7b, shown, width).c_str());
  y += 58;
  text(x, y, &FreeSans12pt7b, T(S_FILES_PIN));
  text(x + textW(&FreeSans12pt7b, T(S_FILES_PIN)) + 16, y + 6, &FreeSansBold24pt7b, filesPin.c_str());
  y += 48;
  String said = filesSaid.length() ? filesSaid : String(T(S_FILES_ON));
  for (const String &l : wrapped(&FreeSans12pt7b, said, width)) {
    if (y > H - 20) break;
    text(x, y, &FreeSans12pt7b, l.c_str());
    y += 30;
  }
  int qx = TALL ? (W - qr) / 2 : W - qr - x, qy = TALL ? y + 10 : top + 10;
  if (qy + qr <= H - 10) drawQr(qx, qy, qr, link.c_str());
}
