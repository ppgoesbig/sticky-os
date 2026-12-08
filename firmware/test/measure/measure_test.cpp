// Measurement notes' sizes (measure.cpp) on a computer: ./run.sh
#include <stdio.h>
#include <string.h>
#include "measure.h"

static int fails, checks;

static void expect(const char *text, MeasureShape shape, const char *a = "", const char *b = "", const char *c = "", const char *volume = "") {
  Measure m;
  bool hit = measureParse(text, m);
  checks++;
  char vol[24] = "";
  measureVolume(m, vol, sizeof vol);
  bool ok = shape == MS_NONE ? !hit
                              : hit && m.shape == shape && !strcmp(m.label[0], a) && !strcmp(m.label[1], b) && !strcmp(m.label[2], c) &&
                                    !strcmp(vol, volume);
  if (!ok)
    printf("FAIL \"%s\": got %d shape %d [%s] [%s] [%s] vol [%s]; wanted shape %d [%s] [%s] [%s] vol [%s]\n", text, hit, m.shape, m.label[0], m.label[1],
           m.label[2], vol, shape, a, b, c, volume),
        fails++;
}

int main() {
  // Boxes: width, depth, height.
  expect("Bookshelf 80 x 30 x 180 cm", MS_BOX, "80 cm", "30 cm", "180 cm", "432 L");
  expect("Bookshelf 80 x 30 x 180 cm (width x depth x height)", MS_BOX, "80 cm", "30 cm", "180 cm", "432 L");
  expect("Box 40×30×20 cm", MS_BOX, "40 cm", "30 cm", "20 cm", "24 L");
  expect("Moving box 18 by 18 by 16 inches", MS_BOX, "18 in", "18 in", "16 in", "3.0 ft\xc2\xb3");
  expect("Desk 120 cm wide, 60 deep, 75 high", MS_BOX, "120 cm", "60 cm", "75 cm", "540 L");
  expect("Fridge space: height 180, width 60, depth 65 cm", MS_BOX, "60 cm", "65 cm", "180 cm", "702 L");
  expect("W 80 D 30 H 180 cm", MS_BOX, "80 cm", "30 cm", "180 cm", "432 L");
  expect("Shed 2.5 x 2 x 2.2 m", MS_BOX, "2.5 m", "2 m", "2.2 m", "11.0 m\xc2\xb3");
  expect("Drawer 45,5 x 50 x 12 cm", MS_BOX, "45.5 cm", "50 cm", "12 cm", "27 L");
  expect("Tank length 60 width 30 height 36 cm", MS_BOX, "60 cm", "30 cm", "36 cm", "65 L");
  expect("Parcel 30 cm x 20 cm x 100 mm", MS_BOX, "30 cm", "20 cm", "100 mm");  // mixed units: no volume
  expect("2 shelves, each 80 x 30 x 2 cm", MS_BOX, "80 cm", "30 cm", "2 cm", "4.8 L");
  expect("Small tin 10 x 8 x 5 cm", MS_BOX, "10 cm", "8 cm", "5 cm", "400 ml");

  // Cylinders: diameter, height.
  expect("Vase diameter 12 cm, height 30 cm", MS_CYLINDER, "12 cm", "30 cm", "", "3.4 L");
  expect("Pot \xc3\x98 20 cm, 18 cm tall", MS_CYLINDER, "20 cm", "18 cm", "", "5.7 L");
  expect("Planter radius 15 cm, height 40 cm", MS_CYLINDER, "30 cm", "40 cm", "", "28 L");
  expect("Pipe 5 cm diameter, 2 m long", MS_CYLINDER, "5 cm", "2 m", "");  // mixed units
  expect("Round table top 120 x 4 cm", MS_CYLINDER, "120 cm", "4 cm", "", "45 L");
  expect("Water tank cylinder 50 x 120 cm", MS_CYLINDER, "50 cm", "120 cm", "", "236 L");
  expect("Jar 3\" across, 5\" high", MS_CYLINDER, "3 in", "5 in", "", "35 in\xc2\xb3");

  // Rectangles: two sizes.
  expect("Rug 160 x 230 cm", MS_RECT, "160 cm", "230 cm", "");
  expect("Window width 90 cm, height 120 cm", MS_RECT, "90 cm", "120 cm", "");
  expect("Frame 8x10 in", MS_RECT, "8 in", "10 in", "");

  // Not measurements, or not enough of one.
  expect("Buy 2 cartons of milk", MS_NONE);
  expect("Table 120 cm", MS_NONE);
  expect("Vase diameter 12 cm", MS_NONE);
  expect("Call the plumber at 3 about the 2 taps", MS_NONE);
  expect("", MS_NONE);

  printf("measure: %d checks, %d failed\n", checks, fails);
  return fails ? 1 : 0;
}
