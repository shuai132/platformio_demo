#include <Arduino.h>
#include <TFT_eSPI.h>
#include <math.h>

namespace {

constexpr int kPowerHoldPin = 4;
constexpr int kOffscreenMargin = 32;
constexpr uint32_t kFrameIntervalMs = 33;
constexpr float kFullTurn = 6.2831853f;

TFT_eSPI display;
TFT_eSprite frame(&display);
uint32_t lastFrame;
uint32_t animationTime;
bool frameReady;

struct Fish {
  float x;
  int depth;
  int radius;
  int direction;
  float speed;
  float phase;
  uint16_t body;
  uint16_t fin;
};

Fish fish[] = {
    {26, 24, 9, 1, 31, 0.0f, 0xFEA4, 0xEB42},   {80, 54, 8, -1, 26, 1.2f, 0x8F3C, 0x3477}, {159, 39, 10, -1, 38, 2.4f, 0xFD53, 0xCA4C},
    {209, 78, 11, 1, 30, 3.6f, 0xFF1C, 0xEC71}, {58, 87, 7, 1, 24, 4.8f, 0xA77F, 0x5BDF},  {141, 101, 8, -1, 22, 5.4f, 0xB7EB, 0x46CA},
};

void drawWater(uint32_t now) {
  const int width = frame.width();
  const int height = frame.height();
  const int floor = height - 12;

  for (int y = 0; y < floor; ++y) {
    const auto color = display.color565(6, 85 - 56 * y / floor, 119 - 63 * y / floor);
    frame.drawFastHLine(0, y, width, color);
  }

  for (int i = 0; i < 9; ++i) {
    const uint32_t rise = now / (44 + 5 * (i % 3));
    const int y = floor - (rise + i * 31u) % floor;
    const int x = (17 + i * 53) % width + (y / 4 + i) % 5;
    frame.drawCircle(x, y, 1 + i % 3, 0x5DBC);
  }

  frame.fillRect(0, floor, width, height - floor, 0x194A);
  frame.drawFastHLine(0, floor, width, 0x328C);
  for (int x = 6; x < width; x += 17) {
    frame.fillEllipse(x, floor + 5 + x % 4, 2 + x % 3, 1, 0x430E);
  }

  for (int x = 15; x < width; x += 53) {
    const int sway = static_cast<int>(3 * sinf((now % 3200) * kFullTurn / 3200 + x));
    frame.drawWideLine(x, floor, x + sway - 3, floor - 15 - x % 6, 2, 0x1C6D);
    frame.drawWideLine(x, floor, x + sway + 5, floor - 11, 2, 0x2490);
  }
}

void swim(Fish& swimmer, float seconds) {
  swimmer.x += swimmer.direction * swimmer.speed * seconds;
  swimmer.phase = fmodf(swimmer.phase + 4 * seconds, kFullTurn);

  const int right = frame.width() + kOffscreenMargin;
  if (swimmer.x > right) {
    swimmer.x = -kOffscreenMargin;
  } else if (swimmer.x < -kOffscreenMargin) {
    swimmer.x = right;
  }
}

void drawFish(const Fish& swimmer) {
  const int x = static_cast<int>(swimmer.x);
  const int y = swimmer.depth + static_cast<int>(4 * sinf(swimmer.phase));
  const int r = swimmer.radius;
  const int front = swimmer.direction;
  const int tail = x - front * (2 * r + static_cast<int>(2 * sinf(3 * swimmer.phase)));
  const int eye = x + front * r / 2;

  frame.fillTriangle(x - front * (r - 3), y, tail, y - r / 2, tail, y + r / 2, swimmer.fin);
  frame.fillTriangle(x - front * 4, y, x - front * 3, y - r + 1, x + front * 3, y, swimmer.fin);
  frame.fillEllipse(x, y, r, r * 3 / 5, swimmer.fin);
  frame.fillEllipse(x + front, y - 1, r - 1, r * 3 / 5 - 1, swimmer.body);
  frame.fillTriangle(x - front * 3, y, x + front, y, x - front * 4, y + r / 3, swimmer.fin);
  frame.fillCircle(eye, y - 1, 2, TFT_WHITE);
  frame.drawPixel(eye + front, y - 1, TFT_BLACK);
}

void drawFrame(uint32_t now, float seconds) {
  drawWater(now);
  for (Fish& swimmer : fish) {
    swim(swimmer, seconds);
    drawFish(swimmer);
  }
  frame.pushSprite(0, 0);
}

}  // namespace

void setup() {
  // Keep the device powered when it runs from the battery.
  pinMode(kPowerHoldPin, OUTPUT);
  digitalWrite(kPowerHoldPin, HIGH);
  Serial.begin(115200);

  display.init();
  display.setRotation(1);
  frameReady = frame.createSprite(display.width(), display.height()) != nullptr;
  if (frameReady) {
    lastFrame = millis();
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
  const uint32_t now = millis();
  const uint32_t elapsed = now - lastFrame;
  if (frameReady && elapsed >= kFrameIntervalMs) {
    lastFrame = now;
    animationTime += elapsed;
    drawFrame(animationTime, elapsed / 1000.0f);
  }
  delay(1);
}
