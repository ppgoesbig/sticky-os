#include "boardlock.h"

#include <LittleFS.h>
#include <Preferences.h>
#include <esp_efuse.h>
#include <esp_heap_caps.h>
#include <esp_hmac.h>
#include <esp_random.h>
#include <esp_rtc_time.h>
#include <esp_system.h>

#include <mbedtls/sha256.h>

#include "config.h"
#include "lockrule.h"
#include "sealbox.h"

namespace boardlock {

static const char *NS = "lock";       // NVS: not among what a factory reset erases
static const uint32_t KEEP = 0x4B45504C;

// What NVS keeps. Written whole, so a new PIN replaces the old one in one step.
struct Header {
  uint8_t version, block;  // block: the eFuse key block (HMAC_KEYn)
  uint8_t salt[16];
  uint32_t rounds;
  uint8_t wrapped[sealbox::KEY + sealbox::OVER];
} __attribute__((packed));

// RTC memory that a restart leaves alone (and a loss of power fills with noise).
struct Kept {
  uint32_t magic;
  uint8_t key[sealbox::KEY];
  uint8_t salt[16];  // whose key it is
  lockrule::Seen seen;
  uint32_t sum;
};
RTC_NOINIT_ATTR static Kept kept;
RTC_DATA_ATTR static uint64_t failedAt;  // the chip's clock at the last wrong PIN

enum Change : uint8_t { CH_NONE, CH_SEALING, CH_OPENING };

static Header header;
static bool isOn, isOpen;
static uint8_t change, fails, idle = lockrule::IDLE_DEFAULT;
static bool clearDue;
static std::vector<uint8_t> trustList;  // 8 bytes a network

static uint64_t nowUs() { return esp_rtc_get_time_us(); }

static uint32_t sumOf(const Kept &k) {
  const uint8_t *b = (const uint8_t *)&k;
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < offsetof(Kept, sum); i++) h = (h ^ b[i]) * 16777619u;
  return h;
}
static void keep() { kept.sum = sumOf(kept); }

static bool chipHash(const uint8_t *in, size_t n, uint8_t out[32]) {
  return esp_hmac_calculate((hmac_key_id_t)header.block, in, n, out) == ESP_OK;
}

// esp_random() is only sure to be random with the radio on, and a restart may
// come before that: the chip's clock and a count go in too.
static void randomBytes(void *out, size_t n) {
  static uint32_t count;
  uint8_t *o = (uint8_t *)out;
  while (n) {
    struct { uint32_t r[16]; uint64_t t; uint32_t c; } mix;
    esp_fill_random(mix.r, sizeof mix.r);
    mix.t = nowUs() ^ ((uint64_t)micros() << 32), mix.c = ++count;
    uint8_t h[32];
    mbedtls_sha256((const uint8_t *)&mix, sizeof mix, h, 0);
    size_t k = n < sizeof h ? n : sizeof h;
    memcpy(o, h, k);
    o += k, n -= k;
  }
}

static void saveU8(const char *key, uint8_t v) {
  Preferences p;
  if (!p.begin(NS, false)) return;
  p.putUChar(key, v);
  p.end();
}

static bool headerSave(const Header &h) {
  Preferences p, back;
  if (!p.begin(NS, false)) return false;
  bool ok = p.putBytes("hdr", &h, sizeof h) == sizeof h;
  p.end();
  Header check;
  ok = ok && back.begin(NS, true) && back.getBytes("hdr", &check, sizeof check) == sizeof check && !memcmp(&check, &h, sizeof h);
  back.end();
  return ok;
}

static void trustLoad() {
  trustList.clear();
  Preferences p;
  if (!isOn || !isOpen || !p.begin(NS, true)) return;
  size_t n = p.isKey("trust") ? p.getBytesLength("trust") : 0;
  std::vector<uint8_t> b(n);
  if (n && p.getBytes("trust", b.data(), n) == n && openBytes("trust", b)) trustList = b;
  p.end();
}

void begin() {
  Preferences p;
  isOn = false, isOpen = true;
  if (p.begin(NS, true)) {
    isOn = p.isKey("hdr") && p.getBytes("hdr", &header, sizeof header) == sizeof header && header.version == 1;
    change = p.isKey("chg") ? p.getUChar("chg", 0) : 0;
    fails = p.isKey("fails") ? p.getUChar("fails", 0) : 0;
    clearDue = p.isKey("clear") && p.getBool("clear", false);
    if (p.isKey("idle")) idle = p.getUChar("idle", lockrule::IDLE_DEFAULT) % lockrule::IDLE_CHOICES;
    p.end();
  }
  if (!isOn) {
    change = CH_NONE;
    sealbox::wipe(&kept, sizeof kept);
    return;
  }
  // A start from off, or by the reset line a USB cable pulls, never keeps the key.
  esp_reset_reason_t why = esp_reset_reason();
  bool ran = why == ESP_RST_DEEPSLEEP || why == ESP_RST_SW || why == ESP_RST_PANIC || why == ESP_RST_INT_WDT || why == ESP_RST_TASK_WDT ||
             why == ESP_RST_WDT;
  isOpen = ran && kept.magic == KEEP && kept.sum == sumOf(kept) && !memcmp(kept.salt, header.salt, sizeof kept.salt);
  if (!isOpen) sealbox::wipe(&kept, sizeof kept);
  if (lockrule::waitAfter(fails) && (!failedAt || failedAt > nowUs())) failedAt = nowUs();  // a restart doesn't shorten the wait
  trustLoad();
  Serial.printf("lock: %s\n", isOpen ? "on, unlocked" : "on, locked");
}

bool on() { return isOn; }
bool open() { return isOpen; }
bool sealing() { return isOn && isOpen && change != CH_OPENING; }

// ---- the PIN

uint32_t waitSeconds() {
  uint64_t wait = lockrule::waitAfter(fails) * 1000000ULL, now = nowUs();
  if (!wait || now >= failedAt + wait) return 0;
  return (failedAt + wait - now) / 1000000 + 1;
}

static void unlocked(const uint8_t *key) {
  memcpy(kept.key, key, sizeof kept.key);
  memcpy(kept.salt, header.salt, sizeof kept.salt);
  kept.magic = KEEP;
  kept.seen.used = kept.seen.proved = nowUs();
  keep();
  isOpen = true;
}

PinAnswer tryPin(const char *pin) {
  if (!isOn) return PIN_BROKEN;
  if (waitSeconds()) return PIN_WAIT;
  // Counted before it's tried: pulling the power doesn't make it free.
  uint8_t before = fails;
  if (fails < 255) saveU8("fails", ++fails);
  failedAt = nowUs();
  uint8_t key[sealbox::KEY], box[sizeof header.wrapped];
  size_t n = 0;
  memcpy(box, header.wrapped, sizeof box);
  if (!sealbox::pinKey(chipHash, pin, header.salt, header.rounds, key)) {
    saveU8("fails", fails = before);  // the chip didn't answer: not a wrong PIN
    return PIN_BROKEN;
  }
  bool right = sealbox::openInPlace(key, "data key", box, sizeof box, n) && n == sealbox::KEY;
  if (right) {
    unlocked(box + sealbox::HEAD);
    saveU8("fails", fails = 0);
    trustLoad();
  }
  sealbox::wipe(key, sizeof key);
  sealbox::wipe(box, sizeof box);
  Serial.printf("lock: PIN %s\n", right ? "right" : "wrong");
  return right ? PIN_RIGHT : PIN_WRONG;
}

static esp_efuse_block_t chipBlock(bool made) {  // one with the chip's secret, or an empty one
  // Not KEY5: the ESP32-S3's block 9 can't take every purpose.
  for (int b = EFUSE_BLK_KEY0; b <= EFUSE_BLK_KEY4; b++) {
    esp_efuse_block_t k = (esp_efuse_block_t)b;
    if (made ? esp_efuse_get_key_purpose(k) == ESP_EFUSE_KEY_PURPOSE_HMAC_UP && esp_efuse_get_key_dis_read(k) : esp_efuse_key_block_unused(k))
      return k;
  }
  return EFUSE_BLK_KEY_MAX;
}

bool chipHasKey() { return chipBlock(true) != EFUSE_BLK_KEY_MAX; }

// The permanent step: a random secret into an empty key block, for the chip's
// HMAC unit only, unreadable from then on. All in one burn.
static bool chipKeyMake(String &why) {
  esp_efuse_block_t b = chipBlock(false);
  if (b == EFUSE_BLK_KEY_MAX) return why = "the chip has no free key block", false;
  uint8_t secret[32];
  randomBytes(secret, sizeof secret);
  esp_err_t err = esp_efuse_batch_write_begin();
  if (err == ESP_OK) {
    err = esp_efuse_write_key(b, ESP_EFUSE_KEY_PURPOSE_HMAC_UP, secret, sizeof secret);
    if (err == ESP_OK) err = esp_efuse_set_key_dis_read(b);
    if (err == ESP_OK) err = esp_efuse_batch_write_commit();
    else esp_efuse_batch_write_cancel();
  }
  sealbox::wipe(secret, sizeof secret);
  Serial.printf("lock: chip key in block %d: %s\n", (int)b, esp_err_to_name(err));
  if (err != ESP_OK || chipBlock(true) == EFUSE_BLK_KEY_MAX) return why = String("the chip's key: ") + esp_err_to_name(err), false;
  return true;
}

// `key`, wrapped by `pin`, into `h`; checked by unwrapping it again from scratch.
static bool wrap(Header &h, const char *pin, const uint8_t *key, String &why) {
  uint8_t k[sealbox::KEY], box[sizeof h.wrapped];
  std::vector<uint8_t> made;
  randomBytes(h.salt, sizeof h.salt);
  size_t n = 0;
  bool ok = sealbox::pinKey(chipHash, pin, h.salt, h.rounds, k) && sealbox::seal(k, "data key", randomBytes, key, sealbox::KEY, made) &&
            made.size() == sizeof h.wrapped;
  if (ok) {
    memcpy(h.wrapped, made.data(), sizeof h.wrapped);
    memcpy(box, h.wrapped, sizeof box);
    ok = sealbox::pinKey(chipHash, pin, h.salt, h.rounds, k) && sealbox::openInPlace(k, "data key", box, sizeof box, n) &&
         n == sealbox::KEY && !memcmp(box + sealbox::HEAD, key, sealbox::KEY);
  }
  sealbox::wipe(k, sizeof k);
  sealbox::wipe(box, sizeof box);
  if (!ok) why = "the key didn't check out";
  return ok;
}

bool enable(const char *pin, String &why) {
  if (isOn) return why = "on already", false;
  if (!chipHasKey() && !chipKeyMake(why)) return false;
  Header h = {};
  h.version = 1;
  h.block = header.block = chipBlock(true) - EFUSE_BLK_KEY0;
  // The chip answers, and not the same to everything.
  uint8_t a[32] = {}, b[32] = {};
  if (!chipHash((const uint8_t *)"a", 1, a) || !chipHash((const uint8_t *)"b", 1, b) || !memcmp(a, b, 32)) return why = "the chip's key doesn't work", false;
  // As many turns as take about 0.9 s here.
  const uint32_t probe = 1000;
  uint32_t t = micros();
  if (!sealbox::pinKey(chipHash, "000000", h.salt, probe, a)) return why = "the chip's key doesn't work", false;
  t = max<uint32_t>(1, micros() - t);
  h.rounds = constrain((uint32_t)(900000ULL * probe / t), 5000u, 400000u);
  uint8_t key[sealbox::KEY];
  randomBytes(key, sizeof key);
  bool ok = wrap(h, pin, key, why);
  if (ok) {
    saveU8("fails", fails = 0);
    saveU8("chg", CH_SEALING);
    ok = headerSave(h);
    if (!ok) {
      Preferences p;
      if (p.begin(NS, false)) p.remove("hdr"), p.remove("chg"), p.end();
      why = "storage full";
    }
  }
  if (ok) {
    header = h;
    isOn = true, change = CH_SEALING;
    unlocked(key);
    trustList.clear();
    Serial.printf("lock: turned on, %lu turns a PIN\n", (unsigned long)h.rounds);
  }
  sealbox::wipe(key, sizeof key);
  return ok;
}

bool changePin(const char *pin, String &why) {
  if (!isOn || !isOpen) return why = "locked", false;
  Header h = header;
  if (!wrap(h, pin, kept.key, why)) return false;
  if (!headerSave(h)) return why = "storage full", false;
  header = h;
  memcpy(kept.salt, h.salt, sizeof kept.salt);
  keep();
  return true;
}

void turnOff() {
  if (isOn && isOpen) saveU8("chg", change = CH_OPENING);
}

// ---- when

int idleChoice() { return idle; }
void setIdleChoice(int i) { saveU8("idle", idle = constrain(i, 0, lockrule::IDLE_CHOICES - 1)); }

void used(uint32_t msAgo) {
  if (!isOn || !isOpen) return;
  uint64_t now = nowUs(), at = now - min<uint64_t>(now, msAgo * 1000ULL);
  if (at <= kept.seen.used) return;
  kept.seen.used = at;
  keep();
}

void proved() {
  if (!isOn || !isOpen) return;
  kept.seen.used = kept.seen.proved = nowUs();
  keep();
}

bool due() { return isOn && isOpen && lockrule::due(kept.seen, lockrule::IDLE_HOURS[idle], nowUs()); }

uint64_t secondsLeft() {
  if (!isOn || !isOpen) return 0;
  uint64_t at = lockrule::dueAt(kept.seen, lockrule::IDLE_HOURS[idle]), now = nowUs();
  return at > now ? (at - now) / 1000000 : 0;
}

void lock() {
  if (!isOn) return;
  sealbox::wipe(&kept, sizeof kept);
  isOpen = false;
  Serial.println("lock: locked");
}

// ---- trusted networks

static int trustAt(const String &ssid, const String &pass) {
  if (!isOn || !isOpen || !pass.length()) return -1;
  uint8_t id[8];
  sealbox::trustId(kept.key, ssid.c_str(), pass.c_str(), id);
  for (size_t i = 0; i + 8 <= trustList.size(); i += 8)
    if (!memcmp(&trustList[i], id, 8)) return i;
  return -1;
}

bool trusted(const String &ssid, const String &pass) { return trustAt(ssid, pass) >= 0; }

bool setTrusted(const String &ssid, const String &pass, bool want) {
  if (!isOn || !isOpen || !pass.length()) return false;
  int at = trustAt(ssid, pass);
  if ((at >= 0) == want) return true;
  std::vector<uint8_t> list = trustList, box;
  if (want) {
    uint8_t id[8];
    sealbox::trustId(kept.key, ssid.c_str(), pass.c_str(), id);
    list.insert(list.end(), id, id + 8);
    if (list.size() > 8 * 24) list.erase(list.begin(), list.begin() + 8);  // ones long forgotten
  } else list.erase(list.begin() + at, list.begin() + at + 8);
  Preferences p;
  if (!sealBytes("trust", list, box) || !p.begin(NS, false)) return false;
  bool ok = p.putBytes("trust", box.data(), box.size()) == box.size();
  p.end();
  if (ok) trustList = list;
  return ok;
}

int trustedCount() {  // among the saved networks
  int n = 0;
  if (isOn && isOpen)
    for (const WifiCred &w : cfg::wifiNetworks()) n += trusted(w.ssid, w.pass);
  return n;
}

// ---- private data

bool sealBytes(const char *name, const std::vector<uint8_t> &in, std::vector<uint8_t> &box) {
  return isOn && isOpen && sealbox::seal(kept.key, name, randomBytes, in.data(), in.size(), box);
}

bool openBytes(const char *name, std::vector<uint8_t> &box) {
  size_t n = 0;
  if (!isOn || !isOpen || !sealbox::openInPlace(kept.key, name, box.data(), box.size(), n)) return false;
  box.erase(box.begin(), box.begin() + sealbox::HEAD);
  box.resize(n);
  return true;
}

static String sealedPath(const char *path) { return String(path) + ".x"; }
String plainName(const String &name) { return name.endsWith(".x") ? name.substring(0, name.length() - 2) : name; }

Bytes::~Bytes() { free(block_); }

uint8_t *Bytes::take() {
  if (at_ != block_) memmove(block_, at_, n_);
  uint8_t *b = block_;
  block_ = at_ = nullptr, n_ = 0;
  return b;
}

bool Bytes::line(String &out) {
  out = "";
  if (next_ >= n_) return false;
  const uint8_t *from = at_ + next_, *nl = (const uint8_t *)memchr(from, '\n', n_ - next_);
  size_t len = nl ? nl - from : n_ - next_;
  out.concat((const char *)from, len);
  next_ += len + (nl ? 1 : 0);
  return true;
}

// Which of a file's two forms counts: the one being written now, else the other.
// (Both are there only when the power went between writing one and removing the other.)
static String formOf(const char *path, bool &sealed) {
  String x = sealedPath(path);
  bool haveX = isOn && isOpen && LittleFS.exists(x), have = LittleFS.exists(path);
  sealed = haveX && (sealing() || !have);
  return sealed ? x : have ? String(path) : String();
}

bool fileExists(const char *path) {
  bool sealed;
  return formOf(path, sealed).length() > 0;
}

size_t fileSize(const char *path) {
  bool sealed;
  String at = formOf(path, sealed);
  File f = at.length() ? LittleFS.open(at, "r") : File();
  size_t n = f ? f.size() : 0;
  return !sealed ? n : n > sealbox::OVER ? n - sealbox::OVER : 0;
}

void fileRemove(const char *path) {
  String x = sealedPath(path);
  if (LittleFS.exists(path)) LittleFS.remove(path);
  if (LittleFS.exists(x)) LittleFS.remove(x);
}

bool fileRead(const char *path, Bytes &out) {
  bool sealed;
  String at = formOf(path, sealed);
  File f = at.length() ? LittleFS.open(at, "r") : File();
  if (!f || f.isDirectory()) return false;
  size_t n = f.size();
  free(out.block_);
  out.at_ = nullptr, out.n_ = out.next_ = 0;
  out.block_ = (uint8_t *)heap_caps_malloc(n + 16, MALLOC_CAP_SPIRAM);
  if (!out.block_ || (n && f.read(out.block_, n) != n)) return false;
  out.at_ = out.block_, out.n_ = n;
  if (!sealed) return true;
  size_t plain = 0;
  if (!sealbox::openInPlace(kept.key, path, out.block_, n, plain)) {
    Serial.printf("lock: %s doesn't open\n", at.c_str());
    out.at_ = nullptr, out.n_ = 0;
    return false;
  }
  out.at_ = out.block_ + sealbox::HEAD, out.n_ = plain;
  return true;
}

bool fileWrite(const char *path, const void *data, size_t n) {
  if (!isOpen) return false;
  bool x = sealing();
  String to = x ? sealedPath(path) : String(path), other = x ? String(path) : sealedPath(path), tmp = to + ".tmp";
  File f = LittleFS.open(tmp, "w");
  if (!f) return false;
  const uint8_t *in = (const uint8_t *)data;
  bool ok = true;
  if (!x) ok = !n || f.write(in, n) == n;
  else {
    sealbox::Sealer s;
    uint8_t head[sealbox::HEAD], tag[sealbox::TAG];
    const size_t STEP = 4096;
    uint8_t *part = (uint8_t *)malloc(STEP);
    ok = part && s.begin(kept.key, path, randomBytes, head) && f.write(head, sizeof head) == sizeof head;
    for (size_t at = 0; ok && at < n; at += STEP) {
      size_t k = min(STEP, n - at);
      ok = s.update(in + at, part, k) && f.write(part, k) == k;
    }
    ok = ok && s.finish(tag) && f.write(tag, sizeof tag) == sizeof tag;
    free(part);
  }
  f.close();
  if (ok) {  // a full flash can fail at the close: is it all there?
    File back = LittleFS.open(tmp, "r");
    ok = back && back.size() == n + (x ? sealbox::OVER : 0);
  }
  // (LittleFS renames over an existing file; if it ever refused, the old one goes first.)
  if (ok && !LittleFS.rename(tmp, to)) ok = LittleFS.remove(to) && LittleFS.rename(tmp, to);
  if (!ok) {
    LittleFS.remove(tmp);
    return false;
  }
  if (LittleFS.exists(other)) LittleFS.remove(other);
  return true;
}

// ---- changing over

static const char *const FILES[] = {"/notes.txt", "/habits.txt"};
static const char *const DIRS[] = {"/ask", "/voiceq"};

static std::vector<String> privateFiles() {  // by their plain names, each once
  std::vector<String> out;
  for (const char *f : FILES) out.push_back(f);
  for (const char *d : DIRS) {
    if (!LittleFS.exists(d)) continue;
    File dir = LittleFS.open(d);
    if (!dir || !dir.isDirectory()) continue;
    for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
      String name = f.name();
      name = String(d) + "/" + plainName(name.substring(name.lastIndexOf('/') + 1));
      bool seen = false;
      for (const String &o : out) seen |= o == name;
      if (!seen) out.push_back(name);
    }
  }
  return out;
}

bool changing() { return isOn && change != CH_NONE; }

// Deleted settings stay readable in flash until their page is reused. With the
// store filled to the brim, every page that holds any has been compacted.
static void settingsClear() {
  Preferences p;
  if (!p.begin("lockfill", false)) return;
  p.clear();
  char key[16];
  int n = 0;
  for (; n < 2000; n++) {
    snprintf(key, sizeof key, "f%d", n);
    if (!p.putUInt(key, 0)) break;
  }
  p.clear();
  p.end();
  Serial.printf("lock: the settings' old copies cleared (%d fillers)\n", n);
}

bool convert() {
  if (!changing() || !isOpen) return true;
  bool ok = true;
  int files = 0;
  for (const String &path : privateFiles()) {
    if (path.endsWith(".tmp")) {  // a write that was cut short
      LittleFS.remove(path);
      continue;
    }
    bool sealed;
    String at = formOf(path.c_str(), sealed);
    if (!at.length()) continue;
    if (sealed == sealing()) {  // done before: only the other form may be left
      String other = sealed ? path : sealedPath(path.c_str());
      if (LittleFS.exists(other)) LittleFS.remove(other);
      continue;
    }
    Bytes b;
    bool moved = fileRead(path.c_str(), b) && fileWrite(path.c_str(), b.data(), b.size());
    if (moved) files++;
    else Serial.printf("lock: %s couldn't be changed over\n", path.c_str());
    ok = ok && moved;
  }
  ok = cfg::convert() && ok;
  Serial.printf("lock: %d files changed over%s\n", files, ok ? "" : ", not everything");
  if (!ok) return false;
  bool wasSealing = change == CH_SEALING;
  Preferences p;
  if (!wasSealing) {  // off: the data is plain again, so the lock can go
    if (!p.begin(NS, false)) return false;
    p.clear();
    p.end();
    sealbox::wipe(&kept, sizeof kept);
    isOn = false, isOpen = true, change = CH_NONE, clearDue = false, fails = 0;
    trustList.clear();
    return true;
  }
  settingsClear();
  if (p.begin(NS, false)) p.putBool("clear", true), p.end();
  clearDue = true;
  saveU8("chg", change = CH_NONE);
  return true;
}

// ---- the files' old copies: LittleFS leaves a deleted file's blocks as they
// were, so the free space is written over once, by a file that grows into it.

static const char *CLEAR = "/clear.bin";
static File clearFile;
static int clearSteps;

bool clearing() { return clearDue; }

bool clearTick() {
  if (!clearDue) return false;
  static uint8_t block[4096];
  size_t left = LittleFS.totalBytes() - LittleFS.usedBytes();
  bool last = left < 1024 * 1024;  // the end in one go, so others never find the flash full
  if (!clearFile) clearFile = LittleFS.open(CLEAR, "a");
  bool ok = (bool)clearFile;
  for (int i = 0; ok && (last || i < 8); i++) ok = clearFile.write(block, sizeof block) == sizeof block;
  if (++clearSteps % 8 == 0 || !ok || last) clearFile.close();  // what's written counts, if the board sleeps now
  if (ok) return true;
  LittleFS.remove(CLEAR);
  // Small files live inside the folders' own blocks: turn those over too.
  for (const char *d : {"", "/ask", "/voiceq"}) {
    if (*d && !LittleFS.exists(d)) continue;
    String p = String(d) + "/clear.tmp";
    for (int i = 0; i < 24; i++) {
      File f = LittleFS.open(p, "w");
      if (f) f.write(block, 400), f.close();
      LittleFS.remove(p);
    }
  }
  Preferences p;
  if (p.begin(NS, false)) p.remove("clear"), p.end();
  clearDue = false;
  Serial.println("lock: the files' old copies cleared");
  return false;
}

void eraseAll() {
  if (LittleFS.begin(true))
    for (const String &path : privateFiles()) fileRemove(path.c_str());
  Preferences p;
  if (p.begin(NS, false)) p.clear(), p.end();
  sealbox::wipe(&kept, sizeof kept);
  isOn = false, isOpen = true, change = CH_NONE, clearDue = false, fails = 0;
  trustList.clear();
  Serial.println("lock: everything private erased");
}

}  // namespace boardlock
