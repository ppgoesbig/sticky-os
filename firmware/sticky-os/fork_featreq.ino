// Fork: Feature request notes go to GitHub. Once features.token is set, each
// Feature request note becomes an issue on the fork's repository (features.repo,
// or the one updates come from), labelled "feature-request"; the repository's
// workflow (.github/workflows/feature-request-agent.yml) then has Claude Code
// make the change and open a pull request for the owner to merge.
//
// A note goes once its words have stayed the same for two minutes (a typo
// fixed straight after doesn't make a second issue), one at a time, never
// while the AI or a voice note is on the network. A note that went is saved
// as "F1" in /notes.txt, so it never goes twice, also after a restart. A
// failure waits 1, 2, 4... minutes before the next try (an hour when GitHub
// refused the token or can't find the repository). The open note says where
// it stands, under its kind.
//
// Threads: the loop picks the note and builds the request (it owns the
// notes); the network task sends it; the loop applies the answer.

// featreq.h: included in sticky-os.ino, ahead of the prototypes Arduino makes

static const uint32_t FR_SETTLE_MS = 120000;  // the words unchanged this long before it goes

struct FrSlot {
  bool ask;          // loop -> network: send this
  bool done;         // network -> loop: answered
  uint32_t key;      // the note it is (featreqKey)
  String repo, json;
  int code;
  long number;
};
static FrSlot frSlot;               // under dataLock
static uint32_t frWatchKey, frWatchAt;  // the note waiting to settle, and since when (millis)
static uint32_t frNextAt;           // no try before this (millis); 0: any time
static int frFails;
static uint32_t frFailKey;          // the note the last failure was for
static int frFailCode;
static uint32_t frSentKey[6];       // notes sent since the start, and their issue numbers
static long frSentNo[6];
static int frSentAt;

static bool featreqOn() { return !demoMode && cfg::str("features.token").length() > 0; }

static String featreqRepo() {
  String r = cfg::str("features.repo");
  r.trim();
  return r.length() ? r : String(updRepo());
}

static uint32_t featreqKeyOf(const NoteItem &it) { return featreqKey(it.added, it.text.c_str()); }

// The next note to go: the first Feature request not sent yet, with words; -1: none.
static int featreqNext() {
  std::vector<NoteItem> &items = notesItems();
  for (int i = 0; i < (int)items.size(); i++) {
    const NoteItem &it = items[i];
    if (it.kind == NK_FEATURE && !it.filed && it.text.length()) return i;
  }
  return -1;
}

static std::string featreqIso(uint32_t t) {
  if (t < 1700000000) return "";
  time_t tt = t;
  char d[16];
  strftime(d, sizeof d, "%Y-%m-%d", gmtime(&tt));
  return d;
}

// On the loop: apply an answer, or hand the next note to the network task.
static void featreqLoopTick() {
  xSemaphoreTake(dataLock, portMAX_DELAY);
  bool busy = frSlot.ask, done = frSlot.done;
  uint32_t key = frSlot.key;
  int code = frSlot.code;
  long number = frSlot.number;
  frSlot.done = false;
  xSemaphoreGive(dataLock);
  if (done) {
    std::vector<NoteItem> &items = notesItems();
    int at = -1;
    for (int i = 0; i < (int)items.size() && at < 0; i++)
      if (items[i].kind == NK_FEATURE && featreqKeyOf(items[i]) == key) at = i;
    if (code == 201) {
      if (at >= 0) notesMarkFiled(at);
      frSentKey[frSentAt] = key, frSentNo[frSentAt] = number;
      frSentAt = (frSentAt + 1) % 6;
      frFails = 0, frFailKey = 0, frNextAt = 0;
      Serial.printf("feature request: issue #%ld\n", number);
    } else {
      frFails = min(frFails + 1, 8);
      frFailKey = key, frFailCode = code;
      frNextAt = millis() + featreqRetryMs(frFails, code);
      if (!frNextAt) frNextAt = 1;
      Serial.printf("feature request: not sent (%d), next try in %u min\n", code, (unsigned)(featreqRetryMs(frFails, code) / 60000));
    }
    fetchDone[APP_NOTES] = true;  // the open note's line changes
  }
  if (busy || !featreqOn() || !netUp()) return;
  if (frNextAt && (int32_t)(millis() - frNextAt) < 0) return;
  int at = featreqNext();
  if (at < 0) return;
  std::vector<NoteItem> &items = notesItems();
  const NoteItem &it = items[at];
  uint32_t k = featreqKeyOf(it);
  if (k != frWatchKey) {
    frWatchKey = k, frWatchAt = millis();
    return;
  }
  if (millis() - frWatchAt < FR_SETTLE_MS) return;
  String repo = featreqRepo();
  if (!featreqRepoOk(repo.c_str())) return;
  int parent = notesParentOf(at);
  std::string under = parent >= 0 ? items[parent].text.c_str() : "";
  std::vector<std::string> subs;
  for (int i = 0; i < (int)items.size(); i++)
    if (i != at && notesParentOf(i) == at) subs.push_back(items[i].text.c_str());
  std::string text = it.text.c_str();
  std::string json = featreqRequestJson(featreqTitle(text), featreqBody(text, under, subs, updVersion(), featreqIso(it.added)));
  xSemaphoreTake(dataLock, portMAX_DELAY);
  frSlot.key = k;
  frSlot.repo = repo;
  frSlot.json = json.c_str();
  frSlot.done = false;
  frSlot.ask = true;
  xSemaphoreGive(dataLock);
}

// On the network task, beside the other fetches: send what the loop handed over.
static void featreqNetTick() {
  xSemaphoreTake(dataLock, portMAX_DELAY);
  bool ask = frSlot.ask;
  String repo = frSlot.repo, json = frSlot.json;
  xSemaphoreGive(dataLock);
  if (!ask || aiOnNetwork()) return;
  String reply;
  int code = featreqPost(repo, cfg::str("features.token"), json, reply);
  long number = code == 201 ? featreqIssueNumber(reply.c_str()) : 0;
  if (code != 201) Serial.printf("feature request: GitHub said %d: %.160s\n", code, reply.c_str());
  xSemaphoreTake(dataLock, portMAX_DELAY);
  frSlot.code = code;
  frSlot.number = number;
  frSlot.json = "";
  frSlot.ask = false;
  frSlot.done = true;
  xSemaphoreGive(dataLock);
}

// The open note's line about GitHub; nullptr when it says nothing (not a
// Feature request, or nothing set up).
static const char *featreqStatus(int index, char *buf, size_t n) {
  if (index < 0 || index >= (int)notesItems().size()) return nullptr;
  const NoteItem &it = notesItems()[index];
  if (it.kind != NK_FEATURE || demoMode) return nullptr;
  uint32_t k = featreqKeyOf(it);
  if (it.filed) {
    for (int i = 0; i < 6; i++)
      if (frSentKey[i] == k && frSentNo[i] > 0) return snprintf(buf, n, T(S_FR_SENT_N), frSentNo[i]), buf;
    return T(S_FR_SENT);
  }
  if (!featreqOn() || !it.text.length()) return nullptr;
  if (frFailKey == k && frFails) {
    if (frFailCode == 401 || frFailCode == 403) return T(S_FR_TOKEN);
    if (frFailCode == 404 || frFailCode == 410) return T(S_FR_NO_REPO);
    return T(S_FR_RETRY);
  }
  return netUp() ? T(S_FR_SOON) : T(S_FR_OFFLINE);
}
