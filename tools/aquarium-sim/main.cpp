#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>

#include "aquarium_scene.h"

namespace {
constexpr int width = aquarium::kWidth, height = aquarium::kHeight;
constexpr int fps = aquarium::kFramesPerSecond;
constexpr int interval = 1000 / fps;

int simulate(SDL_Window* window, SDL_Renderer* renderer, SDL_Texture* texture) {
  static std::array<uint16_t, width * height> pixels;
  int64_t frame = 0;
  aquarium::Events manual;
  bool paused = false, redraw = true;
  Uint32 last = SDL_GetTicks();
  for (;;) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      if (event.type == SDL_QUIT) return 0;
      if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_EXPOSED) redraw = true;
      if (event.type != SDL_KEYDOWN) continue;
      switch (event.key.keysym.sym) {
        case SDLK_ESCAPE:
          return 0;
        case SDLK_SPACE:
          if (event.key.repeat) continue;
          paused = !paused;
          break;
        case SDLK_LEFT:
          paused = true;
          frame = std::max<int64_t>(0, frame - 1);
          break;
        case SDLK_RIGHT:
          paused = true;
          ++frame;
          break;
        case SDLK_h:
          if (event.key.repeat) continue;
          manual.triggerHook(float(frame) / fps);
          break;
        case SDLK_r:
          manual = {};
          frame = 0;
          break;
        default:
          continue;
      }
      last = SDL_GetTicks();
      redraw = true;
    }
    const Uint32 elapsed = SDL_GetTicks() - last;
    if (!paused && elapsed >= interval) {
      frame += elapsed / interval;
      last += elapsed / interval * interval;
      redraw = true;
    }
    if (redraw) {
      const float seconds = float(frame) / fps;
      auto events = aquarium::scheduledEvents(seconds);
      if (manual.hookStart >= 0 && manual.hookStart <= seconds && manual.hookStart > events.hookStart - 11) events = manual;
      aquarium::renderFrame(pixels.data(), seconds, events);
      if (SDL_UpdateTexture(texture, nullptr, pixels.data(), width * sizeof(uint16_t)) || SDL_RenderClear(renderer) ||
          SDL_RenderCopy(renderer, texture, nullptr, nullptr))
        return 1;
      SDL_RenderPresent(renderer);
      if (paused || frame % fps == 0) {
        char title[120];
        std::snprintf(title, sizeof(title), "Aquarium | %.2f s | %s", double(frame) / fps,
                      paused ? "Paused  [Left / Right: step]" : "Playing  [Space: pause | H: hook]");
        SDL_SetWindowTitle(window, title);
      }
      redraw = false;
    }
    SDL_Delay(4);
  }
}
}  // namespace

int main() {
  SDL_SetMainReady();
  if (SDL_Init(SDL_INIT_VIDEO) != 0) {
    std::fprintf(stderr, "%s\n", SDL_GetError());
    return 1;
  }
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
  SDL_Window* window = SDL_CreateWindow("Aquarium", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, width * 3, height * 3,
                                        SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
  SDL_Renderer* renderer = window ? SDL_CreateRenderer(window, -1, 0) : nullptr;
  SDL_Texture* texture = renderer ? SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, width, height) : nullptr;
  int result = 1;
  if (texture && SDL_RenderSetLogicalSize(renderer, width, height) == 0) result = simulate(window, renderer, texture);
  if (result) std::fprintf(stderr, "%s\n", SDL_GetError());
  if (texture) SDL_DestroyTexture(texture);
  if (renderer) SDL_DestroyRenderer(renderer);
  if (window) SDL_DestroyWindow(window);
  SDL_Quit();
  return result;
}
