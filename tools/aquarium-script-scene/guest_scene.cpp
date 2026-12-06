#include "scene.h"

namespace {

alignas(4) uint16_t pixels[framePixels];

}  // namespace

#if defined(__wasm__)
extern "C" uint16_t* draw_scene(int tick) {
  drawNativeScene(pixels, tick);
  return pixels;
}
#elif defined(__riscv)
#include <sys/reent.h>

extern "C" struct _reent* __getreent() {
  static struct _reent context;
  return &context;
}

extern "C" void draw_scene(int tick) {
  drawNativeScene(pixels, tick);
  *reinterpret_cast<volatile uint32_t*>(0x11100000) = reinterpret_cast<uintptr_t>(pixels);
  __builtin_unreachable();
}
#endif
