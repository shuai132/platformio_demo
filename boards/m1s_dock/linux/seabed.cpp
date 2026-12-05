#include "dock_frame.h"

#include <array>

namespace {

constexpr int kWidth = kDockWidth;
constexpr int kHeight = kDockHeight;

struct Rgb {
  int red;
  int green;
  int blue;
};

constexpr uint16_t rgb565(Rgb color) {
  return (color.red >> 3) << 11 | (color.green >> 2) << 5 | (color.blue >> 3);
}

Rgb mix(Rgb from, Rgb to, int weight) {
  return {
      (from.red * (256 - weight) + to.red * weight) >> 8,
      (from.green * (256 - weight) + to.green * weight) >> 8,
      (from.blue * (256 - weight) + to.blue * weight) >> 8,
  };
}

using WaterRow = std::array<uint16_t, 4>;
using WaterPalette = std::array<std::array<WaterRow, 2>, kHeight>;

WaterPalette waterColors() {
  constexpr int threshold[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  WaterPalette colors{};
  constexpr Rgb surface{7, 83, 116}, middle{3, 44, 73}, depth{2, 19, 36};
  constexpr int midpoint = kHeight * 55 / 100;
  for (int y = 0; y < kHeight; ++y) {
    const Rgb water = y < midpoint ? mix(surface, middle, y * 256 / midpoint)
                                   : mix(middle, depth, (y - midpoint) * 256 / (kHeight - midpoint));
    const Rgb shades[] = {water, mix(water, {136, 237, 255}, 8)};
    for (int kind = 0; kind < 2; ++kind) {
      for (int x = 0; x < 4; ++x) {
        const int bias = threshold[y % 4][x] * 255;
        const int red = (shades[kind].red * 31 * 16 + bias) / (255 * 16);
        const int green = (shades[kind].green * 63 * 16 + bias) / (255 * 16);
        const int blue = (shades[kind].blue * 31 * 16 + bias) / (255 * 16);
        colors[y][kind][x] = (red << 11) | (green << 5) | blue;
      }
    }
  }
  return colors;
}

void blendSpan(DockFrame& frame, int x, int y, int length, Rgb color, int alpha) {
  if (y < 0 || y >= kHeight) {
    return;
  }
  auto* pixels = static_cast<uint16_t*>(frame.getPointer()) + y * kWidth;
  for (int column = max(0, x); column < min(kWidth, x + length); ++column) {
    const uint16_t pixel = pixels[column];
    const int red = ((pixel >> 11) & 31) * 255 / 31;
    const int green = ((pixel >> 5) & 63) * 255 / 63;
    const int blue = (pixel & 31) * 255 / 31;
    pixels[column] = rgb565(mix({red, green, blue}, color, alpha));
  }
}

void drawWater(DockFrame& frame, float time) {
  static const auto gradient = waterColors();
  auto* pixels = static_cast<uint16_t*>(frame.getPointer());
  for (int y = 0; y < kHeight; ++y) {
    for (int x = 0; x < kWidth; ++x) {
      pixels[y * kWidth + x] = gradient[y][0][x % 4];
    }
  }
  for (int i = 0; i < 5; ++i) {
    const float origin = (i * 0.25f + 0.05f) * kWidth + sinf(time * 0.15f + i) * 24;
    for (int y = 0; y < kHeight; ++y) {
      const float down = float(y) / kHeight;
      const int x = lroundf(origin + down * kWidth * 0.15f);
      const int width = lroundf(kWidth * (0.05f + 0.12f * down));
      for (int column = max(0, x); column < min(kWidth, x + width); ++column) {
        pixels[y * kWidth + column] = gradient[y][1][column % 4];
      }
    }
  }
}

void drawFloor(DockFrame& frame, float time) {
  constexpr uint16_t seaFloor = rgb565({21, 59, 72});
  constexpr uint16_t plants[] = {rgb565({37, 139, 128}), rgb565({54, 189, 160}), rgb565({38, 114, 126})};
  constexpr uint16_t rocks[] = {rgb565({71, 98, 106}), rgb565({52, 81, 93}), rgb565({106, 114, 115})};
  for (int x = 0; x < kWidth; ++x) {
    const int top = kHeight * 9 / 10 + lroundf(sinf(x * 0.018f) * 5);
    for (int y = top; y < kHeight; ++y) {
      frame.drawPixel(x, y, seaFloor);
    }
  }

  for (int i = 0; i < 26; ++i) {
    const int x = i * (kWidth - 1) / 25;
    const int base = lroundf(kHeight * (0.93f + 0.025f * sinf(i * 4.0f)));
    const int length = 20 + i * 37 % 67;
    const float bend = sinf(time * 1.1f + i) * 12;
    const float tip = sinf(time + i) * 10;
    int previousX = x;
    int previousY = base;
    for (int segment = 1; segment <= 8; ++segment) {
      const float t = segment / 8.0f;
      const float start = 1 - t;
      const int nextX = x + lroundf(-24 * start * start * t + 3 * start * t * t * bend + t * t * t * tip);
      const int nextY = base - lroundf(length * t * (1.2f - 0.2f * t));
      frame.drawWideLine(previousX, previousY, nextX, nextY, 2 + i % 3, plants[i % 3]);
      previousX = nextX;
      previousY = nextY;
    }
  }
  for (int i = 0; i < 17; ++i) {
    frame.fillEllipse(i * (kWidth - 1) / 16, lroundf(kHeight * 0.95f + sinf(i * 8.0f) * 9),
                      8 + i % 5 * 2, 4 + i % 4 * 2, rocks[i % 3]);
  }
}

void drawJellyfish(DockFrame& frame, float time) {
  constexpr Rgb colors[] = {{169, 151, 255}, {255, 155, 219}, {117, 238, 233}};
  for (int i = 0; i < 3; ++i) {
    const float x = kWidth * (0.18f + i * 0.32f + sinf(time * 0.18f + i) * 0.04f);
    const float y = kHeight * (0.25f + i % 2 * 0.15f) + sinf(time * 0.6f + i) * 14;
    const float radius = kHeight * (0.045f + i * 0.008f);
    const float halfWidth = radius * (1 + sinf(time * 2 + i) * 0.08f);
    for (int strand = 0; strand < 6; ++strand) {
      const float root = x + (strand - 2.5f) * radius * 0.26f;
      for (int dy = 1; dy < lroundf(radius * 2.2f); ++dy) {
        const float wave = sinf(time * 1.5f + dy / (radius * 0.18f) * 0.35f + strand);
        blendSpan(frame, lroundf(root + wave * radius * 0.20f), lroundf(y) + dy, 1, colors[i], 140);
      }
    }
    const int domeHeight = lroundf(radius * 0.75f);
    for (int dy = -domeHeight; dy <= 0; ++dy) {
      const float ratio = float(dy) / domeHeight;
      const int span = lroundf(halfWidth * sqrtf(1 - ratio * ratio));
      blendSpan(frame, lroundf(x) - span, lroundf(y) + dy, 2 * span + 1, colors[i], 125);
    }
    for (int dy = 1; dy <= lroundf(radius * 0.18f); ++dy) {
      const int span = lroundf(halfWidth * (1 - dy / (radius * 0.24f)));
      blendSpan(frame, lroundf(x) - span, lroundf(y) + dy, 2 * span + 1, colors[i], 110);
    }
    blendSpan(frame, lroundf(x - radius * 0.4f), lroundf(y - radius * 0.4f), 4, {255, 255, 255}, 140);
  }
}

struct Fish {
  float x;
  int depth;
  int size;
  float speed;
};

std::array<Fish, 12> makeFish() {
  std::array<Fish, 12> fish{};
  for (unsigned i = 0; i < fish.size(); ++i) {
    fish[i] = {float(random(0, kWidth)), int(random(kHeight / 5, kHeight * 3 / 4)),
               int(random(6, 15)), (i % 2 ? 1.0f : -1.0f) * random(7, 15)};
  }
  return fish;
}

void drawFish(DockFrame& frame, float time, float elapsed) {
  constexpr uint16_t colors[] = {rgb565({255, 183, 71}), rgb565({255, 112, 149}),
                                 rgb565({76, 219, 237}), rgb565({176, 153, 255})};
  static auto fish = makeFish();
  for (unsigned i = 0; i < fish.size(); ++i) {
    auto& current = fish[i];
    const int size = current.size;
    current.x += current.speed * elapsed;
    if (current.x > kWidth + 2 * size) {
      current.x = -2 * size;
    } else if (current.x < -2 * size) {
      current.x = kWidth + 2 * size;
    }

    const int x = lroundf(current.x);
    const int y = current.depth + lroundf(sinf(time * 2 + i) * 3);
    const int direction = current.speed > 0 ? 1 : -1;
    const uint16_t color = colors[i % 4];
    const int tail = x - direction * (size + size / 4 + lroundf(sinf(time * 7 + i) * 2));
    frame.fillTriangle(x - direction * (size / 2), y, tail, y - size / 3, tail, y + size / 3, color);
    frame.fillEllipse(x, y, 4 * size / 5, 2 * size / 5, color);
    blendSpan(frame, x - size / 3, y + 1, size / 2, {255, 255, 255}, 70);
    frame.fillCircle(x + direction * (size / 2), y - 1, 2, TFT_WHITE);
    frame.drawPixel(x + direction * (size / 2), y - 1, rgb565({5, 43, 61}));
  }
}

void drawBubbles(DockFrame& frame, float time) {
  constexpr uint16_t bubble = rgb565({66, 122, 146});
  for (int i = 0; i < 16; ++i) {
    const int x = (i * 33) % kWidth + lroundf(sinf(time + i) * 5);
    const int y = kHeight - 1 - int(fmodf(time * (12 + i % 5 * 3) + i * 47, kHeight));
    frame.drawCircle(x, y, 2 + i % 3, bubble);
  }
}

}  // namespace

void drawSeabed(DockFrame& frame, float time, float elapsed) {
  drawWater(frame, time);
  drawFloor(frame, time);
  drawJellyfish(frame, time);
  drawFish(frame, time, elapsed);
  drawBubbles(frame, time);
}
