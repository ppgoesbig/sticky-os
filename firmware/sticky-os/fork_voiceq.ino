// Fork: voice notes kept for later. A voice note said with no WiFi is saved
// in LittleFS, /voiceq/000012.pcm (16 kHz mono, 16 bits, as micRecord gave
// it), instead of being lost. Once the board is online and the notes worker
// is free, the oldest goes out as an ordinary voice note (speech to text,
// then the AI sorts it into Notes), one at a time; its file goes once its
// words came back. A new note said while one of these is on its way joins
// the queue too. At most VQ_MAX wait (about a megabyte each at 30 s).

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
    name = name.substring(name.lastIndexOf('/') + 1);
    int id = name.toInt();
    if (id > 0 && name.endsWith(".pcm")) ids.push_back(id);
  }
  std::sort(ids.begin(), ids.end());
  return ids;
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
  File f = LittleFS.open(vqPath(id), "w");
  bool ok = f && f.write((const uint8_t *)pcm, bytes) == bytes;
  if (f) f.close();
  if (!ok) {
    LittleFS.remove(vqPath(id));
    Serial.println("voice queue: couldn't save the note");
    return false;
  }
  vqCountCache = ids.size() + 1;
  Serial.printf("voice queue: note %d saved, %u ms, %d waiting\n", id, (unsigned)(samples / 16), vqCountCache);
  return true;
}

static bool vqSending() { return vqInFlight >= 0; }

// The queued note's job came back (notesPoll): `heard` whether its words did.
static void voiceQueueResult(bool heard) {
  if (vqInFlight < 0) return;
  if (heard) {
    LittleFS.remove(vqPath(vqInFlight));
    vqCountCache = -1;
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
  File f = LittleFS.open(vqPath(ids[0]), "r");
  size_t bytes = f ? f.size() : 0;
  vqSaidAt = f ? f.getLastWrite() : 0;  // when it was said: a timer in it counts from then (voiceCmdLate)
  int16_t *pcm = bytes ? (int16_t *)heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM) : nullptr;
  bool ok = pcm && f.read((uint8_t *)pcm, bytes) == bytes;
  if (f) f.close();
  if (!ok) {  // unreadable: it would block the rest
    free(pcm);
    LittleFS.remove(vqPath(ids[0]));
    vqCountCache = -1;
    Serial.printf("voice queue: note %d couldn't be read, dropped\n", ids[0]);
    return;
  }
  String why;
  if (!notesStart(JOB_NOTE, pcm, bytes / 2, "", why)) {  // the job frees pcm either way
    vqNextTry = millis() + 30000;
    return;
  }
  vqInFlight = ids[0];
  voiceBusy = true;
  Serial.printf("voice queue: sending note %d (%u ms)\n", ids[0], (unsigned)(bytes / 32));
}
