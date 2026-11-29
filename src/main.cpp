#include <Arduino.h>
#include <TFT_eSPI.h>
#include <Wire.h>
#include <math.h>

namespace {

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
constexpr int kFloorHeight = 12;
constexpr uint32_t kFrameIntervalUs = 16667;
constexpr float kFullTurn = 6.2831853f;
constexpr uint8_t kDither[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

TFT_eSPI display;
TFT_eSprite frame(&display);
uint16_t waterPattern[TFT_WIDTH - kFloorHeight][4];
uint32_t animationStart;
uint32_t lastFrame;
bool frameReady;
bool imuReady;
bool nightMode;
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
};

Fish fish[] = {
    {26, 24, 9, 1, 31, 0.0f, 0xFEA4, 0xEB42, 24},   {80, 54, 8, -1, 26, 1.2f, 0x8F3C, 0x3477, 54}, {159, 39, 10, -1, 38, 2.4f, 0xFD53, 0xCA4C, 39},
    {209, 78, 11, 1, 30, 3.6f, 0xFF1C, 0xEC71, 78}, {58, 87, 7, 1, 24, 4.8f, 0xA77F, 0x5BDF, 87},  {141, 101, 8, -1, 22, 5.4f, 0xB7EB, 0x46CA, 101},
};

struct Food {
  float x;
  float y;
  float drift;
  float sinkSpeed;
  float biteTime;
  bool active;
};

Food pellets[18];
constexpr float kBiteDuration = 0.38f;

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
      pellet = {center + offset, static_cast<float>(random(10, 20)), offset * 0.35f, static_cast<float>(random(15, 25)), 0, true};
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

void moveFood(float seconds) {
  // The sensor's long axis is horizontal in landscape.
  const float tilt = constrain(gravity.y, -1.0f, 1.0f);
  for (Food& pellet : pellets) {
    if (pellet.active) {
      pellet.x = constrain(pellet.x + (tilt * 92 + pellet.drift) * seconds, 5.0f, frame.width() - 6.0f);
      pellet.drift *= 1 - fminf(1, seconds * 2);
      pellet.y += pellet.sinkSpeed * seconds;
      pellet.active = pellet.y < frame.height() - kFloorHeight;
    } else {
      pellet.biteTime = fmaxf(0, pellet.biteTime - seconds);
    }
  }
}

void prepareWaterPattern() {
  const int floor = frame.height() - kFloorHeight;
  for (int y = 0; y < floor; ++y) {
    // Offset RGB565 rounding across adjacent pixels to soften horizontal bands.
    for (int x = 0; x < 4; ++x) {
      const int threshold = kDither[y % 4][x];
      const uint16_t color = nightMode
                                 ? display.color565(6 + threshold / 2, 23 - 12 * y / floor + threshold / 4, 52 - 30 * y / floor + threshold / 2)
                                 : display.color565(6 + threshold / 2, 85 - 56 * y / floor + threshold / 4, 119 - 63 * y / floor + threshold / 2);
      // TFT_eSprite stores 16-bit pixels in SPI byte order.
      waterPattern[y][x] = static_cast<uint16_t>((color << 8) | (color >> 8));
    }
  }
}

void drawWater(uint32_t now) {
  const int width = frame.width();
  const int height = frame.height();
  const int floor = height - kFloorHeight;

  auto* row = static_cast<uint16_t*>(frame.getPointer());
  for (int y = 0; y < floor; ++y) {
    for (int x = 0; x < width; ++x) {
      row[x] = waterPattern[y][x % 4];
    }
    row += width;
  }

  for (int i = 0; i < 9; ++i) {
    const int radius = 1 + i % 3;
    const uint32_t rise = now / (44 + 5 * (i % 3));
    const int travel = floor + 2 * (radius + 1) + 1;
    const int y = floor + radius + 1 - static_cast<int>((rise + i * 31u) % travel);
    const int x = (17 + i * 53) % width + static_cast<int>(lroundf(2 * sinf(y * 0.12f + i)));
    frame.drawCircle(x, y, radius, nightMode ? 0x212C : 0x5DBC);
  }

  frame.fillRect(0, floor, width, height - floor, nightMode ? 0x0824 : 0x194A);
  frame.drawFastHLine(0, floor, width, nightMode ? 0x10A6 : 0x328C);
  for (int x = 6; x < width; x += 17) {
    frame.fillEllipse(x, floor + 5 + x % 4, 2 + x % 3, 1, nightMode ? 0x18A7 : 0x430E);
  }

  for (int x = 15; x < width; x += 53) {
    const int sway = static_cast<int>(3 * sinf((now % 3200) * kFullTurn / 3200 + x));
    frame.drawWideLine(x, floor, x + sway - 3, floor - 15 - x % 6, 2, nightMode ? 0x08A6 : 0x1C6D);
    frame.drawWideLine(x, floor, x + sway + 5, floor - 11, 2, nightMode ? 0x10E8 : 0x2490);
  }
}

void drawJellyfish(uint32_t now) {
  const int travel = frame.width() + 48;
  for (int i = 0; i < 3; ++i) {
    const float phase = (now % 3200) * kFullTurn / 3200 + i * 2.1f;
    const int x = static_cast<int>((now / (82 + 19 * i) + 85 * i + 44) % travel) - 24;
    const int y = 29 + i * 25 + lroundf(5 * sinf(phase));
    const int radius = 10 + i + lroundf(2 * cosf(phase));
    const uint16_t halo[] = {0x11AE, 0x29B0, 0x1A4D};
    const uint16_t bell[] = {0x4CFB, 0xA41D, 0x4DB8};
    const uint16_t rim[] = {0x9EDE, 0xD63F, 0x9FDC};

    frame.drawEllipse(x, y - 1, radius + 3, 9, halo[i]);
    frame.drawEllipse(x, y - 1, radius + 2, 8, halo[i]);
    for (int tentacle = -2; tentacle <= 2; ++tentacle) {
      int previousX = x + tentacle * 3;
      int previousY = y + 2;
      const int length = 16 - 2 * abs(tentacle);
      for (int offset = 3; offset <= length; offset += 3) {
        const int nextX = x + tentacle * 3 + lroundf(2 * sinf(phase + offset * 0.3f + tentacle));
        const int nextY = y + 2 + offset;
        frame.drawLine(previousX, previousY, nextX, nextY, offset <= 6 ? bell[i] : halo[i]);
        previousX = nextX;
        previousY = nextY;
      }
    }
    frame.fillEllipse(x, y - 1, radius, 6, bell[i]);
    frame.drawEllipse(x, y - 1, radius, 6, rim[i]);
    frame.drawFastHLine(x - radius + 2, y + 3, 2 * radius - 3, rim[i]);
    frame.drawFastHLine(x - radius / 2, y - 3, radius - 1, rim[i]);
  }
}

void swim(Fish& swimmer, float seconds) {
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

  swimmer.phase = fmodf(swimmer.phase + (target ? 10 : 4) * seconds, kFullTurn);
  if (target) {
    const float distance = sqrtf(nearestDistanceSquared);
    if (fabsf(targetDx) > 2) {
      swimmer.direction = targetDx > 0 ? 1 : -1;
    }
    if (distance <= swimmer.radius + 2) {
      target->biteTime = kBiteDuration;
      target->active = false;
    } else {
      const float step = fminf(distance, (swimmer.speed + 40) * seconds);
      swimmer.x += targetDx / distance * step;
      swimmer.y += targetDy / distance * step;
    }
  } else {
    swimmer.x += swimmer.direction * swimmer.speed * seconds;
    swimmer.y += (swimmer.depth - swimmer.y) * fminf(1, seconds * 1.8f);
  }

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

void drawFrame(uint32_t now, float seconds) {
  drawWater(now);
  if (nightMode) {
    drawJellyfish(now);
  }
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
  for (const Food& pellet : pellets) {
    if (pellet.active) {
      const int x = lroundf(pellet.x);
      const int y = lroundf(pellet.y);
      frame.fillCircle(x, y, 2, 0xFCE6);
      frame.drawPixel(x - 1, y - 1, TFT_YELLOW);
    } else if (pellet.biteTime > 0) {
      const int radius = 3 + static_cast<int>((kBiteDuration - pellet.biteTime) * 24);
      frame.drawCircle(lroundf(pellet.x), lroundf(pellet.y), radius, 0xFFE7);
    }
  }
  frame.pushSprite(0, 0);
}

}  // namespace

void setup() {
  // Keep the device powered when it runs from the battery.
  pinMode(kPowerHoldPin, OUTPUT);
  digitalWrite(kPowerHoldPin, HIGH);
  pinMode(kFeedButtonPin, INPUT);
  pinMode(kNightButtonPin, INPUT);
  Serial.begin(115200);
  imuReady = startImu();
  Serial.println(imuReady ? "Tilt sensor ready" : "Tilt sensor unavailable");

  display.init();
  display.setRotation(1);
  frameReady = frame.createSprite(display.width(), display.height()) != nullptr;
  if (frameReady) {
    prepareWaterPattern();
    animationStart = millis();
    lastShake = animationStart - kShakeCooldownMs;
    lastFrame = micros();
    drawFrame(0, 0);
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
    if (buttonJustPressed(feedButton, kFeedButtonPin, nowMs)) {
      scatterFood(1);
    }
    if (buttonJustPressed(nightButton, kNightButtonPin, nowMs)) {
      nightMode = !nightMode;
      prepareWaterPattern();
    }
    if (elapsed >= kFrameIntervalUs) {
      lastFrame = now;
      const float seconds = fminf(elapsed / 1000000.0f, 0.1f);
      updateMotion(nowMs, seconds);
      drawFrame(nowMs - animationStart, seconds);
    }
  }
  delay(1);
}
