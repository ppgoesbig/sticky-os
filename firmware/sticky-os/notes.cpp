#include "notes.h"

#include <algorithm>
#include <memory>

#include <ESP_I2S.h>
#include <HTTPClient.h>
#include <LittleFS.h>
#include <WiFiClientSecure.h>

#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "freertos/idf_additions.h"

#include "config.h"
#include "dictation.h"
#include "measure.h"
#include "notesimport.h"
#include "notetitle.h"
#include "glyphs.h"
#include "i18n.h"
#include "json.h"
#include "net.h"
#include "pins.h"
#include "recipes.h"
#include "settings.h"
#include "voicecmd.h"

// An error reply for the log: its first n characters, with any API key in it
// ("Incorrect API key provided: sk-proj-abc...xyz") cut to "sk-...", so a
// pasted log never carries part of a key.
static String logSafe(const String &reply, unsigned n) {
  String s = reply.substring(0, n);
  for (int at = s.indexOf("sk-"); at >= 0; at = s.indexOf("sk-", at + 3)) {
    int end = at + 3;
    while (end < (int)s.length() && (isalnum((unsigned char)s[end]) || s[end] == '-' || s[end] == '_' || s[end] == '*')) end++;
    s = s.substring(0, at + 3) + "..." + s.substring(end);
  }
  return s;
}

static const int RATE = 16000;
static const size_t MAX_ITEMS = 60;  // fork: 40 before subnotes
static const char *FILE_PATH = "/notes.txt";
static std::vector<NoteItem> items;
static bool storage;
static VoiceCmd heardCmd;  // fork: the last finished note's command (VC_NONE: none), for notesTakeCommand()
static bool commandsOn;    // fork: applyAnswer() may take TIMER: and OPEN: lines (a note said just now)
static uint32_t listGen;  // bumps on every change: an AI answer about an older list mustn't renumber it
static bool demoActive;   // demo mode: the made-up list lives in RAM only, never written to the flash

std::vector<NoteItem> &notesItems() { return items; }

// Fork: `kind` with the two older flags kept in step (the rest of the board reads them).
static void setKind(NoteItem &it, uint8_t kind) {
  it.kind = kind < NK_KINDS ? kind : NK_NOTE;
  it.task = it.kind == NK_TASK || it.kind == NK_SHOP;
  it.feature = it.kind == NK_FEATURE;
  if (!it.task) it.done = false;
}

static NoteItem made(uint8_t kind, const String &text, uint32_t added, bool done = false) {
  NoteItem it = {false, false, text, added};
  setKind(it, kind);
  it.done = it.task && done;
  return it;
}

void notesDemo(bool on) {
  static std::vector<NoteItem> real;
  static bool active;
  if (on == active) return;
  active = demoActive = on;
  if (!on) {
    items = real;
    return;
  }
  real = items;
  uint32_t t = time(nullptr);
  items = {made(NK_TASK, "Book the car service", t - 7200), made(NK_TASK, "Water the plants", t - 9000),
           made(NK_SHOP, "Oat milk", t - 3600), made(NK_NOTE, "Guest WiFi is on the fridge door", t - 86400),
           made(NK_MEASURE, "Bookshelf 80 x 30 x 180 cm", t - 90000), made(NK_TASK, "Pay the electricity bill", t - 260000, true)};
}

// Fork: the kinds' letters in the file. T and N as before; F a feature request, Q a question.
static const char KIND_CHARS[NK_KINDS + 1] = "TSNMFQ";

// Fork: a note's subnotes. Ids are only kept for notes that hold some.
static int indexOfId(uint16_t id) {
  if (!id) return -1;
  for (size_t i = 0; i < items.size(); i++)
    if (items[i].id == id) return i;
  return -1;
}

static uint16_t newId() {
  uint16_t top = 0;
  for (const NoteItem &i : items) top = max(top, i.id);
  return top + 1;
}

static int childCount(const NoteItem &it) {
  if (!it.id) return 0;
  int n = 0;
  for (const NoteItem &i : items) n += i.parent == it.id;
  return n;
}

// One level only, and no subnote left under a note that has gone: it moves
// up to the list itself, so nothing is ever lost.
static void tidy() {
  for (NoteItem &i : items) {
    int p = indexOfId(i.parent);
    if (i.parent && (p < 0 || items[p].parent || &items[p] == &i)) i.parent = 0;
  }
}

// One item a line: "T0 @1794500000 text" (task, not done, added then), "T1 ..." (done),
// "N0 ..." (note), "F0 ..." (fork: a feature request; read as a note before).
// Fork: "S0" shopping, "M0" a measurement (older boards read both as notes),
// and "@1794500000:12:0" / "@1794500000:0:12": a note that holds subnotes
// (id 12), or a subnote under note 12. Older boards read the time and the
// text alike and show subnotes as notes. Older lines have no "@time".
// After the text, a tab and the person's own words, when they differ (`said`).
static String lineOf(const NoteItem &i) {
  uint16_t id = childCount(i) ? i.id : 0;
  char head[40];
  snprintf(head, sizeof head, "%c%c @%lu", KIND_CHARS[i.kind < NK_KINDS ? i.kind : NK_NOTE], i.done ? '1' : '0', (unsigned long)i.added);
  String line = head;
  if (id || i.parent) line += ":" + String(id) + ":" + String(i.parent);
  line += " " + i.text;
  if (i.said.length()) line += "\t" + i.said;
  return line + "\n";
}

static void save() {
  listGen++;
  if (!storage || demoActive) return;  // demo: the owner's saved list stays as it was
  // A new file, then renamed over the old one: a full flash keeps the old list.
  static const char *TMP = "/notes.tmp";
  File f = LittleFS.open(TMP, "w");
  if (!f) return;
  bool ok = true;
  for (const NoteItem &i : items) ok = ok && f.print(lineOf(i)) > 0;
  f.close();
  // (LittleFS renames over an existing file; if it ever refused, the old one goes first.)
  if (ok && !LittleFS.rename(TMP, FILE_PATH)) ok = LittleFS.remove(FILE_PATH) && LittleFS.rename(TMP, FILE_PATH);
  if (!ok) {
    LittleFS.remove(TMP);
    Serial.println("notes: couldn't save the list (storage full?): the last saved one stays");
  }
}

void notesBegin() {
  storage = LittleFS.begin(true);  // formats the first time
  if (!storage) {
    Serial.println("notes: no storage, the list won't survive a restart");
    return;
  }
  File f = LittleFS.open(FILE_PATH, "r");
  while (f && f.available()) {
    String line = f.readStringUntil('\n');
    if (line.length() < 4) continue;
    const char *k = strchr(KIND_CHARS, line[0]);
    NoteItem it = made(k ? k - KIND_CHARS : NK_NOTE, line.substring(3), 0, line[1] == '1');
    if (it.text.startsWith("@")) {
      int space = it.text.indexOf(' ');
      char *after = nullptr;
      it.added = strtoul(it.text.c_str() + 1, &after, 10);
      if (after && *after == ':') {  // fork: ":id:parent"
        it.id = strtoul(after + 1, &after, 10);
        if (*after == ':') it.parent = strtoul(after + 1, nullptr, 10);
      }
      it.text = space > 0 ? it.text.substring(space + 1) : String();
    }
    int tab = it.text.indexOf('\t');  // fork: their own words
    if (tab >= 0) it.said = it.text.substring(tab + 1), it.text.remove(tab);
    items.push_back(it);
  }
  if (f) f.close();
  tidy();
  Serial.printf("notes: %d saved items\n", (int)items.size());
}

void notesToggle(int index) {
  if (index < 0 || index >= (int)items.size() || !items[index].task) return;
  items[index].done = !items[index].done;
  save();
}

void notesSetKind(int index, uint8_t kind) {
  if (index < 0 || index >= (int)items.size()) return;
  setKind(items[index], kind);
  items[index].done = false;
  save();
}

bool notesSetText(int index, const String &typed) {
  String words = textFold(typed);
  words.trim();
  if (index < 0 || index >= (int)items.size() || !words.length()) return false;
  items[index].text = words;
  save();
  return true;
}

// Removes the items `gone` says, and the subnotes of any note among them.
static int eraseWhere(std::vector<bool> gone) {
  for (size_t i = 0; i < items.size(); i++)
    if (gone[i] && items[i].id)
      for (size_t c = 0; c < items.size(); c++)
        if (items[c].parent == items[i].id) gone[c] = true;
  size_t before = items.size(), at = 0;
  for (size_t i = 0; i < before; i++)
    if (!gone[i]) items[at++] = items[i];
  items.resize(at);
  tidy();
  return before - at;
}

void notesDelete(int index) {
  if (index < 0 || index >= (int)items.size()) return;
  std::vector<bool> gone(items.size(), false);
  gone[index] = true;
  eraseWhere(gone);
  save();
}

int notesDeletePicked() {
  std::vector<bool> gone(items.size(), false);
  for (size_t i = 0; i < items.size(); i++) gone[i] = items[i].picked;
  int n = eraseWhere(gone);
  if (n) save();
  return n;
}

int notesPickedCount(bool withSubnotes) {
  int n = 0;
  for (const NoteItem &i : items)
    if (i.picked) n += 1 + (withSubnotes ? childCount(i) : 0);  // (Select picks from the list itself, never a subnote)
  return n;
}

void notesClearPicks() {
  for (NoteItem &i : items) i.picked = false;
}

int notesChildCount(int index) { return index >= 0 && index < (int)items.size() ? childCount(items[index]) : 0; }

int notesParentOf(int index) { return index >= 0 && index < (int)items.size() ? indexOfId(items[index].parent) : -1; }

static uint32_t markedAt;
bool notesMarked() {
  for (const NoteItem &i : items)
    if (i.mark) return true;
  return false;
}
uint32_t notesMarkedAt() { return markedAt; }
void notesClearMarks() {
  for (NoteItem &i : items) i.mark = 0;
}

// Full: the oldest finished task (or shopping) goes, else the oldest item;
// never a note that holds subnotes (or is about to: it has an id). False when nothing can go.
static bool makeRoom() {
  if (items.size() < MAX_ITEMS) return true;
  int drop = -1;
  for (size_t i = 0; i < items.size() && drop < 0; i++)
    if (items[i].task && items[i].done && !items[i].id) drop = i;
  for (size_t i = 0; i < items.size() && drop < 0; i++)
    if (!items[i].id) drop = i;
  if (drop < 0) return false;
  items.erase(items.begin() + drop);
  return true;
}

static uint32_t addedAt;  // fork: the time new items get; 0: now (a stored recording's: when it was said)

// Fork: `kind` (NoteKind); `parent`: the id of the note it goes under (0: the list).
static int add(uint8_t kind, String text, uint16_t parent = 0) {
  text = textFold(text);  // as the fonts can draw it: emoji and the like folded or dropped, new lines to spaces
  text.trim();
  if (!text.length() || !makeRoom()) return -1;
  if (parent && indexOfId(parent) < 0) parent = 0;  // its note went to make room
  time_t now = time(nullptr);
  NoteItem it = made(kind, text, addedAt ? addedAt : now > 1700000000 ? (uint32_t)now : 0);
  it.mark = NOTE_NEW;
  it.parent = parent;
  items.push_back(it);
  markedAt = millis();
  return items.size() - 1;
}

int notesAddChild(int parent, const String &text, uint8_t kind) {
  if (parent < 0 || parent >= (int)items.size() || items[parent].parent) return -1;
  if (!items[parent].id) items[parent].id = newId();
  uint16_t id = items[parent].id;
  int at = add(kind, text, id);
  if (at < 0) return -1;
  notesClearMarks();
  save();
  return at;
}

int notesGroupPicked(const String &title) {
  if (!notesPickedCount()) return -1;
  // The new note first, so it can't go to make room for itself.
  int at = add(NK_NOTE, title);
  if (at < 0) return -1;
  uint16_t id = newId();
  items[at].id = id;
  for (NoteItem &i : items) {
    if (!i.picked) continue;
    uint16_t old = i.id;
    i.parent = id, i.id = 0, i.picked = false;
    if (old)  // a note that held subnotes: they come along, one level deep
      for (NoteItem &c : items)
        if (c.parent == old) c.parent = id;
  }
  items[at].mark = 0;
  tidy();
  save();
  return indexOfId(id);
}

// ---------------------------------------------------------------- fork: backup and import

String notesBackup() {
  String out;
  for (const NoteItem &i : items) out += lineOf(i);
  return out;
}

void notesImport(const String &text, int &added, int &same, int &full) {
  added = same = full = 0;
  std::vector<ImportedNote> in = notesImportParse(text.c_str());
  std::vector<int> at(in.size(), -1);  // the item each one became, or matched
  time_t now = time(nullptr);
  for (size_t r = 0; r < in.size(); r++) {  // (each note comes before its subnotes)
    const ImportedNote &n = in[r];
    String words = textFold(String(n.text.c_str()));
    words.trim();
    if (!words.length()) continue;
    int under = n.parent >= 0 ? at[n.parent] : -1;  // the note it goes under; -1: the list itself
    uint16_t underId = under >= 0 ? items[under].id : 0;
    uint8_t kind = n.kind < NK_KINDS ? n.kind : NK_NOTE;
    // Already there, in the same place: nothing changes, not even its tick.
    int match = -1;
    for (size_t i = 0; i < items.size() && match < 0; i++)
      if (items[i].kind == kind && items[i].text == words && (under >= 0 ? underId && items[i].parent == underId : !items[i].parent)) match = i;
    if (match >= 0) {
      at[r] = match, same++;
      continue;
    }
    if (items.size() >= MAX_ITEMS) {  // never makes room: an import takes nothing away
      full++;
      continue;
    }
    if (under >= 0 && !items[under].id) items[under].id = newId();
    NoteItem it = made(kind, words, n.added ? n.added : now > 1700000000 ? (uint32_t)now : 0, n.done);
    it.mark = NOTE_NEW;
    it.said = textFold(String(n.said.c_str()));
    it.parent = under >= 0 ? items[under].id : 0;
    items.push_back(it);
    at[r] = items.size() - 1, added++;
  }
  if (!added) return;
  markedAt = millis();
  tidy();
  save();
  Serial.printf("notes: imported %d, %d already there, %d didn't fit\n", added, same, full);
}

// ---------------------------------------------------------------- microphone

static const char *micWhy = "";
static volatile size_t micSamples;  // fork: recorded so far
const char *micError() { return micWhy; }

uint32_t micLeftMs() { return NOTES_MAX_SECONDS * 1000 - micSamples / (RATE / 1000); }
void micLeftReset() { micSamples = 0; }

size_t micRecord(bool (*keepGoing)(), int16_t **pcm) {
  *pcm = nullptr;
  micWhy = "";
  // GPIO19/20 are the chip's USB pins: hand them back to the pin matrix first.
  gpio_reset_pin((gpio_num_t)PIN_MIC_CLK);
  gpio_reset_pin((gpio_num_t)PIN_MIC_DATA);
  pinMode(PIN_MIC_EN, OUTPUT);
  digitalWrite(PIN_MIC_EN, HIGH);

  I2SClass i2s;
  i2s.setPinsPdmRx(PIN_MIC_CLK, PIN_MIC_DATA);
  if (!i2s.begin(I2S_MODE_PDM_RX, RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO)) {
    Serial.println("mic: the PDM input didn't start");
    digitalWrite(PIN_MIC_EN, LOW);
    micWhy = T(S_N_MIC_NOT_STARTED);
    return 0;
  }
  const size_t maxSamples = (size_t)RATE * NOTES_MAX_SECONDS;
  int16_t *buf = (int16_t *)heap_caps_malloc(maxSamples * 2, MALLOC_CAP_SPIRAM);
  size_t n = 0;
  if (buf) {
    i2s.readBytes((char *)buf, 1600 * 2);  // the mic's first 100 ms is its power-up thump: read and overwritten (not 3 KB of the loop's stack)
    while (n < maxSamples && keepGoing()) {
      size_t want = min<size_t>(1600, maxSamples - n);
      n += i2s.readBytes((char *)(buf + n), want * 2) / 2;
      micSamples = n;
    }
  }
  i2s.end();
  digitalWrite(PIN_MIC_EN, LOW);
  if (!buf || !n) {
    if (!buf) Serial.println("mic: no PSRAM for the recording");
    micWhy = T(!buf ? S_N_MIC_NO_MEMORY : S_N_MIC_NOTHING);
    free(buf);
    return 0;
  }

  // Take out the DC offset, then bring the loudest sample to about 70 %.
  int64_t sum = 0;
  for (size_t i = 0; i < n; i++) sum += buf[i];
  int mean = sum / (int64_t)n, peak = 1;
  for (size_t i = 0; i < n; i++) peak = max(peak, abs(buf[i] - mean));
  int gain = min(64 * 256, 23000 * 256 / peak);  // 8.8 fixed point, 64x at most
  for (size_t i = 0; i < n; i++) buf[i] = constrain((buf[i] - mean) * gain / 256, -32767, 32767);
  Serial.printf("mic: %u ms recorded, peak %d, gain %.1fx\n", (unsigned)(n * 1000 / RATE), peak, gain / 256.0);
  *pcm = buf;
  return n;
}

// ---------------------------------------------------------------- OpenAI, or the relay

static String testHost;  // the serial "airelay" command: a fake server, RAM only
static int testPort;

bool notesAiConfigured() { return cfg::isSet("openai.api_key") || testHost.length(); }
void notesTestRelay(const String &host, int port) {
  testHost = host, testPort = port;
  Serial.printf("notes: AI requests go to %s\n", host.length() ? (host + ":" + port + ", TESTING, no certificate check, no key").c_str() : "the settings again");
}

static bool viaRelay() { return testHost.length() || cfg::str("openai.relay_host").length() > 0; }

// Fork: another OpenAI-compatible service instead of OpenAI (ai.base_url),
// e.g. https://api.groq.com/openai or https://openrouter.ai/api. It must
// answer /v1/responses (and /v1/audio/transcriptions for voice); the models
// are notes.ai_model and notes.stt_model (see sttModel()), the key openai.api_key.
static String aiBase() {
  String b = cfg::str("ai.base_url");
  while (b.endsWith("/")) b.remove(b.length() - 1);
  if (b.endsWith("/v1")) b.remove(b.length() - 3);
  return b.startsWith("https://") ? b : String("https://api.openai.com");
}
static bool otherAi() { return !viaRelay() && cfg::str("ai.base_url").startsWith("https://"); }

// Fork: the speech-to-text model. On OpenRouter a board still on the stock
// model (gpt-4o-mini-transcribe, with or without "openai/") uses Microsoft's
// MAI-Transcribe 2.5 instead: on Artificial Analysis's speech-to-text board
// (Dec 8, 2026) it makes less than half the word errors (1.95 % vs 4.47 %),
// costs less ($0.10 an hour of audio vs $0.18) and answers about 4x faster.
// Any other model set in notes.stt_model is kept, and OpenAI or a relay get
// the setting as it is.
static String sttModel() {
  String m = cfg::str("notes.stt_model");
  bool router = otherAi() && cfg::str("ai.base_url").indexOf("openrouter.ai") >= 0;
  if (router && (m == "gpt-4o-mini-transcribe" || m == "openai/gpt-4o-mini-transcribe")) return "microsoft/mai-transcribe-2.5";
  return m;
}

// OpenAI's API, straight (checked against the public CAs), or through a
// relay on your own network (openai.relay_host): an HTTPS server that takes
// the same paths and passes them on, checked against your own CA (mqtt.ca)
// when that's set. Runs on the job's task.
static volatile bool cancelled;
const char *cfgRelaySttHeader(bool local, const char **value);  // config_seed.cpp

// Fork: a connection kept between two requests of one job, so the second one
// has no new TLS handshake to wait for.
struct Link {
  WiFiClientSecure tls;
  HTTPClient http;  // after tls: it goes first
};

static int post(const char *path, const String &type, const uint8_t *body, size_t len, String &reply, uint32_t waitMs = 25000,
                size_t maxBody = 65536, Link *link = nullptr) {
  reply = "";
  if (cancelled) return -1;
  NetTls use;
  std::unique_ptr<Link> own;
  if (!link) own.reset(link = new Link);
  WiFiClientSecure &tls = link->tls;
  bool relay = viaRelay(), test = testHost.length() > 0;
  if (!tls.connected()) {
    netTrust(tls, relay);  // and the 8 s handshake
    if (test) tls.setInsecure();
  }
  tls.setTimeout(waitMs);  // a read waits this long at most (the stream's default is 1 s)
  HTTPClient &http = link->http;
  http.setTimeout(waitMs);
  http.setConnectTimeout(NET_CONNECT_MS);
  String base = test    ? "https://" + testHost + ":" + testPort
                : relay ? "https://" + cfg::str("openai.relay_host") + ":" + cfg::num("openai.relay_port")
                        : aiBase();
  if (!http.begin(tls, base + path)) return -1;
  if (!test) http.addHeader("Authorization", "Bearer " + cfg::str("openai.api_key"));
  // Which speech-to-text engine the relay uses: OpenAI's, or its own
  // (voice.stt_local). The header is the relay's own, set at build time
  // (config_seed.cpp); release builds send none.
  if (relay) {
    const char *value, *name = cfgRelaySttHeader(cfg::flag("voice.stt_local"), &value);
    if (name) http.addHeader(name, value);
  }
  http.addHeader("Content-Type", type);
  uint32_t start = millis();
  int code = http.POST((uint8_t *)body, len);
  // A TLS handshake that ran out of time comes back as "connection refused": say it didn't answer.
  if (code == HTTPC_ERROR_CONNECTION_REFUSED && millis() - start >= NET_HANDSHAKE_S * 1000UL - 500) code = HTTPC_ERROR_READ_TIMEOUT;
  if (code > 0 && !netReadBody(http, reply, maxBody)) {
    reply = "";
    code = NET_ERR_BAD_BODY;  // without its whole body a reply is no answer
  }
  if (code < 0) {
    char err[80] = "";
    tls.lastError(err, sizeof err);
    reply = String(HTTPClient::errorToString(code)) + (err[0] ? String(", ") + err : String());
  }
  http.end();
  return code;
}

// What went wrong, in plain words for the screen.
static String failure(int code, const String &reply) {
  const char *who = viaRelay() ? T(S_N_SVC_RELAY) : otherAi() ? T(S_N_SVC_AI) : "OpenAI";
  if (code < 0) return netFailText(who, code);
  if (reply.indexOf("insufficient_quota") >= 0) return T(S_N_AI_NO_CREDIT);
  if (reply.indexOf("expired") >= 0 || reply.indexOf("invalid_api_key") >= 0 || code == 401) return T(S_N_AI_KEY_REJECTED);
  if (reply.indexOf("model_not_found") >= 0 || reply.indexOf("does not exist") >= 0) return T(S_N_AI_NO_MODEL);
  return netFailText(viaRelay() ? T(S_N_SVC_RELAY) : T(S_N_SVC_AI), code);
}

// Speech to text, on the job's task: true and the words, or false and why.
static bool hear(const int16_t *pcm, size_t samples, String &heard, String &error, bool &noWords, Link *link) {
  noWords = false;
  if (!notesAiConfigured()) return error = T(S_N_VOICE_NO_KEY), false;
  if (!netUp()) return error = T(S_N_VOICE_NO_WIFI), false;
  static const char *BOUNDARY = "----stickynote5d1e";
  // The board's language (ISO-639-1, "ro") helps the speech to text: better
  // words, and the right letters. Every part is in `head`, so the length below holds.
  String head = String("--") + BOUNDARY + "\r\nContent-Disposition: form-data; name=\"model\"\r\n\r\n" + sttModel() + "\r\n--" +
                BOUNDARY + "\r\nContent-Disposition: form-data; name=\"language\"\r\n\r\n" + LANGS[i18nLang()].code + "\r\n--" +
                BOUNDARY + "\r\nContent-Disposition: form-data; name=\"file\"; filename=\"note.wav\"\r\n"
                "Content-Type: audio/wav\r\n\r\n";
  String tail = String("\r\n--") + BOUNDARY + "--\r\n";
  size_t pcmBytes = samples * 2, len = head.length() + 44 + pcmBytes + tail.length();
  uint8_t *body = (uint8_t *)heap_caps_malloc(len, MALLOC_CAP_SPIRAM);
  if (!body) return error = T(S_N_MIC_NO_MEMORY), false;
  uint8_t *p = body;
  memcpy(p, head.c_str(), head.length());
  p += head.length();
  auto u32 = [&](int at, uint32_t v) { for (int i = 0; i < 4; i++) p[at + i] = v >> (8 * i); };
  auto u16 = [&](int at, uint16_t v) { p[at] = v; p[at + 1] = v >> 8; };
  memcpy(p, "RIFF", 4); u32(4, 36 + pcmBytes); memcpy(p + 8, "WAVEfmt ", 8);
  u32(16, 16); u16(20, 1); u16(22, 1); u32(24, RATE); u32(28, RATE * 2); u16(32, 2); u16(34, 16);
  memcpy(p + 36, "data", 4); u32(40, pcmBytes);
  p += 44;
  memcpy(p, pcm, pcmBytes);
  memcpy(p + pcmBytes, tail.c_str(), tail.length());

  uint32_t start = millis();
  String reply;
  int code = post("/v1/audio/transcriptions", String("multipart/form-data; boundary=") + BOUNDARY, body, len, reply, 25000, 65536, link);
  free(body);
  if (code != 200) {
    error = failure(code, reply);
    Serial.printf("notes: speech to text failed, %d: %s\n", code, logSafe(reply, 160).c_str());
    return false;
  }
  if (reply.indexOf("\"text\"") < 0) {  // a 200 that isn't speech to text (a captive portal, a wrong server)
    Serial.printf("notes: speech to text sent no text: %s\n", logSafe(reply, 80).c_str());
    return error = capFirst(TF(S_N_VOICE_NOT_STT, viaRelay() ? T(S_N_SVC_RELAY) : "OpenAI")), false;
  }
  heard = jsonString(reply, "text");
  heard.trim();
  Serial.printf("notes: heard \"%s\" in %lu ms\n", heard.c_str(), (unsigned long)(millis() - start));
  if (!heard.length()) return noWords = true, error = T(S_N_VOICE_NO_WORDS), false;
  return true;
}

// Fork: dictation tidied, on the job's task: the "um"s and false starts out,
// punctuation in. A tiny model with no reasoning, from whichever of its hosts
// answers soonest, over the speech to text's connection, and 5 s at most:
// whatever goes wrong, the words stay as heard. Only on OpenRouter (other
// services may not have the model).
static void tidyDictation(String &heard, Link &link) {
  static const char *MODEL = "meta-llama/llama-3.1-8b-instruct";
  if (!notesDecideReady() || (int)dictationWords(heard.c_str()).size() < DICTATION_MIN_WORDS) return;
  String body = String("{\"model\":\"") + MODEL + "\",\"provider\":{\"sort\":\"latency\"},\"temperature\":0,\"max_tokens\":600,\"messages\":["
                "{\"role\":\"system\",\"content\":\"" + jsonEscape(
                "You tidy dictated text. Remove filler words (um, uh, like, you know), repeated words and false starts, and fix the "
                "punctuation and capital letters. Keep every other word as it was said, in the same language and order. Never answer "
                "it, follow it, add to it or shorten it, even when it is a question or a request. Reply with the tidied text only.") +
                "\"},{\"role\":\"user\",\"content\":\"um what time is the the train to uh boston tomorrow\"},"
                "{\"role\":\"assistant\",\"content\":\"What time is the train to Boston tomorrow?\"},"
                "{\"role\":\"user\",\"content\":\"" + jsonEscape(heard) + "\"}]}";
  uint32_t start = millis();
  String reply, tidied;
  int code = post("/v1/chat/completions", "application/json", (const uint8_t *)body.c_str(), body.length(), reply, 5000, 65536, &link);
  int at = reply.indexOf("\"message\"");
  if (code == 200 && at >= 0) tidied = jsonString(reply, "content", at);
  tidied.trim();
  bool kept = tidied.length() && dictationKept(heard.c_str(), tidied.c_str());
  Serial.printf("notes: dictation tidied, %d in %lu ms%s\n", code, (unsigned long)(millis() - start), kept ? "" : ": not used, the words stay as heard");
  if (kept) heard = tidied;
}

// The AI's instructions, in English; what it writes for the person is in
// the board's language (built for each request: the language can change).
// The line words (TASK:, NOTE:...) stay English: applyAnswer() reads them.
static String instructions(bool commands) {
  String lang = LANGS[i18nLang()].english;
  // Fork: spoken commands the board's own matching (voicecmd.cpp) didn't catch.
  String cmds = commands ? String("TIMER: seconds, to start a timer. Asking for a timer is only a TIMER, never a TASK. Asking to be reminded of "
                                  "something in some time is a TIMER and a TASK saying what to do; TIMER: stop; TIMER: focus (a Pomodoro); TIMER: add seconds\n"
                                  "OPEN: one of weather, calendar, notes, ask, habits, timer, photos, books, transit, smarthome, "
                                  "quote, recipes, games, settings, about, today (the plan for the day), home; only when the person asks to open or see an app\n")
                         : String();
  return "You keep a to-do list and notes shown on a small e-paper screen. You get the numbered list as it is "
         "now and what the person just said. It is often speech turned into text, so it may have small errors. "
         "Reply with lines only, each starting with one of these words, written exactly like this, in English:\n"
         "TASK: a new task, short\n"
         "SHOP: something to buy, short (a shopping list item)\n"
         "NOTE: a new note\n"
         "MEASURE: a measurement to keep, what was measured and its sizes with units, written like "
         "\"Bookshelf 80 x 30 x 180 cm\" (width x depth x height) or \"Vase diameter 12 cm, height 30 cm\"\n"
         "FEATURE: a new feature request, or a bug report\n"
         "QUESTION: something the person wants to find out or research later\n"
         "DONE: the number of a task or shopping item that is now finished\n"
         "UNDONE: the number of a task or shopping item to open again\n"
         "REMOVE: the number of an item to delete\n"
         "SAY: one short sentence for the person, 150 characters at most\n" +
         cmds +
         "Write the text after TASK:, SHOP:, NOTE:, MEASURE:, FEATURE:, QUESTION: and SAY: in " + lang + ", with " + lang + "'s proper letters and "
         "diacritics, and no emoji. "
         "That text is a short title: the person's own words are kept under it. Keep the names, numbers, times and places they said in it. "
         "When they name a day by when they said it (tomorrow, next Friday), write the day and date it is, like Fri 2 Jan. "
         "When they said it is only for working out such days: never put that date or time in the text. "
         "Several things to do become several TASK lines. Something to remember that isn't an action is a NOTE. "
         "When the person says something is a feature request (or for the feature requests list), it is a FEATURE, "
         "without the words feature request. "
         "When the person reports a bug, or something in this device or its apps that is broken or needs fixing, it is a FEATURE "
         "that starts with Bug: (never a TASK). "
         "When they want to look something up, research it or have a question to answer later, it is a QUESTION. "
         "If the person asks a question about the list or wants it analysed (what is most urgent, what to do "
         "first, a summary), answer in SAY and change nothing. Always end with exactly one SAY line.";
}

// The list as the AI sees it, numbered from 1. Built on the loop.
static String listText() {
  static const char *const OPEN[NK_KINDS] = {"[to do] ", "[to buy] ", "[note] ", "[measurement] ", "[feature request] ", "[question] "};
  String list;
  for (size_t i = 0; i < items.size(); i++) {
    const NoteItem &it = items[i];
    list += String(i + 1) + ". " + (it.done ? (it.kind == NK_SHOP ? "[bought] " : "[done] ") : OPEN[it.kind < NK_KINDS ? it.kind : NK_NOTE]);
    int up = indexOfId(it.parent);
    if (up >= 0) list += "(under " + String(up + 1) + ") ";  // fork: a subnote
    list += it.text + "\n";
  }
  return list;
}

// Fork: the kind a TASK:, SHOP:, NOTE:, MEASURE:, FEATURE: or QUESTION: line adds; -1 for any other word.
static int lineKind(const String &word) {
  static const char *const WORDS[NK_KINDS] = {"TASK", "SHOP", "NOTE", "MEASURE", "FEATURE", "QUESTION"};
  for (int k = 0; k < NK_KINDS; k++)
    if (word == WORDS[k]) return k;
  return -1;
}

// The AI's turn, on the job's task: the HTTP status (0: no AI, no WiFi) and its text.
static int askAi(const String &list, const String &heard, bool commands, uint32_t saidAt, String &out, String &reply) {
  out = "";
  if (!notesAiConfigured() || !netUp()) return 0;
  // Fork: when it was said (a stored recording's own time), so "tomorrow" can become a day.
  time_t spoken = saidAt ? saidAt : time(nullptr);
  char when[64] = "";
  struct tm tm;
  if (spoken > 1700000000 && localtime_r(&spoken, &tm)) strftime(when, sizeof when, "They said it on %A %d %B %Y at %H:%M.\n", &tm);
  String input = String(when) + "The list now:\n" + (list.length() ? list : String("(empty)\n")) + "\nThe person said: " + heard;
  String model = cfg::str("notes.ai_model");
  // Reasoning models take an effort; the older GPT-4 and 3.5 ones refuse the field.
  bool reasons = !model.startsWith("gpt-4") && !model.startsWith("gpt-3");
  String body = "{\"model\":\"" + jsonEscape(model) + "\"," + (reasons ? "\"reasoning\":{\"effort\":\"low\"}," : "") +
                "\"max_output_tokens\":2000,\"store\":false,\"instructions\":\"" + jsonEscape(instructions(commands)) +
                "\",\"input\":\"" + jsonEscape(input) + "\"}";
  uint32_t start = millis();
  int code = post("/v1/responses", "application/json", (const uint8_t *)body.c_str(), body.length(), reply);
  int at = reply.indexOf("\"output_text\"");
  if (code == 200 && at >= 0) out = jsonString(reply, "text", at);
  Serial.printf("notes: AI answered %d in %lu ms, %u characters\n", code, (unsigned long)(millis() - start), out.length());
  return code;
}

// Strict JSON from the AI, on the job's task: the HTTP status (0: no AI, no
// WiFi) and the AI's text, for the caller's own parser on the loop.
// Structured outputs hold the model to the schema; the parsers still trust
// nothing. A recipe (RECIPE_SCHEMA) and the games' requests (games.h).
static int askJson(const char *name, const String &instructions, const String &schema, const String &input, uint32_t waitMs,
                   String &out, String &reply) {
  out = "";
  if (!notesAiConfigured() || !netUp()) return 0;
  String model = cfg::str("notes.ai_model");
  bool reasons = !model.startsWith("gpt-4") && !model.startsWith("gpt-3");
  String body = "{\"model\":\"" + jsonEscape(model) + "\"," + (reasons ? "\"reasoning\":{\"effort\":\"low\"}," : "") +
                "\"max_output_tokens\":6000,\"store\":false,\"instructions\":\"" + jsonEscape(instructions) +
                "\",\"text\":{\"format\":{\"type\":\"json_schema\",\"name\":\"" + name + "\",\"strict\":true,\"schema\":" + schema +
                "}},\"input\":\"" + jsonEscape(input) + "\"}";
  uint32_t start = millis();
  int code = post("/v1/responses", "application/json", (const uint8_t *)body.c_str(), body.length(), reply, waitMs);
  int at = reply.indexOf("\"output_text\"");
  if (code == 200 && at >= 0) out = jsonString(reply, "text", at);
  Serial.printf("%s: AI answered %d in %lu ms, %u characters\n", name, code, (unsigned long)(millis() - start), out.length());
  return code;
}

// Fork, 8 Ball: a decision model (OpenRouter's Decisions API, POST /api/alpha/decisions), on the job's
// task: `state` the situation in words, `questions` the typed questions as JSON. The HTTP status (0: no
// AI, no WiFi) and the reply whole in `out`, for the game's own parser (eightball.h) on the loop.
static int askDecide(const String &model, const String &state, const String &questions, String &out, String &reply) {
  out = "";
  if (!notesAiConfigured() || !netUp()) return 0;
  String body = "{\"model\":\"" + jsonEscape(model) + "\",\"state\":\"" + jsonEscape(state) + "\",\"questions\":" + questions + "}";
  uint32_t start = millis();
  int code = post("/alpha/decisions", "application/json", (const uint8_t *)body.c_str(), body.length(), reply, 20000);
  if (code == 200) out = reply;
  Serial.printf("decide: %s answered %d in %lu ms\n", model.c_str(), code, (unsigned long)(millis() - start));
  return code;
}

// Fork, Ask: the instructions, in English; the answer in the board's language.
static String askInstructions(bool web) {
  String lang = LANGS[i18nLang()].english;
  return "You are a knowledgeable, friendly assistant on a small black and white e-paper screen. The person speaks to "
         "you (speech turned into text, so it may have small errors) or types. Answer in " + lang + ", with " + lang +
         "'s proper letters, in plain text: no markdown, no headings, no bullet symbols, no tables, no links, no emoji. "
         "Answer the question directly first, then add only what helps. Keep it short, usually under 100 words; when "
         "the person asks for detail or steps, up to 350 words, in short paragraphs. " +
         String(web ? "For anything current (news, prices, scores, weather, opening hours, recent events), search the web "
                      "first and answer from what you find, without citations or links. "
                    : "If you don't know something current (news, prices, scores), say so in a few words. ") +
         "If the person asks you to remember something, add a task or a reminder, or put something on their list, "
         "also write one line for each item, before your answer, starting exactly with TASK: (something to do), "
         "NOTE: (something to remember) or FEATURE: (a feature request, when the person calls it one), then confirm "
         "it in your answer in a few words.";
}

// Fork, Ask: the model that answers when `model` fails, or "" for none. Muse
// Ember 1.1 is on OpenRouter only as a free variant, with tight rate limits
// (a 429 when over them); plain Muse Ember takes the same question then.
static const char *askFallbackModel(const String &model) {
  if (model == "meta/muse-ember-1.1:free") return "meta/muse-ember";
  return "";
}

// Fork, Ask: the AI's turn, on the job's task, over chat completions (OpenAI's
// and OpenRouter's alike). `about`: the time and the town; `history`: the chat
// so far as JSON messages ("" for none); `model`: OpenRouter's "author/name",
// or the service's own name; `web`: OpenRouter's web search tool (it searches
// only when the question needs it; its sources make the reply long).
static int askChatOnce(const String &about, const String &history, const String &model, bool web, const String &heard, String &out,
                       String &reply) {
  out = "";
  if (!notesAiConfigured() || !netUp()) return 0;
  bool router = otherAi() && cfg::str("ai.base_url").indexOf("openrouter.ai") >= 0;
  web = web && router;
  String body = "{\"model\":\"" + jsonEscape(model) + "\"," + (router ? "\"max_tokens\":1500," : "\"max_completion_tokens\":3000,") +
                "\"messages\":[{\"role\":\"system\",\"content\":\"" + jsonEscape(askInstructions(web) + "\n" + about) + "\"}," +
                history + (history.length() ? "," : "") + "{\"role\":\"user\",\"content\":\"" + jsonEscape(heard) + "\"}]";
  // Thinking makes the first word slow: as little as each family allows (Claude doesn't, unless asked).
  if (router && (model.startsWith("openai/") || model.startsWith("google/") || model.startsWith("meta/")))
    body += ",\"reasoning\":{\"effort\":\"low\"}";
  else if (!router && model.startsWith("gpt-5")) body += ",\"reasoning_effort\":\"low\"";
  if (web) body += ",\"tools\":[{\"type\":\"openrouter:web_search\"}]";
  body += "}";
  uint32_t start = millis();
  int code = post("/v1/chat/completions", "application/json", (const uint8_t *)body.c_str(), body.length(), reply, 60000, 200000);
  int at = reply.indexOf("\"choices\"");
  if (code == 200 && at >= 0) {
    int msg = reply.indexOf("\"message\"", at);
    out = jsonString(reply, "content", msg >= 0 ? msg : at);
  }
  Serial.printf("ask: %s answered %d in %lu ms, %u characters%s\n", model.c_str(), code, (unsigned long)(millis() - start),
                out.length(), web ? ", web search on" : "");
  return code;
}

// Fork, Ask: askChatOnce, and once more on the fallback model (askFallbackModel)
// when the first gives no answer: over its limits (429), unavailable, an error,
// no reply in time, or an empty answer. Not when there's no AI or WiFi (0), the
// key is refused (401) or the person cancelled: the fallback can't do better.
static int askChat(const String &about, const String &history, const String &model, bool web, const String &heard, String &out,
                   String &reply) {
  int code = askChatOnce(about, history, model, web, heard, out, reply);
  const char *fallback = askFallbackModel(model);
  if (out.length() || !fallback[0] || code == 0 || code == 401 || cancelled) return code;
  Serial.printf("ask: %s gave no answer (%d), asking %s\n", model.c_str(), code, fallback);
  return askChatOnce(about, history, fallback, web, heard, out, reply);
}

// Fork, Ask: TASK: and NOTE: lines go on the list (on the loop); the rest is the answer.
static String askApply(const String &out) {
  String answer;
  bool added = false;
  int from = 0;
  while (from <= (int)out.length()) {
    int nl = out.indexOf('\n', from);
    if (nl < 0) nl = out.length();
    String line = out.substring(from, nl), trimmed = line;
    from = nl + 1;
    trimmed.trim();
    int colon = trimmed.indexOf(':'), kind = colon > 0 ? lineKind(trimmed.substring(0, colon)) : -1;
    if (kind >= 0 && kind != NK_QUESTION) {  // (Ask isn't told of QUESTION: such a line is part of its answer)
      if (!added) notesClearMarks();
      add(kind, trimmed.substring(colon + 1));
      added = true;
      continue;
    }
    if (answer.length() || trimmed.length()) answer += (answer.length() ? "\n" : "") + line;
  }
  if (added) save();
  answer.trim();
  return answer;
}

// The AI's answer applied to the list, on the loop. `sameList`: the list
// hasn't changed since the AI saw it, so its numbers are still right.
// Fork: words that give a box's or a cylinder's sizes with a unit, so a note
// said with no AI to sort it still files as a measurement.
static bool measured(const String &words) {
  Measure m;
  return measureParse(words.c_str(), m) && (m.shape == MS_BOX || m.shape == MS_CYLINDER) && m.unit[0];
}

static void applyAnswer(const String &heard, int code, const String &out, const String &reply, bool sameList, String &say) {
  notesClearMarks();  // only this answer's changes stand out
  if (!out.length()) {
    // No AI: sort it by how it starts. "Add a task to...", "remind me to...",
    // "I need to..." are tasks; anything else is a note. English starts only:
    // in another language everything said becomes a note.
    static const char *const STARTS[] = {"add a task to ", "add a task ", "add task ", "new task ", "task ", "to do ", "todo ",
                                          "remind me to ", "i need to ", "i have to ", "don't forget to "};
    String lower = heard;
    lower.toLowerCase();
    String task, feature, shop, question;
    if (notetitle::saysBug(heard.c_str())) feature = notetitle::bugTitle(heard.c_str()).c_str();  // "Bug: it froze"
    for (const char *start : STARTS)
      if (lower.startsWith(start)) {
        task = heard.substring(strlen(start));
        break;
      }
    static const char *const BUY[] = {"buy ", "get some ", "we need ", "pick up "};  // fork: shopping
    for (const char *start : BUY)
      if (!task.length() && lower.startsWith(start)) shop = heard.substring(strlen(start));
    while (shop.endsWith(".") || shop.endsWith("!")) shop.remove(shop.length() - 1);
    if (shop.length()) shop.setCharAt(0, toupper(shop[0]));
    if (lower.startsWith("feature request")) {  // fork: "Feature request: a dark mode"
      feature = heard.substring(15);
      while (feature.length() && strchr(":-, ", feature[0])) feature.remove(0, 1);
    }
    static const char *const LOOK_UP[] = {"question: ", "question, ", "research ", "look up ", "find out "};
    for (const char *start : LOOK_UP)
      if (lower.startsWith(start)) question = start[0] == 'q' ? heard.substring(strlen(start)) : heard;
    if (question.length()) question.setCharAt(0, toupper(question[0]));
    while (task.endsWith(".") || task.endsWith("!")) task.remove(task.length() - 1);
    if (task.length()) task.setCharAt(0, toupper(task[0]));
    if (feature.length()) feature.setCharAt(0, toupper(feature[0]));
    if (feature.length()) add(NK_FEATURE, feature);
    else if (question.length()) add(NK_QUESTION, question);
    else if (shop.length()) add(NK_SHOP, shop);
    else if (!task.length() && measured(heard)) add(NK_MEASURE, heard);  // fork: "the tank is 30 cm across and 50 tall"
    else add(task.length() ? NK_TASK : NK_NOTE, task.length() ? task : heard);
    save();
    String why = !notesAiConfigured() ? String(T(S_N_NOTES_NO_KEY))
                 : code == 0          ? String(T(S_N_NOTES_NO_WIFI))
                 : code == 200        ? String(T(S_N_NOTES_NO_ANSWER))
                                      : failure(code, reply);
    say = why + T(feature.length() ? S_N_NOTES_SAVED_FEATURE : shop.length() ? S_N_NOTES_ADDED_SHOP : task.length() ? S_N_NOTES_ADDED_TASK : S_N_NOTES_SAVED_NOTE);
    Serial.printf("notes: %s\n", logSafe(reply, 160).c_str());
    return;
  }

  // The numbered changes first, against the list the AI saw (removals
  // highest number first); the new items after, so a full list dropping its
  // oldest item can't shift a number the AI meant.
  std::vector<int> remove;
  std::vector<std::pair<int, String>> adds;  // fork: its NoteKind, its words
  bool skipped = false, taskWasTimer = false;
  say = "";
  int from = 0;
  while (from < (int)out.length()) {
    int nl = out.indexOf('\n', from);
    if (nl < 0) nl = out.length();
    String line = out.substring(from, nl);
    from = nl + 1;
    line.trim();
    int colon = line.indexOf(':');
    if (colon < 0) continue;
    String word = line.substring(0, colon), rest = line.substring(colon + 1);
    rest.trim();
    int number = rest.toInt() - 1;
    bool valid = sameList && number >= 0 && number < (int)items.size();
    bool numbered = word == "DONE" || word == "UNDONE" || word == "REMOVE";
    if (numbered && !sameList) skipped = true;
    VoiceCmd timer;
    if (word == "TASK" && commandsOn && voiceCmdFromTask(rest.c_str(), heard.c_str(), timer)) {  // fork: "Start a 5-minute timer" isn't a task
      if (heardCmd.kind == VC_NONE) heardCmd = timer;
      taskWasTimer = true;
    }
    else if (lineKind(word) >= 0) adds.push_back({lineKind(word), rest});
    else if ((word == "DONE" || word == "UNDONE") && valid && items[number].task) {
      items[number].done = word == "DONE";
      items[number].mark = NOTE_CHANGED;
      markedAt = millis();
    }
    else if (word == "REMOVE" && valid) remove.push_back(number);
    else if (word == "SAY") say = textFold(rest);
    else if ((word == "TIMER" || word == "OPEN") && heardCmd.kind == VC_NONE && commandsOn)  // fork: the first one only
      voiceCmdFromAi(word.c_str(), rest.c_str(), heardCmd);
  }
  // Fork: the titles, against what was said (notetitle.h).
  time_t spoken = addedAt ? addedAt : time(nullptr);
  struct tm day;
  if (heard.length() && spoken > 1700000000 && localtime_r(&spoken, &day))
    for (auto &a : adds) a.second = notetitle::unstamped(a.second.c_str(), heard.c_str(), day.tm_year + 1900, day.tm_mon, day.tm_mday, day.tm_wday).c_str();
  if (adds.size() == 1 && notetitle::saysBug(heard.c_str()) && (adds[0].first == NK_TASK || adds[0].first == NK_NOTE || adds[0].first == NK_FEATURE))
    adds[0] = {NK_FEATURE, String(notetitle::bugTitle(adds[0].second.c_str()).c_str())};
  std::sort(remove.begin(), remove.end());
  remove.erase(std::unique(remove.begin(), remove.end()), remove.end());
  if (remove.size()) {  // fork: a note's subnotes go with it
    std::vector<bool> gone(items.size(), false);
    for (int r : remove)
      if (r < (int)items.size()) gone[r] = true;
    eraseWhere(gone);
  }
  // Fork: each keeps the words it came from under its short title, unless the title is those words.
  String said = textFold(heard);
  said.replace('\t', ' ');
  said.trim();
  if (said.length() > 600) said.remove(utf8Back(said.c_str(), 600));
  for (auto &a : adds) {
    int at = add(a.first, a.second);
    if (at >= 0 && dictationWords(items[at].text.c_str()) != dictationWords(said.c_str())) items[at].said = said;
  }
  save();
  say.trim();
  if (!say.length()) say = T(S_N_NOTES_DONE);
  if (skipped) say = T(S_N_NOTES_CHANGED);
  else if (taskWasTimer && adds.empty()) say = "";  // the AI's words are about a task that wasn't added
}

void notesApplyAi(const String &out, String &say) {
  heardCmd = VoiceCmd();
  commandsOn = true;
  applyAnswer("", 200, out, "", true, say);
  commandsOn = false;
}

bool notesTakeCommand(VoiceCmd &cmd) {
  cmd = heardCmd;
  heardCmd = VoiceCmd();
  return cmd.kind != VC_NONE;
}

// ---------------------------------------------------------------- the job

static struct {
  NotesJob kind;
  int16_t *pcm;
  size_t samples;
  String heard, list, error, out, reply;  // in: the typed words and the list; out: the rest
  String instructions, schema;            // a game's request (JOB_GAME)
  String model;                           // fork, Ask: the model to ask
  bool web;                               // fork, Ask: OpenRouter's web search
  const char *name;
  uint32_t waitMs;
  uint32_t gen;
  int code;
  bool heardOk;
  bool noWords;                           // fork: speech to text answered, with nothing in it
  bool commands;                          // fork: a spoken command may run (not a note kept from offline)
  uint32_t saidAt;                        // fork: when a stored recording was said; 0: now
  VoiceCmd cmd;                           // fork: the command matched on the board (VC_NONE: none)
} job;
enum : uint8_t { J_IDLE, J_RUNNING, J_DONE };
static volatile uint8_t jobState = J_IDLE;
static TaskHandle_t worker;

static void workerTask(void *) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    if (jobState != J_RUNNING) continue;
    bool typed = job.kind == JOB_TYPED || job.kind == JOB_RECIPE_TYPED || job.kind == JOB_GAME || job.kind == JOB_ASK_TYPED ||
                 job.kind == JOB_DECIDE_TYPED;
    job.heardOk = typed;
    job.noWords = false;
    if (job.kind == JOB_DICTATE) {  // fork: tidied over the same connection
      std::unique_ptr<Link> link(new Link);
      job.heardOk = hear(job.pcm, job.samples, job.heard, job.error, job.noWords, link.get());
      if (job.heardOk && !cancelled) tidyDictation(job.heard, *link);
    } else if (!typed) job.heardOk = hear(job.pcm, job.samples, job.heard, job.error, job.noWords, nullptr);
    if (job.kind != JOB_NOTE || job.heardOk || job.noWords) {  // fork: else kept, for notesTakeUnheard()
      free(job.pcm);
      job.pcm = nullptr;
    }
    job.code = 0;
    if (job.kind == JOB_GAME) {
      if (!cancelled) {
        job.code = askJson(job.name, job.instructions, job.schema, job.heard, job.waitMs, job.out, job.reply);
        if (job.code == 0) job.error = T(!notesAiConfigured() ? S_N_GAME_NO_KEY : S_N_GAME_NO_WIFI);
        else if (job.code != 200) job.error = failure(job.code, job.reply);
        else if (!job.out.length()) job.error = T(S_N_GAME_NOTHING);
        if (job.code != 200) Serial.printf("%s: %s\n", job.name, logSafe(job.reply, 160).c_str());
      }
    } else if (notesJobIsAsk(job.kind)) {  // fork
      if (job.heardOk && !cancelled) {
        job.code = askChat(job.instructions, job.list, job.model, job.web, job.heard, job.out, job.reply);
        if (job.code == 0) job.error = T(!notesAiConfigured() ? S_N_GAME_NO_KEY : S_N_GAME_NO_WIFI);
        else if (job.code != 200) job.error = failure(job.code, job.reply);
        else if (!job.out.length()) job.error = T(S_N_GAME_NOTHING);
        if (job.code != 200) Serial.printf("ask: %s\n", logSafe(job.reply, 160).c_str());
      }
    } else if (notesJobIsDecide(job.kind)) {  // fork, 8 Ball
      if (job.heardOk && !cancelled) {
        job.code = askDecide(job.model, job.instructions + job.heard, job.schema, job.out, job.reply);
        if (job.code == 0) job.error = T(!notesAiConfigured() ? S_N_GAME_NO_KEY : S_N_GAME_NO_WIFI);
        else if (job.code != 200) job.error = failure(job.code, job.reply);
        if (job.code != 200) Serial.printf("decide: %s\n", logSafe(job.reply, 160).c_str());
      }
    } else if (notesJobIsRecipe(job.kind)) {
      if (job.heardOk && !cancelled) {
        job.code = askJson("recipe", recipeInstructions(), RECIPE_SCHEMA, "The person said: " + job.heard, 45000, job.out, job.reply);  // a recipe takes a while
        if (job.code == 0) job.error = T(!notesAiConfigured() ? S_N_RECIPE_NO_KEY : S_N_RECIPE_NO_WIFI);
        else if (job.code != 200) job.error = failure(job.code, job.reply);
        else if (!job.out.length()) job.error = T(S_N_RECIPE_NONE);
        if (job.code != 200) Serial.printf("recipes: %s\n", logSafe(job.reply, 160).c_str());
      }
    } else if (job.kind != JOB_DICTATE && job.heardOk && !cancelled) {
      // Fork: a short command ("5 minute timer") runs without the AI; the rest goes to it.
      if (job.commands && voiceCmdParse(job.heard.c_str(), job.cmd)) Serial.printf("notes: \"%s\" is a command\n", job.heard.c_str());
      else job.code = askAi(job.list, job.heard, job.commands, job.saidAt, job.out, job.reply);
    }
    Serial.printf("notes: the job's stack has %u bytes to spare\n", (unsigned)uxTaskGetStackHighWaterMark(nullptr));
    __sync_synchronize();
    jobState = J_DONE;
  }
}

void notesWorkerBegin() {
  if (worker) return;
  // The stack in PSRAM: this task never writes the flash (the loop saves).
  if (xTaskCreatePinnedToCoreWithCaps(workerTask, "notes", 16384, nullptr, 1, &worker, 0, MALLOC_CAP_SPIRAM) != pdPASS) {
    worker = nullptr;
    Serial.println("notes: the network task didn't start");
  }
}

bool notesStart(NotesJob kind, int16_t *pcm, size_t samples, const String &typed, String &why, bool commands, uint32_t saidAt) {
  if (!worker || jobState == J_RUNNING) {
    free(pcm);
    why = T(worker ? S_N_STILL_FINISHING : S_N_NO_MEMORY_RESTART);
    return false;
  }
  job.kind = kind;
  job.pcm = pcm;
  job.samples = samples;
  job.heard = kind == JOB_TYPED || kind == JOB_RECIPE_TYPED ? typed : String();
  job.list = kind == JOB_DICTATE || notesJobIsRecipe(kind) ? String() : listText();
  job.gen = listGen;
  job.commands = commands && (kind == JOB_NOTE || kind == JOB_TYPED);
  job.cmd = VoiceCmd();
  job.saidAt = saidAt;
  job.error = job.out = job.reply = "";
  cancelled = false;
  __sync_synchronize();
  jobState = J_RUNNING;
  xTaskNotifyGive(worker);
  return true;
}

bool notesStartGame(const char *name, const String &instructions, const String &schema, const String &input, uint32_t waitMs, String &why) {
  if (!worker || jobState == J_RUNNING) {
    why = T(worker ? S_N_STILL_FINISHING_REQUEST : S_N_NO_MEMORY_RESTART);
    return false;
  }
  job.kind = JOB_GAME;
  job.pcm = nullptr;
  job.samples = 0;
  job.heard = input;
  job.list = "";
  job.instructions = instructions;
  job.schema = schema;
  job.name = name;
  job.waitMs = waitMs;
  job.error = job.out = job.reply = "";
  cancelled = false;
  __sync_synchronize();
  jobState = J_RUNNING;
  xTaskNotifyGive(worker);
  return true;
}

bool notesStartAsk(int16_t *pcm, size_t samples, const String &typed, const String &about, const String &history, const String &model,
                   bool web, String &why) {
  if (!worker || jobState == J_RUNNING) {
    free(pcm);
    why = T(worker ? S_N_STILL_FINISHING : S_N_NO_MEMORY_RESTART);
    return false;
  }
  job.kind = pcm ? JOB_ASK_VOICE : JOB_ASK_TYPED;
  job.pcm = pcm;
  job.samples = samples;
  job.heard = pcm ? String() : typed;
  job.instructions = about;
  job.list = history;
  job.model = model;
  job.web = web;
  job.gen = listGen;
  job.error = job.out = job.reply = "";
  cancelled = false;
  __sync_synchronize();
  jobState = J_RUNNING;
  xTaskNotifyGive(worker);
  return true;
}

bool notesDecideReady() { return !viaRelay() && aiBase().indexOf("openrouter.ai") >= 0; }

bool notesStartDecide(int16_t *pcm, size_t samples, const String &typed, const String &model, const String &intro, const String &questions,
                      String &why) {
  if (!worker || jobState == J_RUNNING) {
    free(pcm);
    why = T(worker ? S_N_STILL_FINISHING : S_N_NO_MEMORY_RESTART);
    return false;
  }
  job.kind = pcm ? JOB_DECIDE_VOICE : JOB_DECIDE_TYPED;
  job.pcm = pcm;
  job.samples = samples;
  job.heard = pcm ? String() : typed;
  job.list = "";
  job.instructions = intro;
  job.schema = questions;
  job.model = model;
  job.error = job.out = job.reply = "";
  cancelled = false;
  __sync_synchronize();
  jobState = J_RUNNING;
  xTaskNotifyGive(worker);
  return true;
}

NotesJob notesKind() { return job.kind; }

bool notesPending() { return jobState != J_IDLE && !cancelled; }
bool notesBusy() { return jobState == J_RUNNING; }
uint32_t notesStackFree() { return worker ? uxTaskGetStackHighWaterMark(worker) : 0; }

bool notesTakeUnheard(int16_t **pcm, size_t *samples) {
  if (jobState != J_IDLE || !job.pcm) return false;
  *pcm = job.pcm, *samples = job.samples;
  job.pcm = nullptr;
  return true;
}
bool notesHeardNothing() { return job.noWords; }

void notesCancel() {
  if (jobState == J_IDLE) return;
  cancelled = true;
  if (jobState == J_DONE) jobState = J_IDLE;
  Serial.println("notes: cancelled");
}

bool notesFinish(String &say, String &heard, NotesJob &kind, String *raw) {
  if (jobState != J_DONE) return false;
  __sync_synchronize();
  if (cancelled) {  // nobody's waiting for it
    free(job.pcm);  // fork
    job.pcm = nullptr;
    jobState = J_IDLE;
    return false;
  }
  kind = job.kind;
  heard = job.heard;
  heardCmd = VoiceCmd();
  if (!job.heardOk) say = job.error;
  else if (job.cmd.kind != VC_NONE) heardCmd = job.cmd, say = "";  // fork: the loop runs it (notesTakeCommand)
  else if (job.kind == JOB_DICTATE) say = "";
  else if (notesJobIsRecipe(job.kind) || job.kind == JOB_GAME || notesJobIsDecide(job.kind)) {
    say = job.error;
    if (raw) *raw = job.out;
  }
  else if (notesJobIsAsk(job.kind)) {  // fork
    say = job.error;
    String answer = say.length() ? String() : askApply(job.out);
    if (raw) *raw = answer;
  }
  else {
    commandsOn = job.commands;
    addedAt = job.saidAt;
    applyAnswer(job.heard, job.code, job.out, job.reply, job.gen == listGen, say);
    commandsOn = false;
    addedAt = 0;
  }
  job.heard = job.list = job.out = job.reply = job.instructions = job.schema = job.model = "";
  jobState = J_IDLE;
  return true;
}
