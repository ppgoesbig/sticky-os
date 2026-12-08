// Fork: measurement notes' sizes (measure.h). Plain C++, no Arduino.
#include "measure.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

enum Role { R_NONE, R_WIDTH, R_DEPTH, R_HEIGHT, R_LENGTH, R_DIAMETER, R_RADIUS };

struct Dim {
  float value;
  int start, end;  // where the number (and its unit, if any) sits in the folded text
  char unit[4];
  Role role;
  bool chained;    // joined to the one before by "x", "by" or "*"
};

struct Word {
  const char *w;
  Role role;
};

// What a word next to a number says it is.
const Word ROLES[] = {{"width", R_WIDTH},   {"wide", R_WIDTH},       {"w", R_WIDTH},        {"depth", R_DEPTH},   {"deep", R_DEPTH},
                      {"d", R_DEPTH},       {"height", R_HEIGHT},    {"high", R_HEIGHT},    {"tall", R_HEIGHT},   {"h", R_HEIGHT},
                      {"length", R_LENGTH}, {"long", R_LENGTH},      {"l", R_LENGTH},       {"diameter", R_DIAMETER}, {"diam", R_DIAMETER},
                      {"dia", R_DIAMETER},  {"across", R_DIAMETER},  {"radius", R_RADIUS}};

const char *const ROUND[] = {"cylinder", "cylindrical", "round", "circular", "tube", "pipe"};

struct Unit {
  const char *w, *as;
  float mm;
};
const Unit UNITS[] = {{"mm", "mm", 1},       {"millimeter", "mm", 1},   {"millimeters", "mm", 1},   {"millimetre", "mm", 1},
                      {"millimetres", "mm", 1}, {"cm", "cm", 10},       {"centimeter", "cm", 10},   {"centimeters", "cm", 10},
                      {"centimetre", "cm", 10}, {"centimetres", "cm", 10}, {"m", "m", 1000},        {"meter", "m", 1000},
                      {"meters", "m", 1000},  {"metre", "m", 1000},     {"metres", "m", 1000},      {"in", "in", 25.4f},
                      {"inch", "in", 25.4f},  {"inches", "in", 25.4f},  {"ft", "ft", 304.8f},       {"foot", "ft", 304.8f},
                      {"feet", "ft", 304.8f}};

float unitMm(const char *unit) {
  for (const Unit &u : UNITS)
    if (!strcmp(u.as, unit)) return u.mm;
  return 1;
}

// The words, lower case and ASCII: "×" an x, "Ø" "dia", inch and foot marks
// their words, a decimal comma a point.
void fold(const char *in, char *out, size_t n) {
  size_t o = 0;
  auto put = [&](const char *s) {
    while (*s && o + 1 < n) out[o++] = *s++;
  };
  for (const unsigned char *p = (const unsigned char *)in; *p && o + 1 < n; p++) {
    if (p[0] == 0xC3 && p[1] == 0x97) put(" x "), p++;
    else if (p[0] == 0xC3 && (p[1] == 0x98 || p[1] == 0xB8)) put(" dia "), p++;
    else if (p[0] == 0xE2 && p[1] == 0x80 && p[2] == 0xB3) put(" in "), p += 2;  // ″
    else if (p[0] == 0xE2 && p[1] == 0x80 && p[2] == 0xB2) put(" ft "), p += 2;  // ′
    else if (*p == '"') put(" in ");
    else if (*p == '\'' && o && isdigit((unsigned char)out[o - 1])) put(" ft ");
    else if (*p == ',' && o && isdigit((unsigned char)out[o - 1]) && isdigit(p[1])) out[o++] = '.';
    else if (*p >= 0x80) out[o++] = ' ';
    else out[o++] = tolower(*p);
  }
  out[o] = 0;
}

// The word starting at `at` (letters only), into `w`; how long it is.
int wordAt(const char *s, int at, char *w, int n) {
  int k = 0;
  while (isalpha((unsigned char)s[at + k])) {
    if (k + 1 < n) w[k] = s[at + k];
    k++;
  }
  w[k < n ? k : n - 1] = 0;
  return k;
}

Role roleOf(const char *w) {
  for (const Word &r : ROLES)
    if (!strcmp(r.w, w)) return r.role;
  return R_NONE;
}

const Unit *unitOf(const char *w) {
  for (const Unit &u : UNITS)
    if (!strcmp(u.w, w)) return &u;
  return nullptr;
}

int skipSpaces(const char *s, int at) {
  while (s[at] == ' ' || s[at] == '\t' || s[at] == ':' || s[at] == '=') at++;
  return at;
}

void label(float v, const char *unit, char *out, size_t n) {
  if (fabsf(v - roundf(v)) < 0.05f) snprintf(out, n, "%ld%s%s", (long)roundf(v), *unit ? " " : "", unit);
  else snprintf(out, n, "%.1f%s%s", v, *unit ? " " : "", unit);
}

}  // namespace

bool measureParse(const char *text, Measure &out) {
  out = Measure();
  if (!text) return false;
  char s[256];
  fold(text, s, sizeof s);
  int len = strlen(s);

  // The numbers, each with its unit (if one follows) and the word around it
  // that says what it is: just before ("height 30") or just after ("30 high").
  Dim dims[8];
  int nd = 0;
  bool round = false;
  Role pending = R_NONE;  // a word seen since the last number, waiting for one
  for (int i = 0; i < len;) {
    char w[16];
    if (isalpha((unsigned char)s[i])) {
      int k = wordAt(s, i, w, sizeof w);
      for (const char *r : ROUND) round = round || !strcmp(r, w);
      Role r = roleOf(w);
      if (r != R_NONE) {
        if (r == R_DIAMETER || r == R_RADIUS) round = true;
        // "30 cm high": a word right after a number (and its unit) that had none.
        if (nd && dims[nd - 1].role == R_NONE && skipSpaces(s, dims[nd - 1].end) == i) dims[nd - 1].role = r;
        else pending = r;
      }
      i += k;
      continue;
    }
    if (!isdigit((unsigned char)s[i]) && !(s[i] == '.' && isdigit((unsigned char)s[i + 1]))) {
      if (s[i] == ',' || s[i] == ';') pending = R_NONE;
      i++;
      continue;
    }
    char *after;
    float v = strtof(s + i, &after);
    int end = after - s;
    if (nd == 8 || v <= 0) {
      i = end;
      continue;
    }
    Dim &d = dims[nd];
    d.value = v, d.start = i, d.end = end, d.unit[0] = 0, d.role = pending, d.chained = false;
    pending = R_NONE;
    int u = skipSpaces(s, end);
    int k = wordAt(s, u, w, sizeof w);
    if (const Unit *unit = unitOf(w)) {
      strcpy(d.unit, unit->as);
      d.end = u + k;
    }
    // Joined to the number before by "x", "by" or "*", with nothing else between.
    if (nd) {
      int j = skipSpaces(s, dims[nd - 1].end);
      if (s[j] == '*') j = skipSpaces(s, j + 1);
      else if (s[j] == 'x' && !isalpha((unsigned char)s[j + 1])) j = skipSpaces(s, j + 1);
      else if (s[j] == 'b' && s[j + 1] == 'y' && !isalpha((unsigned char)s[j + 2])) j = skipSpaces(s, j + 2);
      else j = -1;
      d.chained = j == i;
    }
    nd++;
    i = d.end;
  }
  if (nd < 2) return false;

  // Units: a number without one takes the next one's in its chain ("80 x 30 x
  // 180 cm"), else the last one written before it.
  for (int a = nd - 1; a >= 0; a--)
    if (!dims[a].unit[0] && a + 1 < nd && dims[a + 1].chained) strcpy(dims[a].unit, dims[a + 1].unit);
  for (int a = 1; a < nd; a++)
    if (!dims[a].unit[0]) strcpy(dims[a].unit, dims[a - 1].unit);
  for (int a = nd - 2; a >= 0; a--)
    if (!dims[a].unit[0]) strcpy(dims[a].unit, dims[a + 1].unit);

  // The longest run of numbers joined by x: the sizes, when nothing names them.
  int runAt = 0, runLen = 1;
  for (int a = 0; a < nd;) {
    int b = a + 1;
    while (b < nd && dims[b].chained) b++;
    if (b - a > runLen) runAt = a, runLen = b - a;
    a = b;
  }

  int pick[3] = {-1, -1, -1};
  auto take = [&](int slot, Role r) {
    for (int a = 0; a < nd && pick[slot] < 0; a++) {
      bool used = false;
      for (int p : pick) used = used || p == a;
      if (!used && dims[a].role == r) pick[slot] = a;
    }
  };
  auto fill = [&](int slots) {  // the rest in order: the run first, then any number named nothing
    for (int slot = 0; slot < slots; slot++)
      for (int pass = 0; pass < 2 && pick[slot] < 0; pass++)
        for (int a = pass ? 0 : runAt; a < (pass ? nd : runAt + runLen) && pick[slot] < 0; a++) {
          bool used = false;
          for (int p : pick) used = used || p == a;
          if (!used && dims[a].role == R_NONE && (runLen > 1 || pass)) pick[slot] = a;
        }
  };

  if (round) {
    take(0, R_DIAMETER), take(0, R_RADIUS), take(1, R_HEIGHT), take(1, R_LENGTH), take(1, R_DEPTH);
    fill(2);
    if (pick[0] < 0 || pick[1] < 0) return false;
    out.shape = MS_CYLINDER;
  } else {
    bool hasLength = false;
    for (int a = 0; a < nd; a++) hasLength = hasLength || dims[a].role == R_LENGTH;
    if (hasLength) take(0, R_LENGTH), take(1, R_WIDTH);  // length x width x height: the width is the depth
    else take(0, R_WIDTH);
    take(1, R_DEPTH), take(2, R_HEIGHT);
    bool named = pick[0] >= 0 || pick[1] >= 0 || pick[2] >= 0;
    if (runLen >= 3 || (named && nd >= 3)) {
      fill(3);
      if (pick[0] < 0 || pick[1] < 0 || pick[2] < 0) return false;
      out.shape = MS_BOX;
    } else {
      // Two sizes: a flat thing, width and height (or width and depth).
      if (pick[2] >= 0 && pick[1] < 0) pick[1] = pick[2];
      pick[2] = -1;
      if (runLen < 2 && !named) return false;
      fill(2);
      if (pick[0] < 0 || pick[1] < 0) return false;
      out.shape = MS_RECT;
    }
  }

  int count = out.shape == MS_BOX ? 3 : 2;
  bool same = true;
  for (int i = 0; i < count; i++) {
    Dim &d = dims[pick[i]];
    float v = d.role == R_RADIUS ? d.value * 2 : d.value;
    out.size[i] = v;
    out.mm[i] = v * unitMm(d.unit);
    label(v, d.unit, out.label[i], sizeof out.label[i]);
    same = same && !strcmp(d.unit, dims[pick[0]].unit);
  }
  if (same) strcpy(out.unit, dims[pick[0]].unit);
  return true;
}

bool measureVolume(const Measure &m, char *out, size_t n) {
  if ((m.shape != MS_BOX && m.shape != MS_CYLINDER) || !m.unit[0]) return false;
  float v = m.shape == MS_BOX ? m.size[0] * m.size[1] * m.size[2] : 3.14159265f * m.size[0] * m.size[0] / 4 * m.size[1];
  float litres = 0;
  const char *u = m.unit;
  if (!strcmp(u, "mm")) litres = v / 1e6f;
  else if (!strcmp(u, "cm")) litres = v / 1e3f;
  else if (!strcmp(u, "m")) litres = v * 1e3f;
  if (!strcmp(u, "in")) {
    if (v < 1728) return snprintf(out, n, "%ld in\u00b3", (long)roundf(v)), true;
    v /= 1728, u = "ft";  // a cubic foot or more: in cubic feet
  }
  if (litres > 0) {
    if (litres >= 1000) snprintf(out, n, "%.1f m³", litres / 1000);
    else if (litres >= 10) snprintf(out, n, "%ld L", (long)roundf(litres));
    else if (litres >= 1) snprintf(out, n, "%.1f L", litres);
    else snprintf(out, n, "%ld ml", (long)roundf(litres * 1000));
    return true;
  }
  if (!strcmp(u, "ft")) {
    if (v >= 10) snprintf(out, n, "%ld ft³", (long)roundf(v));
    else snprintf(out, n, "%.1f ft³", v);
    return true;
  }
  return false;
}
