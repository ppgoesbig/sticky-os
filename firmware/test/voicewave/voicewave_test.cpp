#include <cstddef>
#include <cstdio>
#include <cstring>
#include <vector>
#include "dictation.h"
#include "voicewave.h"

static int failed;
#define CHECK(c) do { if (!(c)) failed++, printf("FAILED line %d: %s\n", __LINE__, #c); } while (0)

int main() {
  static_assert(sizeof(VoiceInfo) == 12 + VOICE_BARS, "the .inf file's layout");
  const size_t N = 16000 * 30;  // the longest recording
  uint8_t bars[VOICE_BARS];

  std::vector<int16_t> pcm(N, 0);
  voiceBars(pcm.data(), N, bars);  // silence is flat, and divides by nothing
  for (int b : bars) CHECK(b == 0);

  // Quiet first half, loud second half, at full scale (no overflow).
  for (size_t i = 0; i < N; i++) pcm[i] = (i < N / 2 ? 8000 : 32000) * (i % 2 ? 1 : -1);
  voiceBars(pcm.data(), N, bars);
  for (int i = 0; i < VOICE_BARS; i++) CHECK(i < VOICE_BARS / 2 ? bars[i] >= 62 && bars[i] <= 66 : bars[i] == 255);

  // The parts meet, cover it all, and hold for a length that doesn't divide evenly.
  for (size_t n : {(size_t)8000, (size_t)12345, N}) {
    CHECK(voiceBarAt(n, 0) == 0 && voiceBarAt(n, VOICE_BARS) == n);
    for (int i = 0; i < VOICE_BARS; i++) CHECK(voiceBarAt(n, i) < voiceBarAt(n, i + 1));
  }
  CHECK(voiceLevel(pcm.data(), 0) == 0);

  char s[12];
  voiceLength(500, s, sizeof s); CHECK(!strcmp(s, "0:01"));
  voiceLength(12400, s, sizeof s); CHECK(!strcmp(s, "0:12"));
  voiceLength(30000, s, sizeof s); CHECK(!strcmp(s, "0:30"));
  voiceLength(59600, s, sizeof s); CHECK(!strcmp(s, "1:00"));

  // Tidied dictation: what may replace the words heard, and what may not.
  const char *said = "um so what's the the weather like in uh Boston tomorrow";
  CHECK(dictationKept(said, "So, what's the weather like in Boston tomorrow?"));
  CHECK(!dictationKept(said, "I can't check the weather, but you can look at a forecast online."));  // it answered
  CHECK(!dictationKept(said, "Boston weather?"));  // cut down
  CHECK(!dictationKept(said, ""));
  CHECK(!dictationKept("buy milk and eggs", "Here is the tidied text: Buy milk and eggs."));
  CHECK(dictationKept("euh je voudrais du caf\xc3\xa9 demain", "Je voudrais du caf\xc3\xa9 demain."));
  CHECK(dictationWords("one, two  don't").size() == 3);

  printf(failed ? "voicewave: %d failed\n" : "voicewave: all passed\n", failed);
  return failed ? 1 : 0;
}
