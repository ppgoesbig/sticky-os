// Fork: the app icons, all drawn to one set of rules (home, Settings; test/mock and a computer too).
//
// - One line weight: 4 px on home upright, in proportion elsewhere (line()), with round ends.
//   Weight beyond that is a solid shape, never a thicker or thinner line.
// - One size: a 56-unit square, 0, 0 its middle. Round shapes and squares fill it to the same
//   optical size (a circle 52 across, a square 48, a wide or tall one 54 by 42).
// - Whole pixels: a line is as wide wherever it falls, and left mirrors right.
//
// Each shape is tested at the pixels' middles inside its own box: no buffers.
#pragma once
#include <Adafruit_GFX.h>
#include <math.h>
#include <stdio.h>

namespace appicons {

enum Icon { CLOCK, SUN, PARTLY, CLOUD, FOG, RAIN, SNOW, THUNDER, CALENDAR, TODAY, NOTES, ASK, HABITS, TIMER, PHOTOS, BOOKS,
            TRANSIT, HOUSE, QUOTE, RECIPES, GAMES, GAUGE, SETTINGS, ABOUT };

// What the live ones show.
struct Live {
  int day = 1;               // CALENDAR
  float part = 0.25f;        // TIMER: how much of the dial is left; GAUGE: how far round the needle is
  int hour = 10, minute = 10;  // CLOCK
  const GFXfont *big = nullptr, *mid = nullptr, *small = nullptr;  // the day's digits: on home upright, home in landscape, a list
};

class Pen {
 public:
  Pen(Adafruit_GFX &g, int cx, int cy, int s, uint16_t ink, uint16_t paper)
      : g(g), k(s / 56.0f), w(line(s)), ink(ink), paper(paper) {
    // An even line has its middle between two pixels, an odd one on one: put 0 there.
    ox = cx - (w % 2 ? 0 : 0.5f), oy = cy - (w % 2 ? 0 : 0.5f);
  }
  static int line(int s) { return s < 24 ? 1 : (int)lroundf(s * 4 / 66.0f); }

  Adafruit_GFX &g;
  const float k;
  const int w;  // the line, px
  const uint16_t ink, paper;
  float ox, oy;

  float X(float u) const { return ox + lroundf(u * k); }
  float Y(float v) const { return oy + lroundf(v * k); }

  template <class In> void fill(float x0, float y0, float x1, float y1, uint16_t c, In in) {
    for (int y = floorf(y0); y <= ceilf(y1); y++) {
      int from = 0;
      bool on = false;
      for (int x = floorf(x0); x <= ceilf(x1) + 1; x++) {
        bool now = x <= ceilf(x1) && in((float)x, (float)y);
        if (now && !on) from = x;
        if (!now && on) g.drawFastHLine(from, y, x - from, c);
        on = now;
      }
    }
  }

  // ---- in px, the middles already snapped
  void discPx(float x, float y, float r, uint16_t c) {
    if (r <= 0) return;
    fill(x - r, y - r, x + r, y + r, c, [=](float a, float b) { return (a - x) * (a - x) + (b - y) * (b - y) <= r * r; });
  }
  void linePx(float x0, float y0, float x1, float y1, float width, uint16_t c) {
    float r = width / 2, dx = x1 - x0, dy = y1 - y0, len = dx * dx + dy * dy;
    fill(fminf(x0, x1) - r, fminf(y0, y1) - r, fmaxf(x0, x1) + r, fmaxf(y0, y1) + r, c, [=](float a, float b) {
      float t = len > 0 ? ((a - x0) * dx + (b - y0) * dy) / len : 0;
      t = t < 0 ? 0 : t > 1 ? 1 : t;
      float ex = a - x0 - t * dx, ey = b - y0 - t * dy;
      return ex * ex + ey * ey <= r * r;
    });
  }
  // The box whose edge line's middle runs x0..x1, y0..y1, grown by `grow` px.
  void boxPx(float x0, float y0, float x1, float y1, float r, float grow, uint16_t c) {
    x0 -= grow, y0 -= grow, x1 += grow, y1 += grow;
    r = fmaxf(0, r + grow);
    fill(x0, y0, x1, y1, c, [=](float a, float b) {
      if (a < x0 || a > x1 || b < y0 || b > y1) return false;
      float ex = fmaxf(fmaxf(x0 + r - a, a - x1 + r), 0), ey = fmaxf(fmaxf(y0 + r - b, b - y1 + r), 0);
      return ex * ex + ey * ey <= r * r;
    });
  }

  // ---- in units
  void line(float u0, float v0, float u1, float v1) { linePx(X(u0), Y(v0), X(u1), Y(v1), w, ink); }
  void dot(float u, float v, float r) { discPx(X(u), Y(v), r * k, ink); }
  void ring(float u, float v, float r) {  // r: to the line's middle
    float x = X(u), y = Y(v), out = lroundf(r * k) + w / 2.0f, in = out - w;
    fill(x - out, y - out, x + out, y + out, ink, [=](float a, float b) {
      float d = (a - x) * (a - x) + (b - y) * (b - y);
      return d <= out * out && d > in * in;
    });
  }
  // Part of a ring, clockwise from a0 to a1 (degrees, 0 at the top), with round ends.
  void arc(float u, float v, float r, float a0, float a1) {
    float x = X(u), y = Y(v), rr = r * k, out = rr + w / 2.0f, in = rr - w / 2.0f;
    float mid = (a0 + a1) / 2 * (float)M_PI / 180, half = (a1 - a0) / 2 * (float)M_PI / 180;
    float mx = sinf(mid), my = -cosf(mid), c = cosf(half);
    fill(x - out, y - out, x + out, y + out, ink, [=](float a, float b) {
      float dx = a - x, dy = b - y, d = dx * dx + dy * dy;
      return d <= out * out && d > in * in && dx * mx + dy * my >= c * sqrtf(d);
    });
    for (float a : {a0, a1}) discPx(x + sinf(a * (float)M_PI / 180) * rr, y - cosf(a * (float)M_PI / 180) * rr, w / 2.0f, ink);
  }
  void box(float u0, float v0, float u1, float v1, float r, bool solid = false) {
    boxPx(X(u0), Y(v0), X(u1), Y(v1), r * k, w / 2.0f, ink);
    if (!solid) boxPx(X(u0), Y(v0), X(u1), Y(v1), r * k, -w / 2.0f, paper);
  }
  void triangle(float x0, float y0, float x1, float y1, float x2, float y2) {  // px
    auto side = [](float ax, float ay, float bx, float by, float a, float b) { return (bx - ax) * (b - ay) - (by - ay) * (a - ax); };
    fill(fminf(x0, fminf(x1, x2)), fminf(y0, fminf(y1, y2)), fmaxf(x0, fmaxf(x1, x2)), fmaxf(y0, fmaxf(y1, y2)), ink, [=](float a, float b) {
      float p = side(x0, y0, x1, y1, a, b), q = side(x1, y1, x2, y2, a, b), r = side(x2, y2, x0, y0, a, b);
      return (p >= 0 && q >= 0 && r >= 0) || (p <= 0 && q <= 0 && r <= 0);
    });
  }
  void star(float u, float v, float r) {  // four points, its sides curving in
    float x = X(u), y = Y(v), rr = r * k;
    fill(x - rr, y - rr, x + rr, y + rr, ink, [=](float a, float b) {
      return powf(fmaxf(fabsf(a - x), 0.5f) / rr, 0.58f) + powf(fmaxf(fabsf(b - y), 0.5f) / rr, 0.58f) <= 1;  // no hair at the tips
    });
  }
};

// A cloud, its middle at u, v, `z` times full size; what's behind it stops a line short of it.
static void cloud(Pen &p, float u, float v, float z, bool gap = false) {
  float half = p.w / 2.0f;
  auto part = [&](float grow, uint16_t c) {
    float base = p.Y(v + 15 * z);
    struct { float u, v, r; } D[] = {{-14, 0, 12}, {2, -5, 17}, {17, 2, 10}};
    for (auto &d : D) {
      // The outer two stand on the flat foot.
      float r = d.r * z * p.k, y = d.r == 17 ? p.Y(v + d.v * z) : base - r;
      p.discPx(p.X(u + d.u * z), y, r + grow, c);
    }
    p.boxPx(p.X(u - 14 * z), p.Y(v), p.X(u + 17 * z), base, 0, grow, c);
  };
  if (gap) part(half + p.w, p.paper);
  part(half, p.ink);
  part(-half, p.paper);
}

static void sun(Pen &p, float u, float v, float r, float ray0, float ray1, int from = 0, int to = 7) {
  p.ring(u, v, r);
  for (int i = from; i <= to; i++) {
    float a = i * (float)M_PI / 4, s = sinf(a), c = -cosf(a);
    p.line(u + s * ray0, v + c * ray0, u + s * ray1, v + c * ray1);
  }
}

// The day, its ink in the middle of the pixels x0..x1 and its digits' height in the middle of y0..y1,
// so that no day sits higher, lower or to one side: a "1" is narrow, and its space isn't even.
static void day(Pen &p, int n, const GFXfont *f, int x0, int x1, int y0, int y1) {
  char s[4];
  snprintf(s, sizeof s, "%d", n);
  int at = 0, left = 999, right = -999;
  for (char *c = s; *c; c++) {
    const GFXglyph &l = f->glyph[*c - f->first];
    if (at + l.xOffset < left) left = at + l.xOffset;
    if (at + l.xOffset + l.width > right) right = at + l.xOffset + l.width;
    at += l.xAdvance;
  }
  int tall = f->glyph['1' - f->first].height;
  p.g.setFont(f);
  p.g.setTextColor(p.ink);
  p.g.setCursor((x0 + x1 + 1 - (right - left)) / 2 - left, (y0 + y1 + 1 + tall) / 2);
  p.g.print(s);
}

static void draw(Adafruit_GFX &g, Icon icon, int cx, int cy, int s, const Live &live, uint16_t ink, uint16_t paper) {
  Pen p(g, cx, cy, s, ink, paper);
  const float half = p.w / 2.0f;
  switch (icon) {
    case CLOCK: {
      p.ring(0, 0, 24);
      float m = live.minute * (float)M_PI / 30, h = (live.hour % 12 + live.minute / 60.0f) * (float)M_PI / 6;
      p.line(0, 0, sinf(h) * 10, -cosf(h) * 10);
      p.line(0, 0, sinf(m) * 15, -cosf(m) * 15);
      break;
    }
    case SUN: sun(p, 0, 0, 11, 19, 25); break;
    case PARTLY:
      sun(p, -9, -9, 9, 16, 19, 6, 9);
      cloud(p, 3, 9, 0.82f, true);
      break;
    case CLOUD: cloud(p, 0, 3, 0.98f); break;
    case FOG:
      cloud(p, 0, -6, 0.85f);
      p.line(-20, 16, 12, 16), p.line(-12, 24, 20, 24);
      break;
    case RAIN:
      cloud(p, 0, -6, 0.85f);
      for (int i = -1; i <= 1; i++) p.line(i * 12 + 2, 16, i * 12 - 2, 24);
      break;
    case SNOW:
      cloud(p, 0, -6, 0.85f);
      for (int i = -1; i <= 1; i++) p.dot(i * 12, i ? 16 : 23, 2.6f);
      break;
    case THUNDER:
      cloud(p, 0, -6, 0.85f);
      p.line(3, 11, -4, 18), p.line(-4, 18, 4, 18), p.line(4, 18, -3, 25);
      break;
    case CALENDAR: {
      float x0 = p.X(-23), x1 = p.X(23), y0 = p.Y(-20), y1 = p.Y(25), band = p.Y(-9);
      p.box(-23, -20, 23, 25, 6);
      // The band: the page's own top, solid.
      p.fill(x0 - half, y0 - half, x1 + half, band, ink, [&](float a, float b) {
        float r = 6 * p.k + half, ex = fmaxf(fmaxf(x0 - half + r - a, a - x1 - half + r), 0), ey = fmaxf(y0 - half + r - b, 0);
        return a >= x0 - half && a <= x1 + half && b >= y0 - half && b <= band && ex * ex + ey * ey <= r * r;
      });
      p.line(-11, -25, -11, -20), p.line(11, -25, 11, -20);
      day(p, live.day, s >= 62 ? live.big : s >= 44 ? live.mid : live.small, ceilf(x0 + half), floorf(x1 - half), floorf(band) + 1, floorf(y1 - half));
      break;
    }
    case TODAY:
      p.box(-25, -23, 5, -12, 5.5f);
      p.box(-15, -5.5f, 15, 5.5f, 5.5f, true);
      p.box(-5, 12, 25, 23, 5.5f);
      break;
    case NOTES:
      p.box(-20, -25, 20, 25, 6);
      p.line(-12, -12, -9, -9), p.line(-9, -9, -5, -14);
      for (int i = 0; i < 3; i++) {
        float v = -12 + i * 12;
        if (i) p.dot(-9, v, 2.6f);
        p.line(2, v, 11, v);
      }
      break;
    case ASK:
      p.star(-4, 4, 25);
      p.star(18, -18, 11);
      break;
    case HABITS:
      p.ring(0, -7, 18);
      p.line(-8, -7, -2, -1), p.line(-2, -1, 8, -12);
      for (int i = -2; i <= 2; i++) p.dot(i * 10, 24, 2.6f);
      break;
    case TIMER: {
      p.ring(0, 4, 21);
      p.line(-5, -26, 5, -26), p.line(0, -26, 0, -18);
      p.line(17.5f, -16, 20, -18.5f);
      // What's left, solid, a line's width inside the rim.
      float x = p.X(0), y = p.Y(4), r = lroundf(21 * p.k) - half - p.w, part = live.part < 0 ? 0 : live.part;
      p.fill(x - r, y - r, x + r, y + r, ink, [=](float a, float b) {
        float dx = a - x, dy = b - y;
        if (dx * dx + dy * dy > r * r) return false;
        float at = atan2f(dx, -dy) / (2 * (float)M_PI);
        return (at < 0 ? at + 1 : at) <= part;
      });
      break;
    }
    case PHOTOS: {
      p.box(-25, -20, 25, 20, 6);
      p.dot(11, -8, 4.5f);
      float foot = p.Y(20) - half + 0.5f;
      p.triangle(p.X(-22), foot, p.X(-8), p.Y(-7), p.X(8), foot);
      p.triangle(p.X(-2), foot, p.X(10), p.Y(4), p.X(22), foot);
      break;
    }
    case BOOKS:
      p.line(0, -14, 0, 21);
      for (int m = -1; m <= 1; m += 2) {
        p.line(0, -14, m * 25, -20), p.line(m * 25, -20, m * 25, 15), p.line(m * 25, 15, 0, 21);
        p.line(m * 8.5f, -5, m * 16.5f, -7), p.line(m * 8.5f, 5, m * 16.5f, 3);
      }
      break;
    case TRANSIT:
      p.box(-18, -25, 18, 15, 9);
      p.box(-9, -15, 9, -5, 1, true);
      p.dot(-9, 6, 2.6f), p.dot(9, 6, 2.6f);
      p.line(-10, 16, -16, 25), p.line(10, 16, 16, 25);
      break;
    case HOUSE:
      p.line(0, -25, -23, -5), p.line(0, -25, 23, -5);
      p.line(-23, -5, -23, 24), p.line(23, -5, 23, 24), p.line(-23, 24, 23, 24);
      p.dot(0, 15, 2.6f);
      p.arc(0, 15, 9, -45, 45), p.arc(0, 15, 17, -45, 45);
      break;
    case QUOTE: {
      p.box(-25, -22, 25, 13, 8);
      p.linePx(p.X(-11), p.Y(13), p.X(-3), p.Y(13), p.w + 1, paper);  // the tail opens out of the foot
      p.line(-13, 13, -13, 24), p.line(-13, 24, -1, 13);
      for (int i = 0; i < 2; i++) {
        float u = i ? 8 : -9;
        p.dot(u, 1, 5.4f);
        p.arc(u + 6, 1, 11.4f - half / p.k, -90, -30);
      }
      break;
    }
    case RECIPES: {
      auto part = [&](float grow, uint16_t c) {
        p.discPx(p.X(-13), p.Y(-9), 11 * p.k + grow, c), p.discPx(p.X(13), p.Y(-9), 11 * p.k + grow, c);
        p.discPx(p.X(0), p.Y(-13), 12 * p.k + grow, c);
        p.boxPx(p.X(-15), p.Y(-9), p.X(15), p.Y(24), 2 * p.k, grow, c);
      };
      part(half, ink), part(-half, paper);
      p.line(-15, 14, 15, 14);
      break;
    }
    case GAMES:  // four pieces
      p.box(-23, -23, -6, -6, 3, true);
      p.ring(14.5f, -14.5f, 8.5f);
      p.line(-23, 6, -6, 23), p.line(-6, 6, -23, 23);
      p.box(6, 6, 23, 23, 3);
      break;
    case GAUGE: {
      p.arc(0, 4, 24, -120, 120);
      float a = (-120 + 240 * live.part) * (float)M_PI / 180;
      p.line(0, 4, sinf(a) * 14, 4 - cosf(a) * 14);
      p.dot(0, 4, 4.6f);
      break;
    }
    case SETTINGS:
      for (int i = 0; i < 8; i++) {
        float a = i * (float)M_PI / 4;
        p.linePx(p.X(0) + sinf(a) * 18 * p.k, p.Y(0) - cosf(a) * 18 * p.k, p.X(0) + sinf(a) * 22.5f * p.k, p.Y(0) - cosf(a) * 22.5f * p.k, 2 * p.w, ink);
      }
      p.discPx(p.X(0), p.Y(0), 17 * p.k, paper);
      p.ring(0, 0, 17);
      p.ring(0, 0, 6.5f);
      break;
    case ABOUT:
      p.ring(0, 0, 24);
      p.dot(0, -11, 2.8f);
      p.line(0, -1, 0, 12);
      break;
  }
}

}  // namespace appicons
