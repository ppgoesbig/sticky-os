// Fork: the lock's encryption, on its own so it can be tested on a computer
// (firmware/test/lock). AES-256-GCM: what is changed or swapped for another
// file doesn't open. Nothing here knows about flash or the PIN's screen.
//
// A sealed box: "SBX1", a 12-byte nonce, the ciphertext, a 16-byte tag. Its
// name (the file's path) is part of what the tag covers.
#pragma once
#include <mbedtls/gcm.h>
#include <stddef.h>
#include <stdint.h>
#include <vector>

namespace sealbox {

static const size_t KEY = 32, HEAD = 16, TAG = 16, OVER = HEAD + TAG;

typedef void (*RandomFn)(void *out, size_t n);
// The chip's keyed hash (HMAC-SHA256 with a key only the chip can use).
typedef bool (*ChipFn)(const uint8_t *in, size_t n, uint8_t out[32]);

// Sealing a piece at a time: every piece but the last a multiple of 16 bytes.
class Sealer {
 public:
  Sealer() { mbedtls_gcm_init(&g_); }
  ~Sealer() { mbedtls_gcm_free(&g_); }
  bool begin(const uint8_t key[KEY], const char *name, RandomFn rnd, uint8_t head[HEAD]);
  bool update(const uint8_t *in, uint8_t *out, size_t n);
  bool finish(uint8_t tag[TAG]);
 private:
  mbedtls_gcm_context g_;
};

bool looksSealed(const uint8_t *box, size_t n);
bool seal(const uint8_t key[KEY], const char *name, RandomFn rnd, const uint8_t *in, size_t n, std::vector<uint8_t> &box);
// Opens `box` in place: the plain bytes are at box + HEAD, `plain` of them.
// False when the key, the name or a byte is wrong; box is then of no use.
bool openInPlace(const uint8_t key[KEY], const char *name, uint8_t *box, size_t n, size_t &plain);

// The key that wraps the data key: the PIN through `rounds` turns of the
// chip's keyed hash, one after the other. Only this chip can take the turns.
bool pinKey(ChipFn chip, const char *pin, const uint8_t salt[16], uint32_t rounds, uint8_t out[KEY]);

// What the trusted list keeps of a network: a hash of its name and password
// (keyed), so a changed password is a network not trusted yet.
void trustId(const uint8_t key[KEY], const char *ssid, const char *pass, uint8_t out[8]);

void wipe(void *p, size_t n);  // zeroes the compiler doesn't leave out

}  // namespace sealbox
