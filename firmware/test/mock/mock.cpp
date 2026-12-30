#include <Arduino.h>
#include <Adafruit_GFX.h>
#include "fork_draw.h"
#include "eightball_draw.h"
#include "today_draw.h"
#include "voicerow.h"
#include "lock_draw.h"
#include "src/fonts/fonts.h"
#include "src/fonts/ClockDigits.h"
#include "src/fonts/CodeLetters.h"
#include <vector>
#include <string>
using namespace fdraw;
struct Shot { std::string name; GFXcanvas1 *c; };
static void save(GFXcanvas1 &c, const char *path) {
  FILE *f = fopen(path, "wb"); fprintf(f, "P4\n%d %d\n", c.width(), c.height());
  int bw = (c.width() + 7) / 8; uint8_t *b = c.getBuffer();
  for (int i = 0; i < bw * c.height(); i++) fputc(~b[i], f); fclose(f);
}
#include "scenes.inc"
