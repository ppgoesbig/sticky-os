// See run.sh. Flash and the settings store are looked into byte by byte: what
// is private must not be there once the lock is on, must all be there once
// it's off again, and a power cut at any single write must lose nothing.
#include <LittleFS.h>
#include <Preferences.h>
#include <esp_efuse.h>
#include <esp_system.h>

#include "boardlock.h"
#include "config.h"
#include "lockrule.h"
#include "sealbox.h"

uint64_t clockUs = 1000000;
uint32_t cpuUs;
SerialStub Serial;
Nvs nvs;
int writesLeft = -1;
std::map<std::string, std::string> flash;
size_t flashSize = 4 << 20;
FsStub LittleFS;
esp_reset_reason_t resetReason = ESP_RST_POWERON;
KeyBlock blocks[10];
int burns;
void logf(const char *, ...) {}
void cfgTestReboot();

static int bad, checks;
#define CHECK(x) (checks++, (x) ? (void)0 : (bad++, (void)printf("FAILED line %d: %s\n", __LINE__, #x)))
static const uint64_t HOUR = lockrule::HOUR_US;

static void boot(esp_reset_reason_t why) {
  resetReason = why;
  writesLeft = -1;
  boardlock::begin();
  cfgTestReboot();
  cfg::begin();
}
static void convertAll() { if (boardlock::changing() && boardlock::open()) boardlock::convert(); }

static bool inFlash(const char *what) {
  for (auto &f : flash) if (f.second.find(what) != std::string::npos) return true;
  for (auto &n : nvs) for (auto &k : n.second) if (k.second.find(what) != std::string::npos) return true;
  return false;
}
static std::string readFile(const char *p) {
  boardlock::Bytes b;
  return boardlock::fileRead(p, b) ? std::string((const char *)b.data(), b.size()) : "(none)";
}

static const std::string PCM(100001, '\x5a');
static const char *SECRETS[] = {"buy milk", "what is love", "Meditate", "ZZZZZZ", "homewifi-pass", "sk-test-0123456789abcdef", "Lisbon-town"};

static void fill() {
  flash.clear(), nvs.clear();
  flash["/notes.txt"] = "T0\tbuy milk\nN0\tsecond";
  flash["/habits.txt"] = "Meditate\t1,2\n";
  flash["/ask/000001.txt"] = "v1\tm\t1\t2\t1\twhat is love\n";
  flash["/voiceq/000001.pcm"] = PCM;
  flash["/voiceq/000001.inf"] = "ZZZZZZ";
  flash["/recipes/a.txt"] = "soup";
  boot(ESP_RST_POWERON);
  String err;
  CHECK(cfg::setWifiInPlace({{"Home", "homewifi-pass"}, {"Cafe", ""}}, err));
  auto set = [&](const char *k, const char *json) {
    pj::Val v;
    CHECK(pj::parse(json, strlen(json), v) && cfg::setInPlace(k, v, err));
  };
  set("openai.api_key", "\"sk-test-0123456789abcdef\"");
  set("weather.place", "\"Lisbon-town\"");
  set("weather.lat", "38.71");
  set("mqtt.host", "\"broker.example\"");
}

static bool allThere() {
  auto w = cfg::wifiNetworks();
  return readFile("/notes.txt") == "T0\tbuy milk\nN0\tsecond" && readFile("/habits.txt") == "Meditate\t1,2\n" &&
         readFile("/ask/000001.txt") == "v1\tm\t1\t2\t1\twhat is love\n" && readFile("/voiceq/000001.pcm") == PCM &&
         readFile("/voiceq/000001.inf") == "ZZZZZZ" && w.size() == 2 && w[0].pass == "homewifi-pass" && w[1].ssid == "Cafe" &&
         cfg::str("openai.api_key") == "sk-test-0123456789abcdef" && cfg::str("weather.place") == "Lisbon-town" &&
         fabsf(cfg::real("weather.lat") - 38.71f) < 0.001f && cfg::str("mqtt.host") == "broker.example" && flash["/recipes/a.txt"] == "soup";
}

static void rule() {
  using namespace lockrule;
  Seen s = {100 * HOUR, 100 * HOUR};
  CHECK(!due(s, 12, 111 * HOUR));
  CHECK(due(s, 12, 112 * HOUR));
  s.used = 171 * HOUR;  // in use all the time
  CHECK(!due(s, 12, 171 * HOUR + 1));
  CHECK(due(s, 12, 172 * HOUR));
  CHECK(due(s, 12, 99 * HOUR));  // a clock that went backwards
  CHECK(waitAfter(4) == 0 && waitAfter(5) == 30 && waitAfter(9) == 3600 && waitAfter(255) == 3600);
}

static void boxes() {
  uint8_t key[32] = {1, 2, 3}, other[32] = {9};
  auto rnd = [](void *p, size_t n) { for (size_t i = 0; i < n; i++) ((uint8_t *)p)[i] = rand(); };
  for (size_t n : {0, 1, 15, 16, 17, 4096, 5000}) {
    std::vector<uint8_t> in(n, 7), box;
    CHECK(sealbox::seal(key, "a", rnd, in.data(), n, box) && box.size() == n + sealbox::OVER);
    size_t got = 0;
    auto b = box;
    CHECK(sealbox::openInPlace(key, "a", b.data(), b.size(), got) && got == n && !memcmp(b.data() + sealbox::HEAD, box.data(), 0) && std::equal(in.begin(), in.end(), b.begin() + sealbox::HEAD));
    b = box; CHECK(!sealbox::openInPlace(other, "a", b.data(), b.size(), got));
    b = box; CHECK(!sealbox::openInPlace(key, "b", b.data(), b.size(), got));
    b = box; b[b.size() / 2] ^= 1; CHECK(!sealbox::openInPlace(key, "a", b.data(), b.size(), got));
    b = box; CHECK(!sealbox::openInPlace(key, "a", b.data(), b.size() - 1, got));
  }
}

static void onAndOff() {
  fill();
  for (const char *x : SECRETS) CHECK(inFlash(x));  // or the checks below would prove nothing
  CHECK(allThere() && boardlock::open() && !boardlock::on() && !boardlock::chipHasKey());
  String why;
  CHECK(boardlock::enable("482915", why) && burns == 1 && blocks[EFUSE_BLK_KEY0].hidden);
  boot(ESP_RST_SW);
  CHECK(boardlock::on() && boardlock::open() && boardlock::changing() && allThere());
  convertAll();
  CHECK(!boardlock::changing() && allThere());
  for (const char *s : SECRETS) CHECK(!inFlash(s));
  CHECK(!inFlash("482915"));
  CHECK(inFlash("broker.example"));  // not private: the locked board needs its language, time zone...
  boot(ESP_RST_SW);
  CHECK(boardlock::open() && allThere());

  // Settings changed while it's on stay encrypted, in both slots' forms.
  String err;
  CHECK(cfg::setWifiInPlace({{"Home", "homewifi-pass"}, {"Work", "new-secret-9"}}, err) && !inFlash("new-secret-9"));
  boot(ESP_RST_DEEPSLEEP);
  CHECK(cfg::wifiNetworks().size() == 2 && cfg::wifiNetworks()[1].pass == "new-secret-9");
  CHECK(cfg::setWifiInPlace({{"Home", "homewifi-pass"}, {"Cafe", ""}}, err) && allThere());

  // Trusted: this name with this password only, and never an open one.
  CHECK(!boardlock::trusted("Home", "homewifi-pass") && boardlock::setTrusted("Home", "homewifi-pass", true));
  CHECK(!boardlock::setTrusted("Cafe", "", true) && !boardlock::trusted("Cafe", ""));
  boot(ESP_RST_SW);
  CHECK(boardlock::trusted("Home", "homewifi-pass") && !boardlock::trusted("Home", "changed-pass") && !boardlock::trusted("Home", ""));
  CHECK(boardlock::trustedCount() == 1 && !inFlash("Home"));

  // The countdown, across sleep.
  boardlock::proved();
  clockUs += 11 * HOUR;
  boot(ESP_RST_DEEPSLEEP);
  CHECK(!boardlock::due() && boardlock::secondsLeft() == 3600);
  clockUs += HOUR;
  boot(ESP_RST_DEEPSLEEP);
  CHECK(boardlock::open() && boardlock::due() && boardlock::secondsLeft() == 0);
  boardlock::proved();
  CHECK(!boardlock::due());
  for (int i = 0; i < 71; i++) clockUs += HOUR, boardlock::used(0), CHECK(!boardlock::due());
  clockUs += HOUR, boardlock::used(0);
  CHECK(boardlock::due());

  // Locked: nothing opens, nothing is written, and only the PIN helps.
  boardlock::lock();
  boot(ESP_RST_SW);
  CHECK(boardlock::on() && !boardlock::open() && readFile("/notes.txt") == "(none)" && cfg::wifiNetworks().empty());
  CHECK(cfg::str("openai.api_key") == "" && cfg::str("mqtt.host") == "broker.example" && !boardlock::trusted("Home", "homewifi-pass"));
  CHECK(!boardlock::fileWrite("/notes.txt", "x", 1) && !boardlock::sealing());
  CHECK(boardlock::tryPin("000000") == boardlock::PIN_WRONG && !boardlock::open());
  CHECK(boardlock::tryPin("482915") == boardlock::PIN_RIGHT && boardlock::open());
  cfg::unlocked();
  CHECK(allThere() && boardlock::trusted("Home", "homewifi-pass"));

  // From off, or a USB cable's reset: locked, whatever the memory held.
  boot(ESP_RST_POWERON);
  CHECK(!boardlock::open());
  boot(ESP_RST_SW);  // and a restart after that doesn't bring it back
  CHECK(!boardlock::open());

  // Wrong PINs make it wait, also across a loss of power.
  for (int i = 0; i < 5; i++) CHECK(boardlock::tryPin("111111") == boardlock::PIN_WRONG);
  CHECK(boardlock::waitSeconds() > 25 && boardlock::tryPin("482915") == boardlock::PIN_WAIT);
  clockUs = 5000000;
  boot(ESP_RST_POWERON);
  CHECK(boardlock::waitSeconds() > 25 && boardlock::tryPin("482915") == boardlock::PIN_WAIT);
  clockUs += 31000000;
  CHECK(boardlock::tryPin("482915") == boardlock::PIN_RIGHT && boardlock::waitSeconds() == 0);
  cfg::unlocked();

  // Another PIN: the old one is no good, the data stays.
  CHECK(boardlock::changePin("903318", why));
  boot(ESP_RST_SW);
  CHECK(boardlock::open() && allThere());
  boot(ESP_RST_POWERON);
  CHECK(boardlock::tryPin("482915") == boardlock::PIN_WRONG && boardlock::tryPin("903318") == boardlock::PIN_RIGHT);
  cfg::unlocked();
  CHECK(allThere());

  // The same flash in another chip doesn't open, with the right PIN too.
  blocks[EFUSE_BLK_KEY0].key[0] ^= 1;
  boot(ESP_RST_POWERON);
  CHECK(boardlock::tryPin("903318") == boardlock::PIN_WRONG);
  blocks[EFUSE_BLK_KEY0].key[0] ^= 1;
  CHECK(boardlock::tryPin("903318") == boardlock::PIN_RIGHT);
  cfg::unlocked();

  // The free space is written over, once.
  CHECK(boardlock::clearing());
  int turns = 0;
  while (boardlock::clearTick()) turns++;
  CHECK(turns > 10 && !boardlock::clearing() && !flash.count("/clear.bin") && allThere());

  // Off: all plain again, nothing left of the lock, and on again takes no second burn.
  boardlock::turnOff();
  boot(ESP_RST_SW);
  CHECK(boardlock::open() && boardlock::changing() && allThere());
  convertAll();
  CHECK(!boardlock::on() && allThere());
  boot(ESP_RST_POWERON);
  CHECK(!boardlock::on() && allThere());
  for (auto &f : flash) CHECK(!String(f.first).endsWith(".x"));
  CHECK(boardlock::enable("482915", why) && burns == 1);
  boardlock::eraseAll();
  CHECK(!boardlock::on() && readFile("/notes.txt") == "(none)" && !inFlash("buy milk"));
}

// The power goes at the n-th write, for every n, while the lock is turned on,
// used, and turned off; the board then starts from off.
static void cuts() {
  int points = 0;
  for (int way = 0; way < 3; way++)  // 0 on, 1 a new PIN, 2 off
    for (int cut = 0;; cut++) {
      fill();
      String why;
      if (way) {
        boardlock::enable("482915", why);
        boot(ESP_RST_SW);
        convertAll();
      }
      bool done = false;
      writesLeft = cut;
      try {
        if (way == 0) boardlock::enable("482915", why);
        if (way == 1) boardlock::changePin("903318", why);
        if (way == 2) boardlock::turnOff();
        int left = writesLeft;
        boot(ESP_RST_SW);
        writesLeft = left;
        convertAll();
        done = true;
      } catch (CutOff &) {}
      writesLeft = -1;
      boot(ESP_RST_POWERON);
      if (!boardlock::open()) {
        bool in = boardlock::tryPin("482915") == boardlock::PIN_RIGHT || boardlock::tryPin("903318") == boardlock::PIN_RIGHT;
        CHECK(in);
        cfg::unlocked();
      }
      CHECK(allThere());
      convertAll();
      CHECK(!boardlock::changing() && allThere());
      if (boardlock::on()) for (const char *s : SECRETS) CHECK(!inFlash(s));
      points++;
      if (done) break;
    }
  printf("lock: %d places to cut the power\n", points);
}

// A full flash while encrypting: what doesn't fit stays plain, whole, and is tried again.
static void fullFlash() {
  fill();
  String why;
  boardlock::enable("482915", why);
  flashSize = LittleFS.usedBytes() + 2000;
  boot(ESP_RST_SW);
  convertAll();
  CHECK(boardlock::changing() && allThere());
  flashSize = 4 << 20;
  boot(ESP_RST_SW);
  convertAll();
  CHECK(!boardlock::changing() && allThere() && !inFlash("ZZZZZZ") && !flash.count("/voiceq/000001.pcm"));
}

int main() {
  rule();
  boxes();
  onAndOff();
  cuts();
  fullFlash();
  printf("lock: %d checks, %d failed\n", checks, bad);
  return bad != 0;
}
