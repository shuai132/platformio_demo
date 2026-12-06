#include "aquarium_scene.h"

alignas(4) static uint16_t frame[aquarium::kWidth * aquarium::kHeight];

extern "C" uint16_t* draw(float time, float hookStart, int close) {
  aquarium::Events events;
  events.hookStart = hookStart;
  aquarium::renderFrame(frame, time, events, close ? aquarium::View::Close : aquarium::View::Wide);
  return frame;
}
