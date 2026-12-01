// Fork: the Habits app's types (habits.ino). In a header so Arduino's
// generated prototypes, which go above the .ino's code, can see them.
#pragma once
#include <Arduino.h>
#include <vector>

struct Habit {
  String name;
  std::vector<long> done;  // localDate()s, newest first
};

// Where things are: the rows, and in each the name and seven circles.
struct HabitsLayout {
  int top, rowH, nameW, circlesX, step, r;
};
