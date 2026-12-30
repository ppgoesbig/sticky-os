// Fork: Ask, a small AI chat on the same key and service as the notes
// (openai.api_key, ai.base_url).
//
//   hold OK, anywhere        Ask opens and listens until OK is let go (Settings > OK button)
//   the microphone button    listens until the screen is tapped again
//   the keyboard button      type a question
//   the + button             a new chat
//   the list button          the saved chats, to open one again
//   the model's name         the AI model, and web search
//   a tap on the answer      its next page, when it has more than one
//   a tap on the question,   the chat's earlier questions
//   or a swipe up or down
//
// Threads: asking while an earlier question is on screen replies to that
// question. The reply follows it, not the chat's last answer: only that
// question and the ones it came from go with it, so one chat can hold
// several threads ("2 of 5" turns "5 of 5, re 2"). Asking with the last
// question on screen carries on as before.
//
// With OpenRouter as the AI service (ai.base_url on openrouter.ai) the model
// is picked here, from a short list, and web search can be on; with any other
// service Ask uses the notes' model (notes.ai_model).
//
// Each chat is saved in LittleFS, /ask/000012.txt, the newest ASK_KEEP_CHATS of
// them. The first line: "v1", the model, when it started and when it was last
// saved (epoch seconds, 0: not known), how many questions, the first question;
// then a "Q" line and an "A" line for each question and answer, tab after the
// letter, with \\, \n and \t escaped; an "R" line after a reply's "A" line
// gives the number (from 0) of the question it replies to, when that isn't the
// one just before it. The last few questions and answers of the thread go with
// each new question, so "and tomorrow?" works. Asking to remember
// something ("remind me to call Sam") puts it on the Notes list too.
// askTyping and askMode are with the other apps' state in sticky-os.ino.

struct AskTurn {
  String q, a;
  int parent;  // the question this one follows (index in askTurns); -1: the chat's first
};
static std::vector<AskTurn> askTurns;     // the chat on screen, oldest first
static const size_t ASK_KEEP = 6;         // turns sent with a question
static const size_t ASK_MAX_TURNS = 40;   // turns kept in a chat
static const int ASK_KEEP_CHATS = 30;     // chats kept
static const int ASK_STRIP = 72;          // the bottom strip: the model and the buttons
static bool askListening;                 // the microphone is on: its button shows filled
static String askSay;                     // over the strip: why it failed, "Cancelled."; empty: nothing
static int askPage, askPages = 1;         // the answer's page shown, and how many it had when drawn
static int askShown = -1;                 // the question on screen; -1: the last
static int askChatId = -1;                // the chat's file number; -1: not saved yet
static uint32_t askChatStarted;           // when it started (epoch seconds; 0: not known)
static int askQuestionEnd, askPillEnd;    // as drawn: the question's foot, the model button's right edge
static int askReplyTo = -1;               // the question being answered now follows; -1: none (a new chat)

// The models offered on OpenRouter, the first the default: quick and cheap first.
// Muse Ember, GPT-6.1 Terra, Gemini 4 Neon and GPT-6.2 Sol were the cheap and
// fast end of Artificial Analysis's cost and speed frontier on Dec 8, 2026.
// Muse Ember 1.1 is the default since Dec 11, 2026: smarter than Muse Ember, and
// on OpenRouter only as a free variant so far (":free", rate limited). When it
// fails or is over its limits, the same question goes to Muse Ember once
// (askFallbackModel in notes.cpp), so an answer still comes. A pick that's no
// longer listed (GPT-5.4 mini, Gemini 3.8 Flash) falls back to the first.
static const int ASK_MODEL_COUNT = 7;
static const char *const ASK_MODEL_IDS[ASK_MODEL_COUNT] = {"meta/muse-ember-1.1:free",   "meta/muse-ember",      "anthropic/claude-haiku-5.5",
                                                           "openai/gpt-6.1-terra",       "google/gemini-4-neon", "openai/gpt-6.2-sol",
                                                           "anthropic/claude-sonnet-5.5"};
static const char *const ASK_MODEL_NAMES[ASK_MODEL_COUNT] = {"Muse Ember 1.1", "Muse Ember",  "Claude Haiku 5.5", "GPT-6.1 Terra",
                                                             "Gemini 4 Neon",  "GPT-6.2 Sol", "Claude Sonnet 5.5"};
static const StrId ASK_MODEL_HINTS[ASK_MODEL_COUNT] = {S_ASK_M_EMBER11, S_ASK_M_EMBER, S_ASK_M_HAIKU, S_ASK_M_TERRA,
                                                       S_ASK_M_NEON,    S_ASK_M_SOL,   S_ASK_M_SONNET};
static const int ASK_ROW_NEW = -2, ASK_ROW_CLEAR = -3;  // the Chats page's own rows

static String askPick;      // prefs "askmodel": one of ASK_MODEL_IDS, "=" the notes' model, "" the first
static bool askWeb = true;  // prefs "askweb": OpenRouter's web search
static bool askClearArmed;  // Chats: "Delete all chats" was tapped once
static bool askStarted;     // the last chat opened again if it was recent
static bool askPrefsRead;   // askPick and askWeb are read

static int askMicX() { return W - MIC_R - 24; }
static int askTypeX() { return W - 3 * MIC_R - 44; }
static int askNewX() { return W - 5 * MIC_R - 64; }
static int askChatsX() { return W - 7 * MIC_R - 84; }

static bool askRouter() { return cfg::str("ai.base_url").indexOf("openrouter.ai") >= 0 && !cfg::str("openai.relay_host").length(); }

// The model Ask uses now.
static String askModelId() {
  String notes = cfg::str("notes.ai_model");
  if (!askRouter() || askPick == "=") return notes;
  for (int i = 0; i < ASK_MODEL_COUNT; i++)
    if (askPick == ASK_MODEL_IDS[i]) return askPick;
  return ASK_MODEL_IDS[0];
}

static String askModelName(const String &id) {
  for (int i = 0; i < ASK_MODEL_COUNT; i++)
    if (id == ASK_MODEL_IDS[i]) return ASK_MODEL_NAMES[i];
  return id.substring(id.lastIndexOf('/') + 1);  // "openai/gpt-5-mini": "gpt-5-mini"
}

static bool askWebOn() { return askRouter() && askWeb; }

// For Settings > AI: the model's name, the web search switch.
static String askModelSummary() {
  askPrefsLoad();
  return askModelName(askModelId());
}
static bool askWebSwitch() {
  askPrefsLoad();
  return askWeb;
}
static void askWebToggle() {
  askPrefsLoad();
  askWeb = !askWeb;
  prefs.putBool("askweb", askWeb);
  Serial.printf("ask: web search %s\n", askWeb ? "on" : "off");
}

// ---- saved chats

static String askPath(int id) {
  char p[24];
  snprintf(p, sizeof p, "/ask/%06d.txt", id);
  return p;
}

static String askEsc(const String &s) {
  String o;
  o.reserve(s.length() + 8);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '\\') o += "\\\\";
    else if (c == '\n') o += "\\n";
    else if (c == '\t') o += "\\t";
    else if (c != '\r') o += c;
  }
  return o;
}

static String askUnesc(const String &s) {
  String o;
  o.reserve(s.length());
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '\\' && i + 1 < s.length()) {
      char n = s[++i];
      o += n == 'n' ? '\n' : n == 't' ? '\t' : n;
    } else o += c;
  }
  return o;
}

// The saved chats' numbers, newest first.
static std::vector<int> askChatIds() {
  std::vector<int> ids;
  File dir = LittleFS.open("/ask");
  if (!dir || !dir.isDirectory()) return ids;
  for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
    String name = f.name();
    name = boardlock::plainName(name.substring(name.lastIndexOf('/') + 1));  // "000012.txt"
    int id = name.toInt();
    if (id > 0 && name.endsWith(".txt")) ids.push_back(id);
  }
  std::sort(ids.begin(), ids.end(), [](int a, int b) { return a > b; });
  ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
  return ids;
}

// The first line's fields, split at its tabs.
static std::vector<String> askHeadFields(const String &head) {
  std::vector<String> out;
  int from = 0;
  while (true) {
    int tab = head.indexOf('\t', from);
    out.push_back(head.substring(from, tab < 0 ? head.length() : tab));
    if (tab < 0) return out;
    from = tab + 1;
  }
}

// The chat on screen to flash (on the loop, after each answer). A new chat
// takes the next number, and the oldest go when there are ASK_KEEP_CHATS.
static void askSave() {
  if (askTurns.empty()) return;
  uint32_t now = timeKnown() ? (uint32_t)time(nullptr) : 0;
  if (askChatId < 0) {
    askChatId = (prefs.isKey("askseq") ? prefs.getInt("askseq", 0) : 0) + 1;
    prefs.putInt("askseq", askChatId);
    askChatStarted = now;
    auto ids = askChatIds();
    for (size_t i = ASK_KEEP_CHATS - 1; i < ids.size(); i++) boardlock::fileRemove(askPath(ids[i]).c_str());
  }
  LittleFS.mkdir("/ask");
  char head[96];
  snprintf(head, sizeof head, "\t%lu\t%lu\t%u\t", (unsigned long)askChatStarted, (unsigned long)now, (unsigned)askTurns.size());
  String all = "v1\t" + String(askModelId()) + head + askEsc(askTurns[0].q.substring(0, 160)) + "\n";
  for (size_t i = 0; i < askTurns.size(); i++) {
    const AskTurn &t = askTurns[i];
    all += "Q\t" + askEsc(t.q) + "\nA\t" + askEsc(t.a) + "\n";
    if (t.parent != (int)i - 1) all += "R\t" + String(t.parent) + "\n";
  }
  if (!boardlock::fileWrite(askPath(askChatId).c_str(), all.c_str(), all.length())) {
    Serial.println("ask: can't save the chat");
    return;
  }
  prefs.putInt("askopen", askChatId);
}

static void askNew() {
  askTurns.clear();
  askChatId = -1;
  askChatStarted = 0;
  askShown = -1;
  askPage = 0;
  askSay = "";
}

// A saved chat back on screen; false: it couldn't be read.
static bool askLoad(int id) {
  boardlock::Bytes f;
  String line;
  if (!boardlock::fileRead(askPath(id).c_str(), f) || !f.line(line)) return false;
  auto head = askHeadFields(line);
  if (head.size() < 3 || head[0] != "v1") return false;
  askNew();
  while (f.line(line)) {
    if (line.startsWith("Q\t")) askTurns.push_back({askUnesc(line.substring(2)), "", (int)askTurns.size() - 1});
    else if (line.startsWith("A\t") && askTurns.size()) askTurns.back().a = askUnesc(line.substring(2));
    else if (line.startsWith("R\t") && askTurns.size()) {
      int p = line.substring(2).toInt(), last = askTurns.size() - 1;
      askTurns.back().parent = p >= -1 && p < last ? p : last - 1;  // only ever an earlier question
    }
  }
  askChatId = id;
  askChatStarted = strtoul(head[2].c_str(), nullptr, 10);
  prefs.putInt("askopen", id);
  Serial.printf("ask: chat %d open, %u questions\n", id, (unsigned)askTurns.size());
  return true;
}

// Once, when Ask first shows: the settings, and the last chat again when it
// was saved in the last two hours (a sleep restarts the board).
static void askPrefsLoad() {
  if (askPrefsRead) return;
  askPrefsRead = true;
  if (prefs.isKey("askmodel")) askPick = prefs.getString("askmodel", "");
  if (prefs.isKey("askweb")) askWeb = prefs.getBool("askweb", true);
}

static void askStart() {
  if (askStarted) return;
  askStarted = true;
  askPrefsLoad();
  if (!askTurns.empty() || !prefs.isKey("askopen") || !timeKnown()) return;
  int id = prefs.getInt("askopen", 0);
  boardlock::Bytes f;
  String line;
  if (!boardlock::fileRead(askPath(id).c_str(), f) || !f.line(line)) return;
  auto head = askHeadFields(line);
  uint32_t saved = head.size() > 3 ? strtoul(head[3].c_str(), nullptr, 10) : 0;
  if (saved && (uint32_t)time(nullptr) - saved < 2 * 3600) askLoad(id);
}

// The Chats page's rows: each chat's first question, when, the model, how many questions.
struct AskChatInfo {
  int id;
  uint32_t when;
  int turns;
  String model, title;
};
static std::vector<AskChatInfo> askIndex;

static void askIndexLoad() {
  askIndex.clear();
  for (int id : askChatIds()) {
    boardlock::Bytes f;
    String line;
    if (!boardlock::fileRead(askPath(id).c_str(), f) || !f.line(line)) continue;
    auto head = askHeadFields(line);
    if (head.size() < 6 || head[0] != "v1") continue;
    askIndex.push_back({id, (uint32_t)strtoul(head[2].c_str(), nullptr, 10), (int)head[4].toInt(), head[1], askUnesc(head[5])});
  }
}

static void askClearAll() {
  for (int id : askChatIds()) boardlock::fileRemove(askPath(id).c_str());
  prefs.remove("askopen");
  askIndex.clear();
  askNew();
  Serial.println("ask: every chat deleted");
}

// ---- the request

// The question a new one follows: the one on screen, or the last.
static int askThreadTip() {
  int n = askTurns.size();
  return askShown >= 0 && askShown < n ? askShown : n - 1;
}

// A reply's thread: `tip` and the questions it came from, the last ASK_KEEP, oldest first.
static std::vector<int> askThread(int tip) {
  std::vector<int> chain;
  for (int i = tip; i >= 0 && i < (int)askTurns.size() && chain.size() < ASK_KEEP; i = askTurns[i].parent) chain.insert(chain.begin(), i);
  return chain;
}

// The last few questions and answers of the thread that ends at `tip`, as chat messages.
static String askHistoryJson(int tip) {
  String h;
  for (int i : askThread(tip)) {
    if (h.length()) h += ",";
    h += "{\"role\":\"user\",\"content\":\"" + jsonEscape(askTurns[i].q) + "\"},{\"role\":\"assistant\",\"content\":\"" +
         jsonEscape(askTurns[i].a.substring(0, 1500)) + "\"}";
  }
  return h;
}

// What the AI is told about the person: the time, the town.
static String askAbout() {
  String c;
  if (timeKnown()) {
    time_t t = time(nullptr);
    char d[64];
    tStrftime(d, sizeof d, "%A %e %B %Y, %H:%M", localtime(&t));
    c += String("It is now ") + d + " where the person is.\n";
  }
  String place = cfg::str("weather.place");
  if (place.length()) c += "The person is in or near " + place + ".\n";
  return c;
}

// Markdown the AI used anyway, as plain text: **bold**, `code`, # headings, [text](link).
static String askPlain(const String &s) {
  String o;
  o.reserve(s.length());
  bool lineStart = true;
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (lineStart) {
      size_t j = i;
      while (j < s.length() && s[j] == '#') j++;
      if (j > i && j < s.length() && s[j] == ' ') {  // a heading: its words
        i = j;
        continue;
      }
      if ((c == '*' || c == '+') && i + 1 < s.length() && s[i + 1] == ' ') {  // a bullet: a dash
        o += '-';
        lineStart = false;
        continue;
      }
    }
    lineStart = c == '\n';
    if ((c == '*' || c == '_') && i + 1 < s.length() && s[i + 1] == c) {
      i++;
      continue;
    }
    if (c == '`') continue;
    if (c == '[') {  // [text](link): the text
      int close = s.indexOf("](", i);
      int end = close > 0 ? s.indexOf(')', close) : -1;
      int nl = s.indexOf('\n', i);
      if (close > 0 && end > close && (nl < 0 || nl > end)) {
        o += s.substring(i + 1, close);
        i = end;
        continue;
      }
    }
    if (c == '(' && s.substring(i + 1, i + 9).startsWith("http")) {  // a link in brackets: left out
      int end = s.indexOf(')', i);
      if (end > 0) {
        while (o.endsWith(" ")) o.remove(o.length() - 1);
        i = end;
        continue;
      }
    }
    o += c;
  }
  return o;
}

// ---- drawing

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

static void askRoundButton(int cx, int cy) {
  canvas->drawCircle(cx, cy, MIC_R, INK);
  canvas->drawCircle(cx, cy, MIC_R - 1, INK);
}

static void askNewButton(int cx, int cy) {  // a plus: a new chat
  askRoundButton(cx, cy);
  canvas->fillRect(cx - 9, cy - 1, 19, 3, INK);
  canvas->fillRect(cx - 1, cy - 9, 3, 19, INK);
}

static void askChatsButton(int cx, int cy) {  // a list: the saved chats
  askRoundButton(cx, cy);
  for (int i = -1; i <= 1; i++) {
    canvas->fillCircle(cx - 8, cy + i * 7, 2, INK);
    canvas->fillRect(cx - 3, cy + i * 7 - 1, 13, 3, INK);
  }
}

// The model's name in a rounded box, from x to at most `right`; its right edge.
static int askModelButton(int x, int cy, int right) {
  String name = askModelName(askModelId());
  int h = 2 * MIC_R, room = right - x - 70;
  if (room < 30) return x;
  name = fitted(&FreeSans12pt7b, name, room);
  int w = textW(&FreeSans12pt7b, name.c_str()) + 70;
  canvas->drawRoundRect(x, cy - h / 2, w, h, h / 2, INK);
  canvas->drawRoundRect(x + 1, cy - h / 2 + 1, w - 2, h - 2, h / 2 - 1, INK);
  sparkle(x + 24, cy, 10);
  text(x + 40, cy + 8, &FreeSans12pt7b, name.c_str());
  thickLine(x + w - 24, cy - 3, x + w - 19, cy + 3, 2);  // a small chevron down: a choice
  thickLine(x + w - 19, cy + 3, x + w - 14, cy - 3, 2);
  return x + w;
}

static std::vector<ListRow> askListRows() {
  std::vector<ListRow> rows;
  auto add = [&](int kind, int id, int icon, String title, String summary, bool on = false) {
    rows.push_back({kind, id, icon, title, summary, on});
  };
  if (askMode == ASK_MODELS) {
    add(ROW_BACK, -1, -1, T(S_ASK_MODEL), "");
    if (!askRouter()) {
      add(ROW_INFO, -1, -1, askModelName(askModelId()), T(S_ASK_MODEL_FIXED));
      return rows;
    }
    String now = askModelId();
    bool same = askPick == "=";
    for (int i = 0; i < ASK_MODEL_COUNT; i++) add(ROW_RADIO, i, -1, ASK_MODEL_NAMES[i], T(ASK_MODEL_HINTS[i]), !same && now == ASK_MODEL_IDS[i]);
    add(ROW_RADIO, -1, -1, T(S_ASK_MODEL_NOTES), askModelName(cfg::str("notes.ai_model")), same);
    add(ROW_HEADER, -1, -1, "", "");
    add(ROW_SWITCH, 0, -1, T(S_ASK_WEB), T(S_ASK_WEB_HINT), askWeb);
    return rows;
  }
  add(ROW_BACK, -1, -1, T(S_ASK_CHATS), "");
  add(ROW_LINK, ASK_ROW_NEW, SI_ADD, T(S_ASK_NEW_CHAT), "");
  if (askIndex.empty()) add(ROW_INFO, -1, -1, "", T(S_ASK_NO_CHATS));
  for (const AskChatInfo &c : askIndex) {
    char when[48] = "";
    if (c.when) {
      time_t t = c.when;
      tStrftime(when, sizeof when, T(S_FMT_DAY_DATE_TIME), localtime(&t));
    }
    String about = String(when) + (when[0] ? ", " : "") + askModelName(c.model) + ", " + TP(S_ASK_N_QUESTIONS, c.turns);
    add(ROW_LINK, c.id, -1, c.title.length() ? c.title : String("..."), about);
  }
  if (!askIndex.empty()) {
    add(ROW_HEADER, -1, -1, "", "");
    add(ROW_LINK, ASK_ROW_CLEAR, -1, T(askClearArmed ? S_ASK_CLEAR_SURE : S_ASK_CLEAR), "");
  }
  return rows;
}

static void drawAsk() {
  askStart();
  if (askTyping) return keyboardDraw(noteKb, BODY_Y + 4);
  if (askMode != ASK_CHAT) return drawList(askListRows());
  int stripY = H - ASK_STRIP, left = 30, width = W - 60;

  // What went wrong (or "Cancelled."), over the strip, two lines at most.
  std::vector<String> said;
  if (askSay.length()) {
    said = wrapped(&FreeSans12pt7b, askSay, width);
    if (said.size() > 2) {
      said[1] = fitted(&FreeSans12pt7b, said[1] + " " + said[2], width);
      said.resize(2);
    }
  }
  // An earlier question on screen: say that asking now replies to it.
  if (said.empty() && askTurns.size() > 1 && askShown >= 0 && askShown < (int)askTurns.size() - 1)
    said.push_back(fitted(&FreeSans12pt7b, TF(S_ASK_REPLY_HINT, askShown + 1), width));
  int sayTop = stripY - (said.empty() ? 0 : 30 * (int)said.size() + 12);
  for (size_t i = 0; i < said.size(); i++) text(left, sayTop + 28 + 30 * i, &FreeSans12pt7b, said[i].c_str());

  askPages = 1;
  askQuestionEnd = 0;
  if (askTurns.empty()) {
    int mid = BODY_Y + (sayTop - BODY_Y) / 2;
    sparkle(W / 2, mid - 70, 34);
    textCentre(W / 2, mid + 10, &FreeSansBold24pt7b, T(S_ASK_EMPTY));
    textCentre(W / 2, mid + 52, &FreeSans12pt7b, fitted(&FreeSans12pt7b, T(S_ASK_EMPTY_HINT), width).c_str());
  } else {
    int n = askTurns.size(), at = askShown < 0 || askShown >= n ? n - 1 : askShown;
    const AskTurn &turn = askTurns[at];
    int y = BODY_Y + 34, qWidth = width - 20;
    if (n > 1) {  // which question of the chat: "2 of 5", or "5 of 5, re 2" for a reply to an earlier one
      String where = turn.parent >= 0 && turn.parent != at - 1 ? TF(S_ASK_TURN_REPLY, at + 1, n, turn.parent + 1) : TF(S_ASK_TURN_N, at + 1, n);
      textRight(left + width, y, &FreeSans12pt7b, where.c_str());
      qWidth -= textW(&FreeSans12pt7b, where.c_str()) + 20;
    }
    // The question: bold, beside a bar, two lines at most.
    std::vector<String> q = wrapped(&FreeSansBold12pt7b, turn.q, qWidth);
    int nq = max(1, min<int>(2, q.size()));
    for (int i = 0; i < (int)q.size() && i < 2; i++) {
      String line = i == 1 && q.size() > 2 ? fitted(&FreeSansBold12pt7b, q[1] + " " + q[2], qWidth) : q[i];
      text(left + 18, y + 30 * i, &FreeSansBold12pt7b, line.c_str());
    }
    canvas->fillRect(left, y - 22, 5, 30 * nq - 2, INK);
    // The answer: 18 pt when it fits, else 12 pt, a page at a time.
    int top = y + 30 * (nq - 1) + 22, bottom = sayTop - 8;
    askQuestionEnd = top;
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

  // The strip: the model, the answer's page, and the buttons.
  canvas->drawFastHLine(30, stripY, W - 60, INK);
  int cy = stripY + ASK_STRIP / 2;
  micButton(askMicX(), cy, askListening);
  typeButton(askTypeX(), cy);
  askChatsButton(askChatsX(), cy);
  if (!askTurns.empty()) askNewButton(askNewX(), cy);
  int room = askChatsX() - MIC_R - 16;
  if (askPages > 1) {
    char page[24];
    snprintf(page, sizeof page, "%d / %d", askPage + 1, askPages);
    textRight(room, cy + 8, &FreeSans12pt7b, page);
    room -= textW(&FreeSans12pt7b, page) + 16;
  }
  askPillEnd = askModelButton(30, cy, room);
}

// ---- asking

// `stay`: asked from another screen, which stays up meanwhile.
static void askSend(int16_t *pcm, size_t samples, const String &typed, bool stay = false) {
  String why;
  askReplyTo = askThreadTip();
  String history = askHistoryJson(askReplyTo);
  askPage = 0;
  askShown = -1;
  if (!netUp()) {
    free(pcm);
    askSay = T(S_N_GAME_NO_WIFI);
  } else if (!notesStartAsk(pcm, samples, typed, askAbout(), history, askModelId(), askWebOn(), why)) askSay = why;
  else askSay = "";
  voiceBusy = notesBusy();
  if (stay && askSay.length()) return voiceSay(askSay);
  voiceAway = stay;
  render(false);
}

// Listening, from OK held (until it's let go) or the microphone button (until a tap).
static void askVoice(bool byTouch) {
  if (app != APP_ASK || screen != SCREEN_APP) askShown = -1;  // from elsewhere: carry on from the last question
  bool stay = !byTouch && voiceCanStay(APP_ASK);  // the page you're on stays until the answer is there
  if (notesBusy() && stay) return voiceAway ? (void)0 : voiceSay(T(S_N_STILL_FINISHING));
  if (!stay) app = APP_ASK, screen = SCREEN_APP;
  askTyping = false;
  askMode = ASK_CHAT;
  askStart();
  if (notesBusy()) {  // the last question (or note) is still on the network
    askSay = T(S_N_STILL_FINISHING);
    if (byTouch) waitForLift();
    render(false);
    return;
  }
  voiceBusy = true;  // no update check meanwhile
  askListening = true;
  listenHint = T(byTouch ? S_LISTEN_HINT : S_LISTEN_HINT_OK);
  if (stay) voiceBannerShow();
  else render(false);
  int16_t *pcm = nullptr;
  micTapPhase = 0;
  size_t samples = byTouch ? voiceRecord(keepListeningTouch, &pcm) : voiceRecord([] { return digitalRead(PIN_BTN_OK) == LOW; }, &pcm);
  askListening = false;
  listenHint = nullptr;
  if (byTouch) waitForLift();
  beep(2000, 40);
  if (samples < 16000 / 2) {  // under half a second: a slip
    free(pcm);
    voiceBusy = notesBusy();
    askSay = samples ? T(S_TOO_SHORT_SENT) : micError();
    if (stay) return voiceSay(askSay);
    render(false);
    return;
  }
  askSend(pcm, samples, "", stay);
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
    int parent = askReplyTo < (int)askTurns.size() ? askReplyTo : (int)askTurns.size() - 1;
    askTurns.push_back({textFold(heard), askFold(askPlain(answer)), parent});
    while (askTurns.size() > ASK_MAX_TURNS) {  // the oldest goes: the numbers after it move down one
      askTurns.erase(askTurns.begin());
      for (AskTurn &t : askTurns) t.parent = max(-1, t.parent - 1);
    }
    askSay = "";
    askPage = 0;
    askShown = -1;
    askSave();
  }
  if (screen == SCREEN_APP && app == APP_ASK) render(false);
}

static bool askThinking() { return notesPending() && notesJobIsAsk(notesKind()); }

static void askCancel() {
  notesCancel();
  askSay = T(S_CANCELLED);
  render(false);
}

// ---- taps, swipes, OK

static void askOpenList(int mode) {
  askMode = mode;
  askClearArmed = false;
  listPage = 0;
  if (mode == ASK_CHATS) askIndexLoad();
  render(false);
}

static void askListTap(int y) {
  int i = listRowAt(y);
  if (i < 0) return;
  ListRow r = listShown[i];
  if (r.kind == ROW_BACK) {
    askMode = ASK_CHAT;
    return render(false);
  }
  if (askMode == ASK_MODELS) {
    if (r.kind == ROW_RADIO) {
      askPick = r.id < 0 ? String("=") : String(ASK_MODEL_IDS[r.id]);
      prefs.putString("askmodel", askPick);
      Serial.printf("ask: the model is %s\n", askModelId().c_str());
      askMode = ASK_CHAT;
    } else if (r.kind == ROW_SWITCH) {
      askWeb = !askWeb;
      prefs.putBool("askweb", askWeb);
      Serial.printf("ask: web search %s\n", askWeb ? "on" : "off");
    } else return;
    return render(false);
  }
  if (r.kind != ROW_LINK) return;
  if (r.id == ASK_ROW_CLEAR) {
    if (!askClearArmed) {
      askClearArmed = true;
      return render(false);
    }
    askClearAll();
  } else if (r.id == ASK_ROW_NEW) askNew();
  else if (!askLoad(r.id)) askSay = T(S_ASK_CANT_OPEN);
  askMode = ASK_CHAT;
  render(false);
}

// An earlier (by -1) or later (+1) question of the chat.
static void askStep(int by) {
  int n = askTurns.size(), at = askShown < 0 ? n - 1 : askShown;
  at = ((at + by) % n + n) % n;
  askShown = at == n - 1 ? -1 : at;
  askPage = 0;
  render(false);
}

static void askTap(int x, int y) {
  if (askTyping) return askTypedResult(keyboardTap(noteKb, x, y));
  if (askThinking()) return askCancel();  // the Thinking card says "tap to cancel"
  if (askMode != ASK_CHAT) return askListTap(y);
  if (y > H - ASK_STRIP - 6) {
    if (abs(x - askMicX()) <= MIC_R + 12) return askVoice(true);
    if (abs(x - askTypeX()) <= MIC_R + 12) return askType();
    if (abs(x - askChatsX()) <= MIC_R + 12) return askOpenList(ASK_CHATS);
    if (!askTurns.empty() && abs(x - askNewX()) <= MIC_R + 12) {
      askNew();
      return render(false);
    }
    if (x < askPillEnd + 10) return askOpenList(ASK_MODELS);
    return;
  }
  if (askTurns.size() > 1 && y < askQuestionEnd) return askStep(-1);
  if (askPages > 1) {
    askPage = (askPage + 1) % askPages;
    render(false);
  }
}

// A swipe in Ask; false: not Ask's (sideways: the next app).
static bool askSwipe(int dx, int dy) {
  if (askTyping) return true;  // a sloppy tap mustn't change app
  bool vertical = abs(dy) > abs(dx);
  if (!vertical) return false;
  if (askMode != ASK_CHAT) {
    listScroll(dy < 0 ? 1 : -1);
    return true;
  }
  if (askTurns.size() > 1) {
    askStep(dy > 0 ? -1 : 1);  // down: the question before, as a list scrolls
    return true;
  }
  return false;
}

// OK pressed in Ask (with OK set to the app's action, or while typing or thinking).
static void askOk() {
  if (askTyping) return askTypedResult(KB_DONE);
  if (askThinking()) return askCancel();
  if (askMode != ASK_CHAT) askMode = ASK_CHAT;  // a list: back to the chat
  else if (askPages > 1) askPage = (askPage + 1) % askPages;
  render(false);
}
