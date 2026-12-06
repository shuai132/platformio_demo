#include "scene.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace {

int wave(int tick, int period) {
  const int phase = tick % period;
  return std::min(phase, period - phase);
}

struct Canvas {
  uint16_t* pixels;

  void span(int y, int left, int right, uint16_t color) {
    if (y < 0 || y >= frameHeight) return;
    left = std::max(left, 0);
    right = std::min(right, frameWidth);
    if (left < right) std::fill_n(pixels + y * frameWidth + left, right - left, color);
  }

  void dot(int x, int y, uint16_t color) {
    if (unsigned(x) < frameWidth && unsigned(y) < frameHeight) pixels[y * frameWidth + x] = color;
  }

  void line(int x, int y, int x1, int y1, uint16_t color) {
    const int dx = std::abs(x1 - x), dy = -std::abs(y1 - y);
    const int sx = x < x1 ? 1 : -1, sy = y < y1 ? 1 : -1;
    int error = dx + dy;
    for (;;) {
      dot(x, y, color);
      if (x == x1 && y == y1) break;
      const int twice = error * 2;
      if (twice >= dy) {
        error += dy;
        x += sx;
      }
      if (twice <= dx) {
        error += dx;
        y += sy;
      }
    }
  }

  void oval(int x, int y, int rx, int ry, uint16_t color) {
    for (int dy = -ry; dy <= ry; ++dy) {
      const int dx = int(std::sqrt(float(rx * rx * (ry * ry - dy * dy))) / ry);
      span(y + dy, x - dx, x + dx + 1, color);
    }
  }

  void box(int x, int y, int width, int height, uint16_t color) {
    for (int row = 0; row < height; ++row) span(y + row, x, x + width, color);
  }

  void triangle(int ax, int ay, int bx, int by, int cx, int cy, uint16_t color) {
    const int x[] = {ax, bx, cx};
    const int y[] = {ay, by, cy};
    const int top = std::max(0, std::min({ay, by, cy}));
    const int bottom = std::min(frameHeight, std::max({ay, by, cy}));
    for (int row = top; row < bottom; ++row) {
      int left = frameWidth, right = 0;
      for (unsigned i = 0; i < 3; ++i) {
        const unsigned j = (i + 1) % 3;
        if (row < std::min(y[i], y[j]) || row >= std::max(y[i], y[j])) continue;
        const int hit = x[i] + int(std::ceil(float((x[j] - x[i]) * (row - y[i])) / (y[j] - y[i])));
        left = std::min(left, hit);
        right = std::max(right, hit);
      }
      span(row, left, right, color);
    }
  }
};

void fish(Canvas& c, int kind, int x, int y, int side, int tick) {
  constexpr uint16_t body[] = {0xfa32, 0xfe8c, 0x2b4e, 0x736e, 0x2c39};
  constexpr uint16_t trim[] = {0xfd66, 0xfd28, 0x3276, 0xf63e, 0xff66};
  const int rx = 9 + (kind * 3) % 8, ry = 4 + kind % 4;
  const int wag = wave(tick + kind * 7, 28) / 4 - 2;
  const int back = x - side * (rx + 7);
  c.triangle(x - side * (rx - 2), y, back, y - 5 + wag, back, y + 6 + wag, trim[kind]);
  if (kind == 3) {
    c.triangle(x - 6, y, x + 2, y - 13, x + 8, y + 2, trim[kind]);
    c.triangle(x - 6, y, x + 2, y + 13, x + 8, y - 2, body[kind]);
  }
  c.oval(x, y, rx, ry, body[kind]);
  if (kind == 0) {
    c.line(x - side * 3, y - 4, x - side * 4, y + 4, 0xff9e);
    c.line(x + side, y - 3, x, y + 4, 0xff9e);
  } else if (kind == 1) {
    for (int i = -2; i <= 2; ++i) {
      c.line(x + i * 3, y - 4 - std::abs(i) % 2, x + i * 3, y - 7 + std::abs(i), trim[kind]);
      c.dot(x + i * 3, y - 2, trim[kind]);
    }
  } else if (kind == 2) {
    const int lamp = x + side * (rx + 2);
    c.line(x + side * 2, y - 4, x + side * 6, y - 13, trim[kind]);
    c.line(x + side * 6, y - 13, lamp, y - 10, trim[kind]);
    c.oval(lamp, y - 10, 2 + wave(tick, 108) / 22, 2, 0x9be0 + wave(tick, 108) * 16);
    c.line(x + side * 5, y + 2, x + side * 11, y + 2, 0x0861);
    c.dot(x + side * 8, y + 2, 0xff9e);
  } else if (kind == 4) {
    c.line(x - side * (rx - 2), y + 2, x + side * 3, y + 3, 0x442c);
  }
  c.oval(x + side * (rx - 4), y - 2, 2, 2, 0x0883);
  c.dot(x + side * (rx - 4), y - 3, 0xffff);
}

void jelly(Canvas& c, int x, int y, int tick) {
  for (int i = -2; i <= 2; ++i) {
    const int sx = x + i * 4;
    const int sway = wave(tick + (i + 2) * 17, 76) / 8 - 2;
    c.line(sx, y, sx + sway, y + 11, 0xa39d);
    c.line(sx + sway, y + 11, sx - 2 + sway, y + 20, 0x74de);
  }
  c.oval(x, y, 13, 6, 0x927c);
  c.oval(x, y - 3, 11, 4, 0xcc9e);
  c.oval(x - 4, y - 4, 3, 1, 0xd73f);
}

void reef(Canvas& c, int tick) {
  for (int plant = 0; plant < 8; ++plant) {
    const int x = 9 + plant * 31;
    const int height = 16 + (plant * 17) % 27;
    const int sway = wave(tick + plant * 13, 92) / 7 - 3;
    const uint16_t color = plant % 2 ? 0x254b : 0x33f2;
    c.line(x, 134, x + sway, 134 - height, color);
    for (int i = 1; i <= 3; ++i) {
      const int y = 134 - height * i / 4;
      const int side = i % 2 ? 1 : -1;
      const int root = x + int(std::floor(sway * i / 4.0f));
      c.triangle(root, y, root + side * (13 - i), y - 7, root + side, y - 4, color);
    }
  }
}

void characters(Canvas& c, int tick) {
  const int x = 103 + wave(tick, 212) / 6;
  c.triangle(x - 12, 125, x, 100, x + 13, 125, 0xfb35);
  c.oval(x, 123, 9, 7, 0xfb35);
  c.line(x - 15, 114, x - 5, 120, 0xfb35);
  c.line(x + 5, 120, x + 14, 113, 0xfb35);
  c.box(x - 8, 125, 16, 5, 0x55a9);
  c.oval(x - 3, 113, 2, 3, 0xffff);
  c.oval(x + 3, 113, 2, 3, 0xffff);
  c.dot(x - 3, 114, 0x0861);
  c.dot(x + 3, 114, 0x0861);

  const int sx = 149 + wave(tick + 44, 240) / 6;
  c.box(sx - 11, 104, 22, 19, 0xff0b);
  c.box(sx - 11, 122, 22, 3, 0xffff);
  c.box(sx - 10, 125, 20, 4, 0x9214);
  c.line(sx - 6, 129, sx - 7, 133, 0xfe66);
  c.line(sx + 6, 129, sx + 7, 133, 0xfe66);
  c.oval(sx - 4, 111, 3, 4, 0xffff);
  c.oval(sx + 4, 111, 3, 4, 0xffff);
  c.dot(sx - 3, 112, 0x13bb);
  c.dot(sx + 5, 112, 0x13bb);
  c.line(sx - 3, 118, sx + 5, 117, 0x9aa0);
}

}  // namespace

void drawNativeScene(uint16_t* pixels, int tick) {
  std::fill_n(pixels, framePixels, uint16_t{0});
  Canvas c{pixels};
  for (int i = 0; i < 13; ++i) {
    const int x = 9 + (i * 47) % 219 + wave(tick + i * 15, 84) / 8;
    const int y = 139 - (tick / (6 + i % 3) + i * 53) % 151;
    const int radius = 2 + i % 5;
    for (int dy = -radius; dy <= radius; ++dy) {
      const int dx = int(std::sqrt(float(radius * radius - dy * dy)));
      c.dot(x - dx, y + dy, 0x24b4);
      c.dot(x + dx, y + dy, 0x6fff);
    }
  }
  for (int i = 0; i < 10; ++i) {
    const int move = (tick * (18 + i % 4 * 5) / 60 + i * 41) % (frameWidth + 70);
    const bool left = i % 3 == 1;
    const int x = left ? frameWidth + 28 - move : move - 28;
    const int y = 14 + i * 8 + wave(tick + i * 31, 140) / 8;
    fish(c, i % 5, x, y, left ? -1 : 1, tick);
  }
  jelly(c, 131 + wave(tick, 318) / 5, 38 + wave(tick + 25, 90) / 6, tick);
  characters(c, tick);
  reef(c, tick);
}
