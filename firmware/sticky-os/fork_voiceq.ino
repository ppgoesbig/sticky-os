// Fork: voice notes kept for later. A voice note said with no WiFi, or whose
// speech to text failed (voiceNoteKeep), is saved
// in LittleFS, /voiceq/000012.pcm (16 kHz mono, 16 bits, as micRecord gave
// it), instead of being lost. Once the board is online and the notes worker
// is free, the oldest goes out as an ordinary voice note (speech to text,
// then the AI sorts it into Notes), one at a time; its file goes once its
// words came back. A new note said while one of these is on its way joins
// the queue too. At most VQ_MAX wait (about a megabyte each at 30 s).
// Beside each, /voiceq/000012.inf keeps when it was said and its waveform
// (VoiceInfo, voicerow.h): Notes lists the waiting ones over the notes, and
// what comes out of one is dated when it was said, not when it was sent.

static const int VQ_MAX = 12;
static int vqInFlight = -1;     // the file on its way now; -1: none
static int vqCountCache = -1;   // how many wait; -1: not counted yet
static uint32_t vqNextTry;      // millis() before which none is sent (after a failure)
static int vqFailures;

static String vqPath(int id) {
  char p[32];
  snprintf(p, sizeof p, "/voiceq/%06d.pcm", id);
  return p;
}

// The waiting notes' numbers, oldest first.
static std::vector<int> vqIds() {
  std::vector<int> ids;
  File dir = LittleFS.open("/voiceq");
  if (!dir || !dir.isDirectory()) return ids;
  for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
    String name = f.name();
    name = boardlock::plainName(name.substring(name.lastIndexOf('/') + 1));
    int id = name.toInt();
    if (id > 0 && name.endsWith(".pcm")) ids.push_back(id);
  }
  std::sort(ids.begin(), ids.end());
  ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
  return ids;
}

static String vqInfoPath(int id) {
  char p[32];
  snprintf(p, sizeof p, "/voiceq/%06d.inf", id);
  return p;
}

static void vqInfoWrite(int id, const VoiceInfo &info) {
  if (!boardlock::fileWrite(vqInfoPath(id).c_str(), &info, sizeof info)) Serial.printf("voice queue: no info kept for note %d\n", id);
}

// A recording with no info of its own (kept by an older firmware): its file's
// time, and a waveform from a little of each part of it. Kept for next time.
static VoiceInfo vqInfoMake(int id) {
  VoiceInfo info = {};
  info.magic = VOICE_INFO_MAGIC;
  time_t at = 0;
  if (LittleFS.exists(vqPath(id))) at = LittleFS.open(vqPath(id), "r").getLastWrite();  // (an encrypted one's time isn't its own)
  boardlock::Bytes f;
  if (!boardlock::fileRead(vqPath(id).c_str(), f)) return info;
  size_t samples = f.size() / 2;
  info.ms = samples / 16;
  if (at > 1700000000) info.at = at;
  static int16_t part[1024];  // not on the loop's stack; and the file's bytes may lie at an odd address
  float levels[VOICE_BARS] = {};
  for (int i = 0; i < VOICE_BARS; i++) {
    size_t from = voiceBarAt(samples, i), n = min(voiceBarAt(samples, i + 1) - from, sizeof part / 2);
    memcpy(part, f.data() + from * 2, n * 2);
    levels[i] = voiceLevel(part, n);
  }
  voiceScale(levels, info.bars);
  vqInfoWrite(id, info);
  return info;
}

static VoiceInfo vqInfo(int id) {
  VoiceInfo info = {};
  boardlock::Bytes f;
  bool ok = boardlock::fileRead(vqInfoPath(id).c_str(), f) && f.size() == sizeof info;
  if (ok) memcpy(&info, f.data(), sizeof info);
  ok = ok && info.magic == VOICE_INFO_MAGIC;
  return ok ? info : vqInfoMake(id);
}

// The waiting recordings, oldest first, read from the flash once after each change.
static std::vector<VoiceStored> vqStored;
static bool vqStoredKnown;
static const std::vector<VoiceStored> &voiceQueueStored() {
  if (!vqStoredKnown) {
    vqStored.clear();
    for (int id : vqIds()) vqStored.push_back({id, vqInfo(id)});
    vqStoredKnown = true;
  }
  return vqStored;
}

static void vqChanged() { vqCountCache = -1, vqStoredKnown = false; }

static void vqRemove(int id) {
  boardlock::fileRemove(vqInfoPath(id).c_str());  // first: a recording never gets another's
  boardlock::fileRemove(vqPath(id).c_str());
  vqChanged();
}

static int voiceQueueCount() {
  if (vqCountCache < 0) vqCountCache = vqIds().size();
  return vqCountCache;
}

// A note into the queue; false when it's full or there's no room (the caller frees pcm).
static bool voiceQueueSave(const int16_t *pcm, size_t samples) {
  auto ids = vqIds();
  size_t bytes = samples * 2;
  if ((int)ids.size() >= VQ_MAX || LittleFS.totalBytes() - LittleFS.usedBytes() < bytes + 512 * 1024) {
    Serial.printf("voice queue: no room (%d waiting)\n", (int)ids.size());
    return false;
  }
  LittleFS.mkdir("/voiceq");
  int id = ids.empty() ? 1 : ids.back() + 1;
  if (!boardlock::fileWrite(vqPath(id).c_str(), pcm, bytes)) {
    Serial.println("voice queue: couldn't save the note");
    return false;
  }
  VoiceInfo info = {};
  info.magic = VOICE_INFO_MAGIC;
  time_t at = time(nullptr);
  if (at > 1700000000) info.at = at;
  info.ms = samples / 16;
  voiceBars(pcm, samples, info.bars);
  vqInfoWrite(id, info);
  vqChanged();
  Serial.printf("voice queue: note %d saved, %u ms, %d waiting\n", id, (unsigned)(samples / 16), voiceQueueCount());
  return true;
}

static bool vqSending() { return vqInFlight >= 0; }

// The queued note's job came back (notesPoll): `heard` whether its words did.
static void voiceQueueResult(bool heard) {
  if (vqInFlight < 0) return;
  if (heard) {
    vqRemove(vqInFlight);
    vqFailures = 0;
    vqNextTry = millis() + 2000;
    Serial.printf("voice queue: note %d is in Notes, %d waiting\n", vqInFlight, voiceQueueCount());
  } else {
    vqFailures++;
    vqNextTry = millis() + min(10, vqFailures) * 60000UL;
    Serial.printf("voice queue: note %d didn't go through; again in %d min\n", vqInFlight, min(10, vqFailures));
  }
  vqInFlight = -1;
}

// A voice note's job came back: when its speech to text failed, its recording
// joins the queue instead of being lost (one from the queue is in it already).
// `say` is why it failed; what became of the recording is added to it.
static void voiceNoteKeep(bool queued, String &say) {
  int16_t *pcm;
  size_t samples;
  if (!notesTakeUnheard(&pcm, &samples)) return;
  if (!queued && notesAiConfigured()) {  // with no key it could never go
    say += T(voiceQueueSave(pcm, samples) ? S_VQ_KEPT : S_VQ_NOT_KEPT);
    vqNextTry = millis() + 60000UL;
  }
  free(pcm);
}

// The loop, every pass: the oldest waiting note out, when the board can.
static void voiceQueueTick() {
  if (vqInFlight >= 0) {
    if (!notesPending() && !notesBusy()) {  // cancelled (Notes' Thinking card): try again later
      vqInFlight = -1;
      vqNextTry = millis() + 5 * 60000UL;
    }
    return;
  }
  if (!voiceQueueCount() || (int32_t)(millis() - vqNextTry) < 0) return;
  if (!netUp() || !notesAiConfigured() || voiceBusy || notesPending() || notesBusy() || setupMode) return;
  auto ids = vqIds();
  if (ids.empty()) return void(vqCountCache = 0);
  boardlock::Bytes f;
  bool ok = boardlock::fileRead(vqPath(ids[0]).c_str(), f) && f.size();
  size_t bytes = f.size();
  int16_t *pcm = ok ? (int16_t *)f.take() : nullptr;  // the job frees it
  if (!ok) {  // unreadable: it would block the rest
    free(pcm);
    vqRemove(ids[0]);
    Serial.printf("voice queue: note %d couldn't be read, dropped\n", ids[0]);
    return;
  }
  vqSaidAt = vqInfo(ids[0]).at;  // when it was said: what comes of it has that date, and a timer in it counts from then (voiceCmdLate)
  String why;
  if (!notesStart(JOB_NOTE, pcm, bytes / 2, "", why, true, vqSaidAt)) {  // the job frees pcm either way
    vqNextTry = millis() + 30000;
    return;
  }
  vqInFlight = ids[0];
  voiceBusy = true;
  Serial.printf("voice queue: sending note %d (%u ms)\n", ids[0], (unsigned)(bytes / 32));
}

// ---- the waiting recordings in Notes' list

// One row: the microphone, the waveform, when it was said, how long it is, and its state.
static void drawVoiceRow(int at, int y, bool line) {
  const VoiceStored &v = voiceQueueStored()[at];
  char when[48], length[12];
  time_t t = v.info.at;
  if (t) tStrftime(when, sizeof when, T(S_VQ_WHEN), localtime(&t));
  else snprintf(when, sizeof when, "%s", T(S_VQ_NO_TIME));
  voiceLength(v.info.ms, length, sizeof length);
  bool sending = v.id == vqInFlight;
  micGlyph(44, y + 22, INK);
  fdraw::measure = textW;
  fdraw::VoiceRowLook look = {when, length, T(sending ? S_VQ_SENDING : S_VQ_TO_DO), sending};
  fdraw::voiceRow(*canvas, y, W - 34, v.info, look, &FreeSans12pt7b, &FreeSans9pt7b, &FreeSansBold9pt7b);
  if (line) canvas->drawFastHLine(76, y + NOTE_ROW - 1, W - 106, INK);
}

// A tap on one: try now instead of waiting for the next try, or say what it waits for.
static void voiceQueueTap() {
  if (!notesAiConfigured()) notesSay = T(S_N_VOICE_NO_KEY);
  else if (!netUp()) notesSay = TP(S_VQ_WAITING, voiceQueueCount());
  else {
    vqNextTry = millis();
    notesSay = T(S_VQ_NOW);
  }
  render(false);
}
