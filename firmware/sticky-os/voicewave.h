// Fork: what is kept beside a stored voice note (fork_voiceq.ino): when it was
// said, its length and its waveform. Tested on a computer: firmware/test/voicewave.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>

static const int VOICE_BARS = 48;  // loudness steps kept for each recording

// Kept beside the recording (/voiceq/000012.inf), as it is here.
struct VoiceInfo {
  uint32_t magic;             // VOICE_INFO_MAGIC
  uint32_t at;                // when it was said, unix seconds; 0: the board had no time then
  uint32_t ms;                // how long it is
  uint8_t bars[VOICE_BARS];   // 0..255, the loudest at 255
};
static const uint32_t VOICE_INFO_MAGIC = 0x31495156;  // "VQI1"

struct VoiceStored {
  int id;
  VoiceInfo info;
};

// How loud some samples are (their RMS).
static inline float voiceLevel(const int16_t *pcm, size_t n) {
  if (!n) return 0;
  float sum = 0;
  for (size_t i = 0; i < n; i++) sum += (float)pcm[i] * pcm[i];
  return sqrtf(sum / n);
}

// Levels to bars, the loudest filling the height; silence stays flat.
static inline void voiceScale(const float *levels, uint8_t *bars) {
  float top = 1;
  for (int i = 0; i < VOICE_BARS; i++) top = fmaxf(top, levels[i]);
  for (int i = 0; i < VOICE_BARS; i++) bars[i] = (uint8_t)lroundf(255 * levels[i] / top);
}

// Where bar `i` of a recording of `samples` begins (i = VOICE_BARS: its end).
static inline size_t voiceBarAt(size_t samples, int i) { return (size_t)((uint64_t)samples * i / VOICE_BARS); }

static inline void voiceBars(const int16_t *pcm, size_t samples, uint8_t *bars) {
  float levels[VOICE_BARS];
  for (int i = 0; i < VOICE_BARS; i++) {
    size_t from = voiceBarAt(samples, i);
    levels[i] = voiceLevel(pcm + from, voiceBarAt(samples, i + 1) - from);
  }
  voiceScale(levels, bars);
}

static inline void voiceLength(uint32_t ms, char *out, size_t size) {
  unsigned s = (ms + 500) / 1000;
  snprintf(out, size, "%u:%02u", s / 60, s % 60);
}
