#pragma once

#include <stdint.h>

// Set both dimensions consistently in the application's build flags.
#ifndef AQUARIUM_FRAME_WIDTH
#define AQUARIUM_FRAME_WIDTH 280
#endif
#ifndef AQUARIUM_FRAME_HEIGHT
#define AQUARIUM_FRAME_HEIGHT 240
#endif

namespace aquarium {
constexpr int kWidth = AQUARIUM_FRAME_WIDTH;
constexpr int kHeight = AQUARIUM_FRAME_HEIGHT;
static_assert(kWidth > 0 && kHeight > 0, "Frame dimensions must be positive");

struct Events {
  float hookStart = -1;
  void triggerHook(float seconds) {
    hookStart = seconds;
  }
};

enum class View { Wide, Close };
constexpr unsigned kFpsDisplaySeconds = 10;

// Built-in demo schedule. Pass your own Events to control the hook externally.
Events scheduledEvents(float seconds);
void renderFrame(uint16_t* pixels, float seconds, const Events& events, View view = View::Wide);

// Overwrites kWidth*kHeight contiguous, host-endian RGB565 pixels.
// seconds is elapsed animation time (finite and nonnegative).
void renderFrame(uint16_t* pixels, float seconds);
void drawFps(uint16_t* pixels, unsigned fps);
}  // namespace aquarium
