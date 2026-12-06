#include "aquarium_scene.h"

#ifdef AQUARIUM_WASM_M5
#include "wasm_renderer.h"
#endif

#ifdef AQUARIUM_M1S_DOCK
#include "dock_frame.h"
#else
#include <Arduino.h>
#ifdef AQUARIUM_ESP32C3
#include "esp32c3_display.h"
#else
#include <TFT_eSPI.h>
#endif
#endif

#ifdef AQUARIUM_ESP8266
#include <coredecls.h>
#endif
#ifdef AQUARIUM_M5STICK_PLUS2
#include <Wire.h>
#include <esp_heap_caps.h>
#endif

namespace {

alignas(64) uint16_t pixels[aquarium::kWidth * aquarium::kHeight];
uint32_t lastFrame;
uint64_t animationUs;

#ifdef AQUARIUM_M1S_DOCK
static_assert(aquarium::kWidth == kDockWidth && aquarium::kHeight == kDockHeight, "Panel dimensions must match the renderer");
#elif !defined(AQUARIUM_ESP32C3)
TFT_eSPI display;
#ifdef AQUARIUM_M5STICK_PLUS2
constexpr int kDisplayRotation = 1;
static_assert(aquarium::kWidth == TFT_HEIGHT && aquarium::kHeight == TFT_WIDTH, "Panel dimensions must match the renderer");
#elif defined(AQUARIUM_ESP8266)
constexpr int kDisplayRotation = 0;
static_assert(aquarium::kWidth * 2 == TFT_WIDTH && aquarium::kHeight * 2 == TFT_HEIGHT, "The renderer must use half the panel size");
#else
constexpr int kDisplayRotation = 0;
static_assert(aquarium::kWidth == TFT_WIDTH && aquarium::kHeight == TFT_HEIGHT, "Panel dimensions must match the renderer");
#endif
#endif

#ifdef AQUARIUM_M5STICK_PLUS2
constexpr int kPowerHoldPin = 4;
constexpr int kHookButtonPin = 37;
constexpr int kViewButtonPin = 39;
constexpr uint32_t kButtonDebounceMs = 25;
constexpr uint32_t kFpsDisplayUs = aquarium::kFpsDisplaySeconds * 1000000u;
constexpr uint32_t kShakeCooldownMs = 700;
constexpr uint32_t kMotionSampleIntervalMs = 10;
constexpr int kImuSdaPin = 21;
constexpr int kImuSclPin = 22;
constexpr uint8_t kImuAddress = 0x68;
constexpr uint8_t kImuWhoAmI = 0x75;
constexpr uint8_t kImuPower = 0x6B;
constexpr uint8_t kImuAccelConfig = 0x1C;
constexpr uint8_t kImuAccelX = 0x3B;

aquarium::Events manualEvents;
uint16_t* dmaPixels;
bool dmaFrameQueued;
#ifdef AQUARIUM_WASM_M5
bool useWasm;
#endif
aquarium::View viewMode = aquarium::View::Close;
uint32_t fpsSampleStart;
unsigned fpsFrames, fps;
struct Button {
  bool rawPressed, pressed;
  uint32_t changedAt;

  bool update(int pin, uint32_t now) {
    const bool sample = digitalRead(pin) == LOW;
    if (sample != rawPressed) {
      rawPressed = sample;
      changedAt = now;
    }
    if (sample == pressed || now - changedAt < kButtonDebounceMs) return false;
    pressed = sample;
    return true;
  }
};
Button hookButton, viewButton;
bool imuReady;
bool gravityReady;
bool shakeArmed = true;
uint32_t lastShake;
uint32_t lastMotionSample;
struct Acceleration {
  float x;
  float y;
  float z;
};
Acceleration gravity;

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

float readAccelAxis() {
  const int high = Wire.read();
  const int low = Wire.read();
  return static_cast<int16_t>((high << 8) | low) / 16384.0f;
}

bool shakeDetected(uint32_t now) {
  const uint32_t elapsed = now - lastMotionSample;
  if (elapsed < kMotionSampleIntervalMs) {
    return false;
  }
  lastMotionSample = now;
  if (!imuReady || !readImu(kImuAccelX, 6)) {
    return false;
  }
  const Acceleration sample{readAccelAxis(), readAccelAxis(), readAccelAxis()};
  if (!gravityReady) {
    gravity = sample;
    gravityReady = true;
    return false;
  }

  const Acceleration motion{sample.x - gravity.x, sample.y - gravity.y, sample.z - gravity.z};
  const float strength = motion.x * motion.x + motion.y * motion.y + motion.z * motion.z;
  const float smoothing = fminf(1, elapsed * 0.008f);
  gravity.x += motion.x * smoothing;
  gravity.y += motion.y * smoothing;
  gravity.z += motion.z * smoothing;

  if (strength < 0.35f * 0.35f) {
    shakeArmed = true;
  } else if (shakeArmed && strength > 0.9f * 0.9f && now - lastShake >= kShakeCooldownMs) {
    shakeArmed = false;
    lastShake = now;
    return true;
  }
  return false;
}
#endif

float animationSeconds(uint64_t elapsedUs) {
  return elapsedUs / 1000000.0f;
}

#ifdef AQUARIUM_M5STICK_PLUS2
void presentM5Frame(uint16_t* frame) {
  if (dmaPixels) {
    // Let the previous transfer overlap rendering, then release CS before reusing its buffer.
    if (dmaFrameQueued) display.endWrite();
    display.startWrite();
    display.pushImageDMA(0, 0, aquarium::kWidth, aquarium::kHeight, frame, dmaPixels);
    dmaFrameQueued = true;
  } else {
    display.pushImage(0, 0, aquarium::kWidth, aquarium::kHeight, frame);
  }
}
#endif

#ifdef AQUARIUM_ESP8266
void presentEsp8266Frame() {
  uint16_t row[TFT_WIDTH];
  display.startWrite();
  display.setAddrWindow(0, 0, TFT_WIDTH, TFT_HEIGHT);
  const uint16_t* source = pixels;
  for (int y = 0; y < aquarium::kHeight; ++y, source += aquarium::kWidth) {
    for (int x = 0; x < aquarium::kWidth; ++x) {
      row[x * 2] = source[x];
      row[x * 2 + 1] = source[x];
    }
    display.pushPixels(row, TFT_WIDTH);
    display.pushPixels(row, TFT_WIDTH);
  }
  display.endWrite();
}
#endif

void drawFrame() {
  const float seconds = animationSeconds(animationUs);
#ifdef AQUARIUM_M5STICK_PLUS2
  const aquarium::Events scheduled = aquarium::scheduledEvents(seconds);
  const aquarium::Events& events = manualEvents.hookStart > scheduled.hookStart ? manualEvents : scheduled;
  uint16_t* frame = pixels;
#ifdef AQUARIUM_WASM_M5
  if (useWasm) {
    frame = renderWasmFrame(seconds, events, viewMode);
    if (!frame) {
      useWasm = false;
      frame = pixels;
    }
  }
#endif
  if (frame == pixels) aquarium::renderFrame(frame, seconds, events, viewMode);
  if (animationUs < kFpsDisplayUs) aquarium::drawFps(frame, fps);
#else
  aquarium::renderFrame(pixels, seconds);
#endif

#ifdef AQUARIUM_M1S_DOCK
  // The SDK sends bytes as stored. ST7789 takes the high byte of each pixel first.
  for (uint16_t& pixel : pixels) {
    pixel = static_cast<uint16_t>((pixel << 8) | (pixel >> 8));
  }
  dock_display_write(pixels, aquarium::kWidth, aquarium::kHeight);
#elif defined(AQUARIUM_ESP32C3)
  queueEsp32C3Frame(pixels);
#elif defined(AQUARIUM_M5STICK_PLUS2)
  presentM5Frame(frame);
#elif defined(AQUARIUM_ESP8266)
  presentEsp8266Frame();
#else
  display.pushImage(0, 0, aquarium::kWidth, aquarium::kHeight, pixels);
#endif
}

void startAnimation(uint32_t now) {
  lastFrame = now;
#ifdef AQUARIUM_M5STICK_PLUS2
  fpsSampleStart = now;
#endif
  drawFrame();
}

void updateAnimation(uint32_t now) {
  animationUs += now - lastFrame;
  lastFrame = now;
#ifdef AQUARIUM_M5STICK_PLUS2
  const uint32_t nowMs = millis();
  const bool pressed = hookButton.update(kHookButtonPin, nowMs) && hookButton.pressed;
  if (viewButton.update(kViewButtonPin, nowMs) && viewButton.pressed) {
    viewMode = viewMode == aquarium::View::Close ? aquarium::View::Wide : aquarium::View::Close;
  }
  const bool shook = shakeDetected(nowMs);
  if (pressed || shook) {
    manualEvents.triggerHook(animationSeconds(animationUs));
  }
  if (animationUs < kFpsDisplayUs) {
    const uint32_t fpsElapsed = now - fpsSampleStart;
    if (fpsElapsed >= 1000000) {
      fps = (fpsFrames * 1000000u + fpsElapsed / 2) / fpsElapsed;
      fpsFrames = 0;
      fpsSampleStart = now;
    }
    ++fpsFrames;
  }
#endif

  drawFrame();
}

}  // namespace

#ifdef AQUARIUM_M1S_DOCK
extern "C" void aquarium_start() {
  if (!dock_display_init()) {
    puts("LCD initialization failed");
    return;
  }
  startAnimation(dock_micros());
  puts("Aquarium ready");
  while (true) {
    updateAnimation(dock_micros());
    dock_yield();
  }
}
#else
void setup() {
#ifdef AQUARIUM_M5STICK_PLUS2
  // Keep the device powered when it runs from the battery.
  pinMode(kPowerHoldPin, OUTPUT);
  digitalWrite(kPowerHoldPin, HIGH);
  pinMode(kHookButtonPin, INPUT);
  pinMode(kViewButtonPin, INPUT);
#endif
  Serial.begin(115200);
#ifdef AQUARIUM_M5STICK_PLUS2
  imuReady = startImu();
  Serial.println(imuReady ? "Motion sensor ready" : "Motion sensor unavailable");
  lastShake = millis() - kShakeCooldownMs;
#endif

#ifdef AQUARIUM_ESP32C3
  initEsp32C3Display();
#else
#ifdef AQUARIUM_ESP8266
  // Link the Arduino core entry point that allocates the larger scene stack in DRAM.
  disable_extra4k_at_link_time();
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);
#endif
  display.init();
  display.setRotation(kDisplayRotation);
  display.setSwapBytes(true);  // AquariumScene produces host-endian RGB565.
#endif
#ifdef AQUARIUM_M5STICK_PLUS2
  dmaPixels = static_cast<uint16_t*>(heap_caps_malloc(sizeof(pixels), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
  if (dmaPixels && !display.initDMA()) {
    heap_caps_free(dmaPixels);
    dmaPixels = nullptr;
  }
#endif
#ifdef AQUARIUM_WASM_M5
  if (dmaPixels) {
    useWasm = startWasmRenderer();
  } else {
    Serial.println("WASM renderer requires the M5 DMA buffer");
  }
#endif
  startAnimation(micros());
#ifdef AQUARIUM_ESP8266
  digitalWrite(TFT_BL, LOW);
#endif
#ifdef AQUARIUM_WASM_M5
  Serial.println(useWasm ? "Renderer: WASM (send b to benchmark)" : "Renderer: native");
#endif
  Serial.println("Aquarium ready");
}

void loop() {
#ifdef AQUARIUM_WASM_M5
  if (Serial.read() == 'b') {
    if (useWasm) {
      Serial.println("BENCH start");
      useWasm = benchmarkWasmRenderer(pixels, presentM5Frame);
      // The benchmark uses its own scene time. Resume the live scene where it paused.
      lastFrame = micros();
      fpsSampleStart = lastFrame;
      fpsFrames = 0;
      Serial.println(useWasm ? "Aquarium resumed (WASM)" : "Aquarium resumed (native)");
    } else {
      Serial.println("WASM benchmark unavailable");
    }
  }
#endif
  updateAnimation(micros());
  delay(1);
}
#endif
