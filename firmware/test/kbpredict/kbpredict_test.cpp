// Which key a tap is for: the middle of a key always types it, and typing
// with a finger that lands a little off comes out better than with the nearest key.
#include <stdio.h>
#include <ctype.h>
#include <math.h>
#include <random>
#include <string.h>
#include <string>
#include <fstream>
#include <sstream>
#include <vector>
#include "kbpredict.h"

struct Key { int16_t x, y, w, h; uint16_t code; };
static int failed;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); failed++; } } while (0)

// As keyboardKeys() lays them out in English (a01_keyboard.ino), W wide.
static std::vector<Key> layout(int W, int pitch) {
  const char *rows[] = {"qwertyuiop", "asdfghjkl", "zxcvbnm"};
  std::vector<Key> k;
  auto add = [&](int row, int from, int to, int halves, int code) {
    int a = 2 + from * (W - 4) / halves, b = 2 + to * (W - 4) / halves;
    k.push_back({(int16_t)(a + 2), (int16_t)(row * pitch), (int16_t)(b - a - 5), (int16_t)(pitch - 8), (uint16_t)code});
  };
  for (int r = 0; r < 3; r++) {
    int n = strlen(rows[r]);
    for (int i = 0; i < n; i++) add(r, 10 - n + 2 * i, 12 - n + 2 * i, 20, rows[r][i]);
  }
  add(2, 0, 3, 20, 1), add(2, 17, 20, 20, 2);  // shift, backspace
  add(3, 0, 3, 20, 3), add(3, 3, 5, 20, 4), add(3, 5, 7, 20, ','), add(3, 7, 14, 20, ' '), add(3, 14, 16, 20, '.'), add(3, 16, 20, 20, 5);
  return k;
}

int main() {
  for (int tall = 0; tall < 2; tall++) {
    auto keys = layout(tall ? 480 : 800, tall ? 80 : 68);
    int n = keys.size();
    // Whatever came before, a key's middle is its own, and so are all of shift, backspace and the rest.
    int wrong = 0;
    for (int a = 0; a < 27; a++)
      for (int b = 0; b < 27; b++)
        for (int i = 0; i < n; i++) {
          const Key &k = keys[i];
          bool letter = isalpha(k.code) || k.code == ' ';
          int in = letter ? kbpredict::EDGE : 0;
          for (int x : {k.x + in, k.x + k.w / 2, k.x + k.w - in - 1})
            for (int y : {k.y + in, k.y + k.h / 2, k.y + k.h - in - 1})
              wrong += kbpredict::pick(keys.data(), n, x, y, a < 26 ? 'a' + a : ' ', b < 26 ? 'a' + b : ' ') != i;
        }
    CHECK(!wrong, "%d taps in the middle of a key typed another", wrong);
    CHECK(kbpredict::pick(keys.data(), n, 100, -60, 't', 'h') == -1, "a tap far above the keys typed something");
    // On the line between two keys the likelier letter wins, either way round: "th" + e, not w; "the q" then u, not y.
    auto at = [&](int c) { for (auto &k : keys) if (k.code == c) return k; return keys[0]; };
    auto between = [&](int l, int a, int b) { Key k = at(l); return (int)keys[kbpredict::pick(keys.data(), n, k.x + k.w + 2, k.y + 20, a, b)].code; };
    CHECK(between('w', 't', 'h') == 'e', "th_: %c", between('w', 't', 'h'));
    CHECK(between('y', ' ', 'q') == 'u', "q_: %c", between('y', ' ', 'q'));
    CHECK(between('e', 'T', 'H') == 'e', "TH_: %c", between('e', 'T', 'H'));

    // The guide typed with a finger that lands off by about 1.5 mm (235 px an inch).
    std::ifstream f("../../../docs/guide.md");
    std::stringstream ss;
    ss << f.rdbuf();
    std::string text;
    for (char c : ss.str()) {
      c = isalpha((unsigned char)c) ? tolower(c) : ' ';
      if (c != ' ' || (text.size() && text.back() != ' ')) text += c;
    }
    CHECK(text.size() > 20000, "the guide has only %zu letters", text.size());
    std::mt19937 rng(1);
    std::normal_distribution<double> off(0, 1.5 / 25.4 * 235);
    int before = 0, after = 0, a = ' ', b = ' ';
    for (char c : text) {
      Key k = at(c);
      int x = k.x + k.w / 2 + lround(off(rng)), y = k.y + k.h / 2 + lround(off(rng));
      int p = kbpredict::nearest(keys.data(), n, x, y), q = kbpredict::pick(keys.data(), n, x, y, a, b);
      before += p < 0 || keys[p].code != c, after += q < 0 || keys[q].code != c;
      a = b, b = c;
    }
    printf("%s: %.1f%% wrong keys with the nearest, %.1f%% with the likely ones reaching further\n", tall ? "portrait" : "landscape",
           100.0 * before / text.size(), 100.0 * after / text.size());
    CHECK(after < before && (!tall || after < before * 0.75), "no better: %d, was %d", after, before);
  }
  if (!failed) printf("kbpredict: all passed\n");
  return failed ? 1 : 0;
}
