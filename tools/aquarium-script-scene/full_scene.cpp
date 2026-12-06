#include "scene.h"
#include "aquarium_scene.h"

static_assert(frameWidth == aquarium::kWidth && frameHeight == aquarium::kHeight,
              "Full scene and benchmark must use the same dimensions");

void drawNativeScene(uint16_t* pixels, int tick) {
  const float seconds = tick / 60.0f;
  aquarium::renderFrame(pixels, seconds, aquarium::scheduledEvents(seconds), aquarium::View::Close);
}
