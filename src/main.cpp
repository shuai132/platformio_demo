#include <Arduino.h>
#include <TFT_eSPI.h>

namespace {

constexpr int kPowerHoldPin = 4;
TFT_eSPI display;

}  // namespace

void setup() {
  // Keep the device powered when it runs from the battery.
  pinMode(kPowerHoldPin, OUTPUT);
  digitalWrite(kPowerHoldPin, HIGH);

  display.init();
  display.setRotation(1);
  display.fillScreen(TFT_BLACK);
  display.setTextDatum(MC_DATUM);
  display.setTextColor(TFT_WHITE, TFT_BLACK);
  display.setTextSize(2);
  display.drawString("Hello, World!", display.width() / 2,
                     display.height() / 2);
}

void loop() { delay(1000); }
