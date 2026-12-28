// Fork: a stored voice note's row in Notes: its waveform, when it was said, and
// a mark that it still needs transcribing. No state of the board's, so a
// computer can draw it too (firmware/test/mock).
#pragma once
#include "fork_draw.h"
#include "voicewave.h"

namespace fdraw {

// Bars 3 wide, 5 apart, about the middle of x, y, w, h. Too narrow for all
// of them: each drawn bar is the loudest of those it stands for.
static inline void waveform(Adafruit_GFX &g, int x, int y, int w, int h, const uint8_t *bars) {
  int n = (w + 2) / 5;
  if (n > VOICE_BARS) n = VOICE_BARS;
  for (int i = 0; i < n; i++) {
    int top = 0;
    for (int b = i * VOICE_BARS / n; b < (i + 1) * VOICE_BARS / n; b++) top = bars[b] > top ? bars[b] : top;
    int tall = top * h / 255;
    if (tall < 3) tall = 3;
    g.fillRect(x + i * 5, y + (h - tall) / 2, 3, tall, INK);
  }
}

// The voice banner: black, where the status bar goes, so the page under it can
// still be read. Listening: `title`, `hint` when it fits, and `dots` of
// `total` left on the right, the rest shrunk to a point. Thinking: dots -1.
// Its microphone is the caller's (micGlyph), at cx 26.
static const int VOICE_BANNER_H = 44;
static inline void voiceBanner(Adafruit_GFX &g, int W, const char *title, const char *hint, int dots, int total, const GFXfont *bold,
                               const GFXfont *plain, const GFXfont *small) {
  const int pitch = 14, r = 4, cy = 21;
  g.fillRect(0, 0, W, VOICE_BANNER_H, INK);
  textAt(g, 48, 29, bold, title, PAPER);
  int x = 48 + textWidth(g, bold, title) + 16, right = W - 16;
  if (dots >= 0) {
    for (int i = 0; i < total; i++) g.fillCircle(right - r - (total - 1 - i) * pitch, cy, i < dots ? r : 1, PAPER);
    right -= 2 * r + (total - 1) * pitch + 12;
  }
  const GFXfont *f = textWidth(g, plain, hint) <= right - x ? plain : small;
  if (textWidth(g, f, hint) <= right - x) textAt(g, x, f == plain ? 29 : 27, f, hint, PAPER);
}

struct VoiceRowLook {
  const char *when, *length, *state;  // "Sun 27 Dec, 3:42 PM", "0:12", "To transcribe"
  bool sending;                       // on its way now: a filled pill
};

// The row right of its mark, from x 76 to `right`, its top at y (46 tall).
// Wide: waveform, when, length, and the state in a pill. Narrow (portrait):
// waveform and length, then when over the state.
static inline void voiceRow(Adafruit_GFX &g, int y, int right, const VoiceInfo &info, const VoiceRowLook &v, const GFXfont *plain,
                            const GFXfont *small, const GFXfont *smallBold) {
  const int x = 76;
  if (right - x > 560) {
    int waveW = 40 * 5 - 2, pillW = textWidth(g, smallBold, v.state) + 24;
    waveform(g, x, y + 6, waveW, 32, info.bars);
    textAt(g, x + waveW + 18, y + 31, plain, v.when);
    int px = right - pillW;
    if (v.sending) g.fillRoundRect(px, y + 8, pillW, 30, 15, INK);
    else g.drawRoundRect(px, y + 8, pillW, 30, 15, INK), g.drawRoundRect(px + 1, y + 9, pillW - 2, 28, 14, INK);
    textMid(g, px + pillW / 2, y + 29, smallBold, v.state, v.sending ? PAPER : INK);
    textAt(g, px - 14 - textWidth(g, plain, v.length), y + 31, plain, v.length);
  } else {
    int wordsW = textWidth(g, small, v.when), stateW = textWidth(g, smallBold, v.state);
    int lengthW = textWidth(g, small, v.length), wx = right - (wordsW > stateW ? wordsW : stateW);
    waveform(g, x, y + 7, wx - 12 - lengthW - 10 - x, 30, info.bars);
    textAt(g, wx - 12 - lengthW, y + 28, small, v.length);
    textAt(g, wx, y + 19, small, v.when);
    textAt(g, wx, y + 39, smallBold, v.state);
  }
}

}  // namespace fdraw
