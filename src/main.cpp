#ifdef AQUARIUM_M1S_DOCK
#include "dock_frame.h"
#else
#include <Arduino.h>
#include <TFT_eSPI.h>
#endif
#include <math.h>

#ifdef AQUARIUM_M5STICK_PLUS2
#include <Wire.h>
#endif

namespace {

#ifdef AQUARIUM_M5STICK_PLUS2
constexpr int kPowerHoldPin = 4;
constexpr int kFeedButtonPin = 37;
constexpr int kNightButtonPin = 39;
constexpr uint32_t kButtonDebounceMs = 25;
constexpr uint32_t kShakeCooldownMs = 700;
constexpr int kImuSdaPin = 21;
constexpr int kImuSclPin = 22;
constexpr uint8_t kImuAddress = 0x68;
constexpr uint8_t kImuWhoAmI = 0x75;
constexpr uint8_t kImuPower = 0x6B;
constexpr uint8_t kImuAccelConfig = 0x1C;
constexpr uint8_t kImuAccelX = 0x3B;
constexpr uint32_t kFrameIntervalUs = 16667;
constexpr int kDisplayRotation = 1;
#else
constexpr uint32_t kFrameIntervalUs = 33333;
constexpr int kDisplayRotation = 0;
#endif

#ifdef AQUARIUM_M1S_DOCK
constexpr int kFrameHeight = kDockHeight;
#else
constexpr int kFrameHeight = kDisplayRotation % 2 == 0 ? TFT_HEIGHT : TFT_WIDTH;
#endif
constexpr int kFloorHeight = 12;
constexpr int kVisitorMargin = 87;
constexpr float kVisitorSpeed = 26;
constexpr int kRayDepth = 92;
constexpr float kFullTurn = 6.2831853f;
constexpr uint8_t kDither[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

#ifdef AQUARIUM_M1S_DOCK
DockFrame frame;
#else
TFT_eSPI display;
TFT_eSprite frame(&display);
#endif
uint16_t waterPattern[kFrameHeight - kFloorHeight][4];
uint16_t lightPattern[kRayDepth][4];
uint32_t animationStart;
uint32_t lastFrame;
#ifndef AQUARIUM_M1S_DOCK
bool frameReady;
#endif
bool nightMode;

#ifdef AQUARIUM_M5STICK_PLUS2
bool imuReady;
bool gravityReady;
bool shakeArmed = true;
uint32_t lastShake;
struct Acceleration {
  float x;
  float y;
  float z;
};
Acceleration gravity;

struct Button {
  bool raw;
  bool pressed;
  uint32_t changedAt;
};
Button feedButton;
Button nightButton;
#endif

int scaleDepth(int depth) {
  constexpr int kOriginalWaterHeight = 135 - kFloorHeight;
  return depth * (kFrameHeight - kFloorHeight) / kOriginalWaterHeight;
}

struct Fish {
  float x;
  int depth;
  int radius;
  int direction;
  float speed;
  float phase;
  uint16_t body;
  uint16_t fin;
  float y;
  bool avoiding;
  float biteCooldown;
};

Fish fish[] = {
    {26, 24, 9, 1, 31, 0.0f, 0xFEA4, 0xEB42, 24, false, 0},    {80, 54, 8, -1, 26, 1.2f, 0x8F3C, 0x3477, 54, false, 0},
    {159, 39, 10, -1, 38, 2.4f, 0xFD53, 0xCA4C, 39, false, 0}, {209, 78, 11, 1, 30, 3.6f, 0xFF1C, 0xEC71, 78, false, 0},
    {58, 87, 7, 1, 24, 4.8f, 0xA77F, 0x5BDF, 87, false, 0},    {141, 101, 8, -1, 22, 5.4f, 0xB7EB, 0x46CA, 101, false, 0},
};

struct Visitor {
  float x;
  float phase;
  float wait;
  int depth;
  int direction;
  bool active;
};
Visitor visitor{0, 0, 8, 62, 1, false};

struct Food {
  float x;
  float y;
  float drift;
  float sinkSpeed;
  float age;
  float biteTime;
  bool active;
};

Food pellets[18];
constexpr float kFoodFloatTime = 1.8f;
constexpr float kBiteDuration = 0.62f;
constexpr float kBiteCooldown = 1.1f;

#ifdef AQUARIUM_M5STICK_PLUS2
bool readImu(uint8_t reg, uint8_t count) {
  Wire.beginTransmission(kImuAddress);
  Wire.write(reg);
  return Wire.endTransmission(false) == 0 && Wire.requestFrom(kImuAddress, count) == count;
}

bool writeImu(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(kImuAddress);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool startImu() {
  if (!Wire.begin(kImuSdaPin, kImuSclPin, 400000)) {
    return false;
  }
  Wire.setTimeOut(5);
  if (!readImu(kImuWhoAmI, 1) || Wire.read() != 0x19 || !writeImu(kImuPower, 0x01)) {
    return false;
  }
  delay(10);
  return writeImu(kImuAccelConfig, 0x00);  // ±2 g, 16384 counts per g
}

bool buttonJustPressed(Button& button, int pin, uint32_t now) {
  const bool pressed = digitalRead(pin) == LOW;
  if (pressed != button.raw) {
    button.raw = pressed;
    button.changedAt = now;
  }
  if (pressed == button.pressed || now - button.changedAt < kButtonDebounceMs) {
    return false;
  }
  button.pressed = pressed;
  return pressed;
}

void scatterFood(int count) {
  const float center = random(75, frame.width() - 75);
  int dropped = 0;
  for (Food& pellet : pellets) {
    if (!pellet.active && pellet.biteTime <= 0) {
      const float offset = count == 1 ? 0 : (2.0f * dropped / (count - 1) - 1) * 60 + random(-8, 9);
      pellet = {center + offset, static_cast<float>(random(10, 18)), offset * 0.35f, static_cast<float>(random(13, 20)), 0, 0, true};
      if (++dropped == count) {
        return;
      }
    }
  }
}

float readAccelAxis() {
  const int high = Wire.read();
  const int low = Wire.read();
  return static_cast<int16_t>((high << 8) | low) / 16384.0f;
}

void updateMotion(uint32_t now, float seconds) {
  if (!imuReady || !readImu(kImuAccelX, 6)) {
    return;
  }
  const Acceleration sample{readAccelAxis(), readAccelAxis(), readAccelAxis()};
  if (!gravityReady) {
    gravity = sample;
    gravityReady = true;
  }
  const Acceleration motion{sample.x - gravity.x, sample.y - gravity.y, sample.z - gravity.z};
  const float strength = motion.x * motion.x + motion.y * motion.y + motion.z * motion.z;
  const float smoothing = fminf(1, seconds * 8);
  gravity.x += motion.x * smoothing;
  gravity.y += motion.y * smoothing;
  gravity.z += motion.z * smoothing;

  // Smooth changes in gravity steer the pellets. Quick changes register as a shake.
  if (strength < 0.35f * 0.35f) {
    shakeArmed = true;
  } else if (shakeArmed && strength > 0.9f * 0.9f && now - lastShake >= kShakeCooldownMs) {
    scatterFood(7);
    shakeArmed = false;
    lastShake = now;
  }
}
#endif

void moveFood(float seconds) {
#ifdef AQUARIUM_M5STICK_PLUS2
  // The sensor's long axis is horizontal in landscape.
  const float tilt = constrain(gravity.y, -1.0f, 1.0f);
#else
  constexpr float tilt = 0;
#endif
  for (Food& pellet : pellets) {
    if (pellet.active) {
      pellet.age += seconds;
      pellet.x = constrain(pellet.x + (tilt * 92 + pellet.drift) * seconds, 5.0f, frame.width() - 6.0f);
      pellet.drift *= 1 - fminf(1, seconds * 2);
      pellet.y += pellet.sinkSpeed * seconds;
      pellet.active = pellet.y < frame.height() - kFloorHeight;
    } else {
      pellet.biteTime = fmaxf(0, pellet.biteTime - seconds);
    }
  }
}

uint16_t spriteColor(int red, int green, int blue) {
  // Framebuffers store RGB565 pixels in SPI byte order.
  const uint16_t color = ((red & 0xF8) << 8) | ((green & 0xFC) << 3) | (blue >> 3);
  return static_cast<uint16_t>((color << 8) | (color >> 8));
}

void prepareWaterPattern() {
  const int floor = frame.height() - kFloorHeight;
  for (int y = 0; y < floor; ++y) {
    const int green = nightMode ? 23 - 12 * y / floor : 92 - 67 * y / floor;
    const int blue = nightMode ? 52 - 30 * y / floor : 132 - 72 * y / floor;
    // Offset RGB565 rounding across adjacent pixels to soften horizontal bands.
    for (int x = 0; x < 4; ++x) {
      const int threshold = kDither[y % 4][x];
      const int red = 6 + threshold / 2;
      waterPattern[y][x] = spriteColor(red, green + threshold / 4, blue + threshold / 2);
      if (y < kRayDepth) {
        const int fade = kRayDepth - y;
        lightPattern[y][x] =
            spriteColor(red + (nightMode ? 7 : 16) * fade / kRayDepth, green + threshold / 4 + (nightMode ? 12 : 30) * fade / kRayDepth,
                        blue + threshold / 2 + (nightMode ? 23 : 26) * fade / kRayDepth);
      }
    }
  }
}

void drawWaterLight(uint32_t now, uint16_t* pixels) {
  const int width = frame.width();
  const float phase = (now % 9400) * kFullTurn / 9400;
  const int sway = lroundf(9 * sinf(phase));
  for (int y = 0; y < kRayDepth; ++y) {
    auto* row = pixels + y * width;
    for (int ray = 0; ray < 3; ++ray) {
      const int center = 24 + ray * 68 + sway + y * (ray + 2) / 7;
      const int halfWidth = 7 + y / (11 + 2 * ray);
      for (int x = max(0, center - halfWidth); x < min(width, center + halfWidth); ++x) {
        const int edge = halfWidth - abs(x - center);
        if (edge * 4 > kDither[y % 4][x % 4]) {
          row[x] = lightPattern[y][x % 4];
        }
      }
    }
  }

  for (int i = 0; i < 8; ++i) {
    const int x = static_cast<int>((i * 41 + now / (33 + 5 * i)) % (width + 36)) - 30;
    const int y = 4 + i % 3 * 4 + lroundf(2 * sinf(phase + i));
    const int length = 15 + i % 4 * 5;
    frame.drawFastHLine(x, y, length, nightMode ? 0x29B0 : 0x4CF7);
    frame.drawFastHLine(x + length / 3, y - 1, length / 3, nightMode ? 0x3A33 : 0x7E1B);
  }

  for (int i = 0; i < 17; ++i) {
    const int x = (19 + i * 43 + now / (115 + i * 5)) % width;
    const int y = 14 + (i * 23) % 97 + lroundf(3 * sinf(phase + i));
    const bool glint = (now / 370 + i * 3) % 11 == 0;
    const uint16_t color = glint ? (nightMode ? 0x438F : 0x7DBB) : (nightMode ? 0x214B : 0x2C12);
    frame.drawPixel(x, y, color);
    if (glint) {
      frame.drawPixel(x + 1, y, color);
    }
  }
}

void drawSeabed(uint32_t now, int width, int floor) {
  const uint16_t ridge = nightMode ? 0x1129 : 0x1A93;
  const uint16_t sand = nightMode ? 0x0825 : 0x194B;
  const uint16_t stone = nightMode ? 0x18C9 : 0x328F;
  frame.drawFastHLine(0, floor, width, sand);
  for (int x = 3; x < width; x += 48) {
    const int bump = x % 4;
    frame.fillEllipse(x, floor + 1, 29, 8 + bump, ridge);
    frame.fillEllipse(x + 16, floor + 2, 19, 6, ridge);
  }
  frame.fillRect(0, floor + 1, width, kFloorHeight - 1, sand);
  for (int x = 8; x < width; x += 19) {
    const int y = floor + 4 + x % 5;
    frame.fillEllipse(x, y, 2 + x % 4, 1 + x % 2, stone);
    frame.drawPixel(x - 1, y - 1, ridge);
  }

  const float phase = (now % 3200) * kFullTurn / 3200;
  for (int x = 15; x < width; x += 46) {
    const int sway = lroundf(4 * sinf(phase + x));
    const int tipY = floor - 17 - x % 6;
    const uint16_t stalk = nightMode ? 0x10E8 : 0x2490;
    const uint16_t leaf = nightMode ? 0x192C : 0x2D13;
    frame.drawWideLine(x, floor + 1, x + sway, tipY, 2, stalk);
    frame.drawWideLine(x - 2, floor, x + sway - 5, tipY + 4, 2, stalk);
    frame.fillTriangle(x + sway - 2, tipY + 7, x + sway - 9, tipY + 2, x + sway - 3, tipY + 11, leaf);
    frame.fillTriangle(x + sway + 1, tipY + 4, x + sway + 8, tipY + 1, x + sway + 2, tipY + 9, leaf);
  }
}

void drawWater(uint32_t now) {
  const int width = frame.width();
  const int height = frame.height();
  const int floor = height - kFloorHeight;

  auto* pixels = static_cast<uint16_t*>(frame.getPointer());
  auto* row = pixels;
  for (int y = 0; y < floor; ++y) {
    for (int x = 0; x < width; ++x) {
      row[x] = waterPattern[y][x % 4];
    }
    row += width;
  }
  drawWaterLight(now, pixels);

  for (int i = 0; i < 9; ++i) {
    const int radius = 1 + i % 3;
    const uint32_t rise = now / (44 + 5 * (i % 3));
    const int travel = floor + 2 * (radius + 1) + 1;
    const int y = floor + radius + 1 - static_cast<int>((rise + i * 31u) % travel);
    const int x = (17 + i * 53) % width + static_cast<int>(lroundf(2 * sinf(y * 0.12f + i)));
    frame.drawCircle(x, y, radius, nightMode ? 0x212C : 0x5DBC);
  }

  drawSeabed(now, width, floor);
}

void drawJellyfish(uint32_t now) {
  struct Palette {
    uint16_t halo;
    uint16_t bell;
    uint16_t rim;
  };
  constexpr int count = 3;
  constexpr Palette daytime[count] = {{0x33F7, 0x6DDB, 0xA6BE}, {0x4B77, 0x9CDB, 0xC61F}, {0x3495, 0x65D8, 0xA71B}};
  constexpr Palette nighttime[count] = {{0x11AE, 0x4CFB, 0x9EDE}, {0x29B0, 0xA41D, 0xD63F}, {0x1A4D, 0x4DB8, 0x9FDC}};
  constexpr int margin = 24;
  const int travel = frame.width() + 2 * margin;
  for (int i = 0; i < count; ++i) {
    const float phase = (now % 3200) * kFullTurn / 3200 + i * 2.1f;
    // Even spacing keeps the offscreen segment from hiding the whole group.
    const int x = static_cast<int>((now / 92 + i * travel / count + 44) % travel) - margin;
    const int y = scaleDepth(29 + i * 25) + lroundf(5 * sinf(phase));
    const int radius = 10 + i + lroundf(2 * cosf(phase));
    const Palette& color = nightMode ? nighttime[i] : daytime[i];

    frame.drawEllipse(x, y - 1, radius + 3, 9, color.halo);
    frame.drawEllipse(x, y - 1, radius + 2, 8, color.halo);
    for (int tentacle = -2; tentacle <= 2; ++tentacle) {
      int previousX = x + tentacle * 3;
      int previousY = y + 2;
      const int length = 16 - 2 * abs(tentacle);
      for (int offset = 3; offset <= length; offset += 3) {
        const int nextX = x + tentacle * 3 + lroundf(2 * sinf(phase + offset * 0.3f + tentacle));
        const int nextY = y + 2 + offset;
        frame.drawLine(previousX, previousY, nextX, nextY, offset <= 6 ? color.bell : color.halo);
        previousX = nextX;
        previousY = nextY;
      }
    }
    frame.fillEllipse(x, y - 1, radius, 6, color.bell);
    frame.drawEllipse(x, y - 1, radius, 6, color.rim);
    frame.drawFastHLine(x - radius + 2, y + 3, 2 * radius - 3, color.rim);
    frame.drawFastHLine(x - radius / 2, y - 3, radius - 1, color.rim);
  }
}

void moveVisitor(float seconds) {
  const int width = frame.width();
  if (!visitor.active) {
    visitor.wait -= seconds;
    if (visitor.wait <= 0) {
      const int direction = random(0, 2) == 0 ? -1 : 1;
      const int start = direction > 0 ? -kVisitorMargin : width + kVisitorMargin;
      visitor = {static_cast<float>(start), 0, 0, scaleDepth(random(53, 71)), direction, true};
    }
    return;
  }

  visitor.x += visitor.direction * kVisitorSpeed * seconds;
  visitor.phase = fmodf(visitor.phase + 2.7f * seconds, kFullTurn);
  if (visitor.x < -kVisitorMargin || visitor.x > width + kVisitorMargin) {
    visitor.active = false;
    visitor.wait = random(19, 33);
  }
}

void drawVisitor() {
  const int x = lroundf(visitor.x);
  const int y = visitor.depth + lroundf(4 * sinf(visitor.phase));
  const int front = visitor.direction;
  const int tail = x - front * (53 + lroundf(3 * sinf(2 * visitor.phase)));
  const uint16_t shadow = nightMode ? 0x0886 : 0x1B0F;
  const uint16_t body = nightMode ? 0x118A : 0x2C14;
  const uint16_t highlight = nightMode ? 0x1A2D : 0x4DD8;
  const uint16_t glint = nightMode ? 0x3B52 : 0x9EBC;

  for (int i = 0; i < 4; ++i) {
    const int wakeX = x - front * (58 + i * 8);
    const int wakeY = y - i * 3 + lroundf(3 * sinf(visitor.phase + i));
    frame.drawCircle(wakeX, wakeY, 1 + i / 2, highlight);
  }
  frame.fillTriangle(x - front * 17, y, tail, y - 15, tail + front * 9, y + 1, shadow);
  frame.fillTriangle(x - front * 17, y, tail + front * 9, y + 1, tail, y + 15, shadow);
  frame.fillTriangle(x - front * 17, y - 5, x - front * 9, y - 24, x + front * 10, y - 6, shadow);
  frame.fillTriangle(x - front * 11, y + 8, x - front * 14, y + 20, x + front * 9, y + 8, shadow);
  frame.fillEllipse(x, y, 29, 15, shadow);
  frame.fillEllipse(x + front * 2, y - 2, 26, 12, body);
  frame.drawFastHLine(x - 11, y - 8, 25, highlight);
  frame.fillTriangle(x + front * 1, y + 1, x + front * 8, y + 2, x - front * 10, y + 11, shadow);
  const int eye = x + front * 17;
  frame.fillCircle(eye, y - 3, 3, highlight);
  frame.fillCircle(eye + front, y - 3, 2, shadow);
  frame.drawPixel(eye + front, y - 4, glint);
}

bool avoidVisitor(Fish& swimmer, float seconds) {
  const float dx = swimmer.x - visitor.x;
  if (!visitor.active || fabsf(dx) > 91) {
    swimmer.avoiding = false;
  }
  if (!swimmer.avoiding && visitor.active && visitor.x >= -28 && visitor.x <= frame.width() + 28 && fabsf(dx) < 70 &&
      fabsf(swimmer.y - visitor.depth) < 34) {
    swimmer.avoiding = true;
    swimmer.direction = dx < 0 ? -1 : 1;
  }
  if (!swimmer.avoiding) {
    return false;
  }

  const int clearance = 29 + swimmer.depth % 10;
  const float safeDepth = swimmer.depth < visitor.depth ? visitor.depth - clearance : visitor.depth + clearance;
  swimmer.x += swimmer.direction * (swimmer.speed + 24) * seconds;
  swimmer.y += (safeDepth - swimmer.y) * fminf(1, seconds * 3.5f);
  return true;
}

bool chaseFood(Fish& swimmer, float seconds) {
  if (swimmer.biteCooldown > 0) {
    return false;
  }
  const int width = frame.width();
  Food* target = nullptr;
  float nearestDistanceSquared = INFINITY;
  float targetDx = 0;
  float targetDy = 0;
  for (Food& pellet : pellets) {
    if (!pellet.active) {
      continue;
    }
    float dx = pellet.x - swimmer.x;
    if (dx > width / 2) {
      dx -= width;
    } else if (dx < -width / 2) {
      dx += width;
    }
    const float dy = pellet.y - swimmer.y;
    const float distanceSquared = dx * dx + dy * dy;
    if (distanceSquared < nearestDistanceSquared) {
      nearestDistanceSquared = distanceSquared;
      target = &pellet;
      targetDx = dx;
      targetDy = dy;
    }
  }

  if (!target) {
    return false;
  }

  const float distance = sqrtf(nearestDistanceSquared);
  if (fabsf(targetDx) > 2) {
    swimmer.direction = targetDx > 0 ? 1 : -1;
  }
  if (distance <= swimmer.radius + 3) {
    if (target->age >= kFoodFloatTime) {
      target->biteTime = kBiteDuration;
      target->active = false;
      swimmer.biteCooldown = kBiteCooldown;
    }
  } else {
    const float step = fminf(distance - swimmer.radius - 2, (swimmer.speed + 20) * seconds);
    swimmer.x += targetDx / distance * step;
    swimmer.y += targetDy / distance * step;
  }
  return true;
}

void swim(Fish& swimmer, float seconds) {
  swimmer.biteCooldown = fmaxf(0, swimmer.biteCooldown - seconds);
  const bool alert = avoidVisitor(swimmer, seconds) || chaseFood(swimmer, seconds);
  swimmer.phase = fmodf(swimmer.phase + (alert ? 9 : 4) * seconds, kFullTurn);
  if (!alert) {
    swimmer.x += swimmer.direction * swimmer.speed * seconds;
    swimmer.y += (swimmer.depth - swimmer.y) * fminf(1, seconds * 1.8f);
  }

  const int width = frame.width();
  if (swimmer.x < 0 || swimmer.x >= width) {
    swimmer.x = fmodf(swimmer.x, width);
    if (swimmer.x < 0) {
      swimmer.x += width;
    }
  }
}

void drawFish(const Fish& swimmer, int x) {
  const int y = static_cast<int>(lroundf(swimmer.y + 4 * sinf(swimmer.phase)));
  const int r = swimmer.radius;
  const int front = swimmer.direction;
  const int tail = x - front * (2 * r + static_cast<int>(2 * sinf(3 * swimmer.phase)));
  const uint16_t fin = nightMode ? 0x0002 : swimmer.fin;

  frame.fillTriangle(x - front * (r - 3), y, tail, y - r / 2, tail, y + r / 2, fin);
  frame.fillTriangle(x - front * 4, y, x - front * 3, y - r + 1, x + front * 3, y, fin);
  frame.fillEllipse(x, y, r, r * 3 / 5, fin);
  if (!nightMode) {
    const int eye = x + front * r / 2;
    frame.fillEllipse(x + front, y - 1, r - 1, r * 3 / 5 - 1, swimmer.body);
    frame.fillTriangle(x - front * 3, y, x + front, y, x - front * 4, y + r / 3, fin);
    frame.fillCircle(eye, y - 1, 2, TFT_WHITE);
    frame.drawPixel(eye + front, y - 1, TFT_BLACK);
  }
}

void drawFood() {
  for (const Food& pellet : pellets) {
    const int x = lroundf(pellet.x);
    const int y = lroundf(pellet.y);
    if (pellet.active) {
      if (pellet.age < 0.55f) {
        const int ripple = 3 + static_cast<int>(pellet.age * 17);
        frame.drawEllipse(x, y - 5, ripple, 2 + ripple / 4, nightMode ? 0x5B73 : 0x8E7C);
      }
      frame.fillCircle(x, y, 3, nightMode ? 0xAAE3 : 0xCB84);
      frame.fillCircle(x, y, 2, 0xFCE6);
      frame.drawPixel(x - 1, y - 1, TFT_YELLOW);
    } else if (pellet.biteTime > 0) {
      const float progress = 1 - pellet.biteTime / kBiteDuration;
      const int radius = 3 + static_cast<int>(progress * 15);
      const uint16_t color = progress < 0.4f ? 0xFFE7 : 0xA563;
      frame.drawCircle(x, y, radius, color);
      for (int spark = 0; spark < 5; ++spark) {
        const float angle = spark * kFullTurn / 5 + progress;
        const int distance = radius + 3;
        const int sparkleX = x + lroundf(distance * cosf(angle));
        const int sparkleY = y + lroundf(distance * sinf(angle) - progress * 4);
        if (progress < 0.38f) {
          frame.drawFastHLine(sparkleX - 1, sparkleY, 3, color);
        } else {
          frame.drawPixel(sparkleX, sparkleY, color);
        }
      }
    }
  }
}

void drawFrame(uint32_t now, float seconds) {
  drawWater(now);
  moveVisitor(seconds);
  if (visitor.active) {
    drawVisitor();
  }
  drawJellyfish(now);
  moveFood(seconds);
  for (Fish& swimmer : fish) {
    swim(swimmer, seconds);
    const int x = static_cast<int>(lroundf(swimmer.x));
    const int reach = 2 * swimmer.radius + 2;
    drawFish(swimmer, x);
    if (x < reach) {
      drawFish(swimmer, x + frame.width());
    } else if (x + reach >= frame.width()) {
      drawFish(swimmer, x - frame.width());
    }
  }
  drawFood();
#ifdef AQUARIUM_M1S_DOCK
  frame.present();
#else
  frame.pushSprite(0, 0);
#endif
}

void startAnimation(uint32_t startMs, uint32_t startUs) {
  for (Fish& swimmer : fish) {
    swimmer.depth = scaleDepth(swimmer.depth);
    swimmer.y = swimmer.depth;
  }
  prepareWaterPattern();
  animationStart = startMs;
#ifdef AQUARIUM_M5STICK_PLUS2
  lastShake = animationStart - kShakeCooldownMs;
#endif
  lastFrame = startUs;
  drawFrame(0, 0);
}

}  // namespace

#ifdef AQUARIUM_M1S_DOCK
extern "C" void aquarium_start() {
  if (!dock_display_init()) {
    puts("LCD initialization failed");
    return;
  }
  const uint32_t startUs = dock_micros();
  startAnimation(0, startUs);
  puts("Aquarium ready");
  uint64_t animationUs = 0;
  while (true) {
    const uint32_t now = dock_micros();
    const uint32_t elapsed = now - lastFrame;
    if (elapsed >= kFrameIntervalUs) {
      lastFrame = now;
      animationUs += elapsed;
      drawFrame(animationUs / 1000, fminf(elapsed / 1000000.0f, 0.1f));
    }
    dock_yield();
  }
}
#else
void setup() {
#ifdef AQUARIUM_M5STICK_PLUS2
  // Keep the device powered when it runs from the battery.
  pinMode(kPowerHoldPin, OUTPUT);
  digitalWrite(kPowerHoldPin, HIGH);
  pinMode(kFeedButtonPin, INPUT);
  pinMode(kNightButtonPin, INPUT);
#endif
  Serial.begin(115200);
#ifdef AQUARIUM_M5STICK_PLUS2
  imuReady = startImu();
  Serial.println(imuReady ? "Tilt sensor ready" : "Tilt sensor unavailable");
#endif

  display.init();
  display.setRotation(kDisplayRotation);
  frameReady = frame.createSprite(display.width(), display.height()) != nullptr;
  if (frameReady) {
    startAnimation(millis(), micros());
    Serial.println("Aquarium ready");
  } else {
    Serial.println("Frame buffer unavailable");
    display.fillScreen(TFT_BLACK);
    display.setTextDatum(MC_DATUM);
    display.drawString("Frame buffer unavailable", display.width() / 2, display.height() / 2);
  }
}

void loop() {
  const uint32_t now = micros();
  const uint32_t elapsed = now - lastFrame;
  if (frameReady) {
    const uint32_t nowMs = millis();
#ifdef AQUARIUM_M5STICK_PLUS2
    if (buttonJustPressed(feedButton, kFeedButtonPin, nowMs)) {
      scatterFood(1);
    }
    if (buttonJustPressed(nightButton, kNightButtonPin, nowMs)) {
      nightMode = !nightMode;
      prepareWaterPattern();
    }
#endif
    if (elapsed >= kFrameIntervalUs) {
      lastFrame = now;
      const float seconds = fminf(elapsed / 1000000.0f, 0.1f);
#ifdef AQUARIUM_M5STICK_PLUS2
      updateMotion(nowMs, seconds);
#endif
      drawFrame(nowMs - animationStart, seconds);
    }
  }
  delay(1);
}
#endif
