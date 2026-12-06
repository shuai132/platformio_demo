#ifdef AQUARIUM_WASM_M5

#include "wasm_renderer.h"

#include <Arduino.h>
#include <algorithm>
#include <esp_heap_caps.h>
#include <wasm3.h>

#include "aquarium_wasm_module.h"

// Keep space for the interpreter's real WASM call and loop nesting.
SET_LOOP_TASK_STACK_SIZE(48 * 1024)

extern "C" {
struct AquariumDispatch;
AquariumDispatch* aquariumDispatch = nullptr;
}

namespace {

constexpr size_t kFramePixels = aquarium::kWidth * aquarium::kHeight;
constexpr size_t kFrameBytes = kFramePixels * sizeof(uint16_t);
constexpr uint32_t kInterpreterStackBytes = 24 * 1024;
constexpr unsigned kBenchmarkFrames = 96;
constexpr auto kBenchmarkView = aquarium::View::Close;

IM3Environment environment;
IM3Runtime runtime;
IM3Function draw;

void stopWasmRenderer() {
  draw = nullptr;
  if (runtime) m3_FreeRuntime(runtime);
  if (environment) m3_FreeEnvironment(environment);
  runtime = nullptr;
  environment = nullptr;
}

bool fail(const char* reason) {
  Serial.printf("WASM error: %s\n", reason);
  stopWasmRenderer();
  return false;
}

M3Result loadModule() {
  IM3Module module = nullptr;
  M3Result result = m3_ParseModule(environment, &module, aquariumWasmModule, sizeof(aquariumWasmModule));
  if (result) return result;
  result = m3_LoadModule(runtime, module);
  if (result) {
    m3_FreeModule(module);
    return result;
  }
  IM3Function initialize;
  result = m3_FindFunction(&initialize, runtime, "_initialize");
  if (!result) result = m3_CallV(initialize);
  if (!result) result = m3_FindFunction(&draw, runtime, "draw");
  return result;
}

struct Samples {
  uint32_t values[kBenchmarkFrames];
  uint32_t sum = 0;

  void add(unsigned index, uint32_t micros) {
    values[index] = micros;
    sum += micros;
  }

  void print(const char* phase) {
    std::sort(values, values + kBenchmarkFrames);
    constexpr unsigned p95 = (95 * kBenchmarkFrames + 99) / 100 - 1;
    Serial.printf("BENCH %s avg_us=%lu p95_us=%lu\n", phase, static_cast<unsigned long>(sum / kBenchmarkFrames),
                  static_cast<unsigned long>(values[p95]));
  }
};

bool benchmark(bool wasm, uint16_t* nativePixels, void (*present)(uint16_t*)) {
  Samples drawing, submitting;
  const uint32_t start = micros();
  for (unsigned i = 0; i < kBenchmarkFrames; ++i) {
    const float seconds = i * 0.25f;
    const aquarium::Events events = aquarium::scheduledEvents(seconds);
    const uint32_t beforeDraw = micros();
    uint16_t* rendered = nativePixels;
    if (wasm) {
      rendered = renderWasmFrame(seconds, events, kBenchmarkView);
      if (!rendered) return false;
    } else {
      aquarium::renderFrame(rendered, seconds, events, kBenchmarkView);
    }
    const uint32_t beforeSubmit = micros();
    present(rendered);
    const uint32_t afterSubmit = micros();
    drawing.add(i, beforeSubmit - beforeDraw);
    submitting.add(i, afterSubmit - beforeSubmit);
    delay(1);
  }
  const uint32_t elapsed = micros() - start;
  Serial.printf("BENCH mode=%s frames=%u elapsed_us=%lu fps=%.3f\n", wasm ? "wasm" : "native", kBenchmarkFrames,
                static_cast<unsigned long>(elapsed), 1000000.0 * kBenchmarkFrames / elapsed);
  drawing.print("draw");
  submitting.print("submit");
  return true;
}

bool compareFrames(uint16_t* nativePixels) {
  unsigned different = 0, nonzero = 0, frames = 0;
  for (const auto view : {aquarium::View::Wide, aquarium::View::Close}) {
    for (const float seconds : {0.0f, 3.75f, 8.25f, 12.5f, 18.5f, 22.75f}) {
      const auto events = aquarium::scheduledEvents(seconds);
      aquarium::renderFrame(nativePixels, seconds, events, view);
      const auto* rendered = renderWasmFrame(seconds, events, view);
      if (!rendered) return false;
      for (size_t i = 0; i < kFramePixels; ++i) {
        different += nativePixels[i] != rendered[i];
        nonzero += rendered[i] != 0;
      }
      ++frames;
      delay(1);
    }
  }
  Serial.printf("BENCH comparison frames=%u different=%u total=%u nonzero=%u\n",
                frames, different, unsigned(frames * kFramePixels), nonzero);
  return nonzero != 0;
}

}  // namespace

bool startWasmRenderer() {
  const auto freePsram = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
  Serial.printf("WASM heap: free_psram_bytes=%u largest_internal_bytes=%u\n", unsigned(freePsram),
                unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)));
  if (!freePsram) return fail("PSRAM unavailable");
  // Keep small allocations internal and allow wasm3's large linear memory allocation in PSRAM.
  heap_caps_malloc_extmem_enable(4096);
  environment = m3_NewEnvironment();
  if (!environment) return fail("could not allocate environment");
  runtime = m3_NewRuntime(environment, kInterpreterStackBytes, nullptr);
  if (!runtime) return fail("could not allocate runtime");
  if (const auto error = loadModule()) return fail(error);
  return true;
}

uint16_t* renderWasmFrame(float seconds, const aquarium::Events& events, aquarium::View view) {
  if (!draw) return nullptr;
  const uint32_t close = view == aquarium::View::Close;
  const void* args[] = {&seconds, &events.hookStart, &close};
  if (const auto error = m3_Call(draw, 3, args)) {
    fail(error);
    return nullptr;
  }
  uint32_t offset;
  const void* output[] = {&offset};
  if (const auto error = m3_GetResults(draw, 1, output)) {
    fail(error);
    return nullptr;
  }
  uint32_t size = 0;
  auto* memory = m3_GetMemory(runtime, &size, 0);
  if (!memory || offset > size || size - offset < kFrameBytes || offset % alignof(uint16_t)) {
    fail("frame is outside WebAssembly memory or misaligned");
    return nullptr;
  }
  return reinterpret_cast<uint16_t*>(memory + offset);
}

bool benchmarkWasmRenderer(uint16_t* nativePixels, void (*present)(uint16_t*)) {
  if (!renderWasmFrame(0.0f, aquarium::scheduledEvents(0.0f), kBenchmarkView)) return false;
  Serial.printf("BENCH module_bytes=%u wasm_memory_bytes=%u free_psram_bytes=%u\n", unsigned(sizeof(aquariumWasmModule)),
                unsigned(m3_GetMemorySize(runtime)), unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
  if (!benchmark(false, nativePixels, present) || !benchmark(true, nativePixels, present) || !compareFrames(nativePixels))
    return fail("benchmark did not complete");
  Serial.printf("BENCH loop_stack_min_free_bytes=%u\n", unsigned(uxTaskGetStackHighWaterMark(nullptr)));
  Serial.println("BENCH complete");
  return true;
}

#endif
