// Fork: the lock (Settings > Lock). A 6-digit PIN, asked for only after a long
// while untouched or a start from off, and what the PIN protects kept
// encrypted in flash: notes, Ask's chats, waiting recordings, habits, and the
// settings' passwords, keys and links (config.cpp).
//
// The keys. A random data key encrypts everything. It is stored only wrapped,
// by a key made of the PIN and of a secret burned into the chip that software
// can use and nobody can read out. So a copy of the flash is of no use by
// itself, and PINs can only be tried on this board, about a second each. While
// the board is unlocked the data key is in RTC memory: it survives sleep and a
// restart (an update, a saved setting), not a loss of power.
//
// What it doesn't cover: photos sent to the board, recipes, games, readings,
// the SD card; and whoever holds the board while it is unlocked. See SECURITY.md.
#pragma once
#include <Arduino.h>
#include <vector>

namespace boardlock {

void begin();     // first thing in setup(), before the settings are read
bool on();        // a PIN is set
bool open();      // no PIN, or unlocked: private data can be read
bool sealing();   // private data is written encrypted

// ---- the PIN
enum PinAnswer { PIN_RIGHT, PIN_WRONG, PIN_WAIT, PIN_BROKEN };
PinAnswer tryPin(const char *pin);  // takes about a second
uint32_t waitSeconds();             // until the next try is taken
bool chipHasKey();                  // the permanent step is done already
bool enable(const char *pin, String &why);  // burns the chip's key if it has none; restart after it
bool changePin(const char *pin, String &why);
void turnOff();                     // decrypted at the next start: restart after it

// ---- when
int idleChoice();                   // index into lockrule::IDLE_HOURS
void setIdleChoice(int i);
void used(uint32_t msAgo);          // it was touched
void proved();                      // on a trusted network
bool due();
uint64_t secondsLeft();
void lock();                        // forgets the data key

// ---- trusted networks (only ones with a password)
bool trusted(const String &ssid, const String &pass);
bool setTrusted(const String &ssid, const String &pass, bool on);
int trustedCount();

// ---- private data. `path` is the plain file's; sealed, it's path + ".x".
class Bytes {  // a file's bytes, in PSRAM
 public:
  ~Bytes();
  Bytes() {}
  Bytes(const Bytes &) = delete;
  Bytes &operator=(const Bytes &) = delete;
  const uint8_t *data() const { return at_; }
  size_t size() const { return n_; }
  bool line(String &out);  // the next line, without its end; false: no more
  uint8_t *take();         // the bytes are the caller's to free() now, moved to the block's start
 private:
  friend bool fileRead(const char *path, Bytes &out);
  uint8_t *block_ = nullptr, *at_ = nullptr;
  size_t n_ = 0, next_ = 0;
};
bool fileRead(const char *path, Bytes &out);
bool fileWrite(const char *path, const void *data, size_t n);  // whole, or the old one stays
bool fileExists(const char *path);
void fileRemove(const char *path);
size_t fileSize(const char *path);  // of the plain bytes
String plainName(const String &name);  // without the ".x"
bool sealBytes(const char *name, const std::vector<uint8_t> &in, std::vector<uint8_t> &box);  // for config.cpp
bool openBytes(const char *name, std::vector<uint8_t> &box);                                  // box becomes the plain bytes

// ---- changing over
bool changing();       // the lock was just turned on or off: convert() is due, once unlocked
bool convert();        // files and settings; false: it goes on at the next start
bool clearing();       // old copies are still being written over
bool clearTick();      // a little of that; the loop, when nobody is using the board
void eraseAll();       // "Forgot PIN": the private data, and the lock

}  // namespace boardlock
