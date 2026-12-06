#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>

#include "aquarium_scene.h"

namespace {
constexpr int width = aquarium::kWidth, height = aquarium::kHeight;
constexpr double stepSeconds = 1.0 / 60;

int simulate(SDL_Window* window, SDL_Renderer* renderer, SDL_Texture* texture) {
  static std::array<uint16_t, width * height> pixels;
  aquarium::Events manual;
  aquarium::View view = aquarium::View::Close;
  bool paused = false, redraw = true;
  double seconds = 0;
  const Uint64 clockRate = SDL_GetPerformanceFrequency();
  const Uint64 started = SDL_GetPerformanceCounter();
  Uint64 last = started;
  Uint64 fpsStarted = last;
  unsigned presented = 0;
  double fps = 0;
  for (;;) {
    const Uint64 now = SDL_GetPerformanceCounter();
    if (!paused) seconds += double(now - last) / clockRate;
    last = now;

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
          fpsStarted = now;
          presented = 0;
          if (!paused) SDL_SetWindowTitle(window, "Aquarium | Playing");
          break;
        case SDLK_LEFT:
          paused = true;
          seconds = std::max(0.0, seconds - stepSeconds);
          break;
        case SDLK_RIGHT:
          paused = true;
          seconds += stepSeconds;
          break;
        case SDLK_h:
          if (event.key.repeat) continue;
          manual.triggerHook(static_cast<float>(seconds));
          break;
        case SDLK_r:
          manual = {};
          seconds = 0;
          break;
        case SDLK_z:
          if (event.key.repeat) continue;
          view = view == aquarium::View::Close ? aquarium::View::Wide : aquarium::View::Close;
          break;
        default:
          continue;
      }
      redraw = true;
    }
    if (paused && !redraw) {
      SDL_Delay(8);
      continue;
    }

    const float sceneTime = static_cast<float>(seconds);
    auto events = aquarium::scheduledEvents(sceneTime);
    if (manual.hookStart >= 0 && manual.hookStart <= sceneTime && manual.hookStart > events.hookStart - 11) events = manual;
    aquarium::renderFrame(pixels.data(), sceneTime, events, view);
    if (!paused && now - started < aquarium::kFpsDisplaySeconds * clockRate) {
      aquarium::drawFps(pixels.data(), static_cast<unsigned>(fps + 0.5));
    }
    if (SDL_UpdateTexture(texture, nullptr, pixels.data(), width * sizeof(uint16_t)) || SDL_RenderClear(renderer) ||
        SDL_RenderCopy(renderer, texture, nullptr, nullptr))
      return 1;
    SDL_RenderPresent(renderer);
    ++presented;
    redraw = false;

    const Uint64 sample = SDL_GetPerformanceCounter();
    const Uint64 elapsed = sample - fpsStarted;
    if (paused || elapsed >= clockRate) {
      char title[120];
      if (paused) {
        std::snprintf(title, sizeof(title), "Aquarium | %.2f s | Paused  [Left / Right: step]", seconds);
      } else {
        fps = double(presented) * clockRate / elapsed;
        std::snprintf(title, sizeof(title), "Aquarium | %.2f s  [Space: pause | H: hook | Z: view]", seconds);
      }
      SDL_SetWindowTitle(window, title);
      fpsStarted = sample;
      presented = 0;
    }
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
  SDL_Renderer* renderer = window ? SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : nullptr;
  if (window && !renderer) renderer = SDL_CreateRenderer(window, -1, 0);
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
