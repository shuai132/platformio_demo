#pragma once

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

extern "C" {
bool dock_display_init();
void dock_display_write(uint16_t* pixels, int width, int height);
uint32_t dock_micros();
void dock_yield();
}

constexpr int kDockWidth = 280;
constexpr int kDockHeight = 240;
constexpr uint16_t TFT_BLACK = 0x0000;
constexpr uint16_t TFT_WHITE = 0xFFFF;
constexpr uint16_t TFT_YELLOW = 0xFFE0;

inline int min(int a, int b) { return a < b ? a : b; }
inline int max(int a, int b) { return a > b ? a : b; }
inline float constrain(float value, float low, float high) {
  return fmaxf(low, fminf(value, high));
}
inline long random(long low, long high) { return low + rand() % (high - low); }

class DockFrame {
 public:
  int width() const { return kDockWidth; }
  int height() const { return kDockHeight; }
  void* getPointer() { return pixels_; }
  void present() { dock_display_write(pixels_, width(), height()); }

  void drawPixel(int x, int y, uint16_t color) {
    if (x >= 0 && x < width() && y >= 0 && y < height()) {
      pixels_[y * width() + x] = wireColor(color);
    }
  }

  void drawFastHLine(int x, int y, int length, uint16_t color) {
    if (y < 0 || y >= height()) {
      return;
    }
    const uint16_t pixel = wireColor(color);
    for (int column = max(0, x); column < min(width(), x + length); ++column) {
      pixels_[y * width() + column] = pixel;
    }
  }

  void fillRect(int x, int y, int w, int h, uint16_t color) {
    for (int row = max(0, y); row < min(height(), y + h); ++row) {
      drawFastHLine(x, row, w, color);
    }
  }

  void drawLine(int x0, int y0, int x1, int y1, uint16_t color) {
    const int dx = abs(x1 - x0);
    const int dy = -abs(y1 - y0);
    const int stepX = x0 < x1 ? 1 : -1;
    const int stepY = y0 < y1 ? 1 : -1;
    int error = dx + dy;
    for (;;) {
      drawPixel(x0, y0, color);
      if (x0 == x1 && y0 == y1) {
        break;
      }
      const int doubledError = 2 * error;
      if (doubledError >= dy) {
        error += dy;
        x0 += stepX;
      }
      if (doubledError <= dx) {
        error += dx;
        y0 += stepY;
      }
    }
  }

  void drawWideLine(int x0, int y0, int x1, int y1, int lineWidth, uint16_t color) {
    if (abs(y1 - y0) > abs(x1 - x0)) {
      for (int offset = 0; offset < lineWidth; ++offset) {
        drawLine(x0 + offset, y0, x1 + offset, y1, color);
      }
    } else {
      for (int offset = 0; offset < lineWidth; ++offset) {
        drawLine(x0, y0 + offset, x1, y1 + offset, color);
      }
    }
  }

  void drawEllipse(int x, int y, int rx, int ry, uint16_t color) {
    for (int dy = -ry; dy <= ry; ++dy) {
      const int dx = ellipseSpan(dy, rx, ry);
      drawPixel(x - dx, y + dy, color);
      drawPixel(x + dx, y + dy, color);
    }
    for (int dx = -rx; dx <= rx; ++dx) {
      const int dy = ellipseSpan(dx, ry, rx);
      drawPixel(x + dx, y - dy, color);
      drawPixel(x + dx, y + dy, color);
    }
  }

  void fillEllipse(int x, int y, int rx, int ry, uint16_t color) {
    for (int dy = -ry; dy <= ry; ++dy) {
      const int dx = ellipseSpan(dy, rx, ry);
      drawFastHLine(x - dx, y + dy, 2 * dx + 1, color);
    }
  }

  void drawCircle(int x, int y, int r, uint16_t color) { drawEllipse(x, y, r, r, color); }
  void fillCircle(int x, int y, int r, uint16_t color) { fillEllipse(x, y, r, r, color); }

  void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t color) {
    if (y0 > y1) {
      swap(x0, x1);
      swap(y0, y1);
    }
    if (y0 > y2) {
      swap(x0, x2);
      swap(y0, y2);
    }
    if (y1 > y2) {
      swap(x1, x2);
      swap(y1, y2);
    }
    if (y0 == y2) {
      const int left = min(min(x0, x1), x2);
      drawFastHLine(left, y0, max(max(x0, x1), x2) - left + 1, color);
      return;
    }
    for (int y = y0; y <= y2; ++y) {
      const int a = x0 + (x2 - x0) * (y - y0) / (y2 - y0);
      int b = x1;
      if (y < y1) {
        b = x0 + (x1 - x0) * (y - y0) / (y1 - y0);
      } else if (y2 > y1) {
        b = x1 + (x2 - x1) * (y - y1) / (y2 - y1);
      } else if (y == y2) {
        b = x2;
      }
      drawFastHLine(min(a, b), y, abs(a - b) + 1, color);
    }
  }

 private:
  static uint16_t wireColor(uint16_t color) {
#ifdef AQUARIUM_M1S_DOCK_LINUX
    return color;
#else
    return static_cast<uint16_t>((color << 8) | (color >> 8));
#endif
  }

  static int ellipseSpan(int offset, int radius, int perpendicularRadius) {
    if (perpendicularRadius == 0) {
      return radius;
    }
    const float normalized = static_cast<float>(offset) / perpendicularRadius;
    return lroundf(radius * sqrtf(1 - normalized * normalized));
  }

  static void swap(int& a, int& b) {
    const int value = a;
    a = b;
    b = value;
  }

  alignas(64) uint16_t pixels_[kDockWidth * kDockHeight];
};
