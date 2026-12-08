// Fork: a measurement note's sizes, read from its words for the small diagram
// in Notes: "Bookshelf 80 x 30 x 180 cm" is a box, "Vase diameter 12 cm,
// height 30 cm" a cylinder, "Rug 160 x 230 cm" a rectangle.
// Plain C++ (no Arduino), so firmware/test/measure runs it on a computer.
#pragma once
#include <stddef.h>

enum MeasureShape { MS_NONE, MS_BOX, MS_CYLINDER, MS_RECT };

struct Measure {
  MeasureShape shape = MS_NONE;
  // Box: width, depth, height. Cylinder: diameter, height. Rectangle: width, height.
  float size[3] = {0, 0, 0};  // as written, in each one's own unit
  float mm[3] = {0, 0, 0};    // in millimetres, for the drawing's proportions (no unit: as written)
  char label[3][20] = {};     // as drawn beside each edge: "80 cm", "12.5 in"
  char unit[4] = "";          // the unit they share ("cm", "mm", "m", "in", "ft"); "" when mixed or none
};

// True when `text` (English or numbers alone, UTF-8) holds a box, a cylinder or
// a rectangle; `out` then says which, with its sizes.
bool measureParse(const char *text, Measure &out);

// The box's or cylinder's volume, rounded, with its unit ("432 L", "250 ml",
// "1.2 m³", "2.4 ft³"), into `out`. False: a rectangle, or units that differ or aren't known.
bool measureVolume(const Measure &m, char *out, size_t n);
