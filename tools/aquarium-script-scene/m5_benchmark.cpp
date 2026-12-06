#include <Arduino.h>
#include <TFT_eSPI.h>
#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <esp_heap_caps.h>

#include "quickjs/quickjs.h"
#include "wasm3/wasm3.h"
extern "C" {
#include "lua/lua.h"
#include "lua/lauxlib.h"
#include "lua/lualib.h"
}

#include "scene.h"
#include "script_sources.inc"
#include "wasm_scene.inc"
#include "rv32_scene.inc"

SET_LOOP_TASK_STACK_SIZE(32 * 1024)

extern "C" {
struct AquariumDispatch;
AquariumDispatch* aquariumDispatch = nullptr;
}

namespace {

constexpr int samples = 24;
alignas(64) uint16_t frame[framePixels];
uint16_t* dmaPixels;
TFT_eSPI display;
bool queued;
JSRuntime* jsRuntime;
JSContext* js;
JSValue jsDraw;
lua_State* lua;
int luaDraw;
int luaSerializer;
IM3Environment wasmEnvironment;
IM3Runtime wasmRuntime;
IM3Function wasmDraw;

constexpr uint32_t rv32Base = 0x80000000;
constexpr uint32_t rv32RamBytes = 256 * 1024;
constexpr uint32_t rv32FrameReady = 0x11100000;
constexpr int32_t rv32FrameReturned = 2;
static_assert(rv32MemoryEnd + 16 * 1024 <= rv32Base + rv32RamBytes, "Guest needs 16 KiB of stack");

#define MINI_RV32_RAM_SIZE rv32RamBytes
#define MINIRV32_IMPLEMENTATION
#define MINIRV32_HANDLE_MEM_STORE_CONTROL(address, value) do { \
  if (address == rv32FrameReady) { \
    state->regs[10] = value; \
    return rv32FrameReturned; \
  } \
  trap = 8; \
} while (0)
#include "mini-rv32ima.h"

uint8_t* rv32Ram;

struct alignas(std::max_align_t) JsAllocation {
  size_t size;
};

size_t jsAllocationSize(const void* pointer) {
  return pointer ? (static_cast<const JsAllocation*>(pointer) - 1)->size : 0;
}

void* allocateJs(JSMallocState* state, size_t size) {
  if (size > state->malloc_limit - state->malloc_size || size > SIZE_MAX - sizeof(JsAllocation)) return nullptr;
  auto* allocation = static_cast<JsAllocation*>(std::malloc(sizeof(JsAllocation) + size));
  if (!allocation) return nullptr;
  allocation->size = size;
  state->malloc_size += size;
  ++state->malloc_count;
  return allocation + 1;
}

void freeJs(JSMallocState* state, void* pointer) {
  if (!pointer) return;
  state->malloc_size -= jsAllocationSize(pointer);
  --state->malloc_count;
  std::free(static_cast<JsAllocation*>(pointer) - 1);
}

void* resizeJs(JSMallocState* state, void* pointer, size_t size) {
  if (!pointer) return allocateJs(state, size);
  if (!size) {
    freeJs(state, pointer);
    return nullptr;
  }
  const size_t baseSize = state->malloc_size - jsAllocationSize(pointer);
  if (size > state->malloc_limit - baseSize || size > SIZE_MAX - sizeof(JsAllocation)) return nullptr;
  auto* allocation = static_cast<JsAllocation*>(
      std::realloc(static_cast<JsAllocation*>(pointer) - 1, sizeof(JsAllocation) + size));
  if (!allocation) return nullptr;
  allocation->size = size;
  state->malloc_size = baseSize + size;
  return allocation + 1;
}

void present(uint16_t* pixels) {
  if (queued) display.endWrite();
  display.startWrite();
  display.pushImageDMA(0, 0, frameWidth, frameHeight, pixels, dmaPixels);
  queued = true;
}

bool jsError() {
  JSValue error = JS_GetException(js);
  const char* message = JS_ToCString(js, error);
  Serial.printf("QuickJS error: %s\n", message ? message : "unknown");
  if (message) JS_FreeCString(js, message);
  JS_FreeValue(js, error);
  return false;
}

bool startJs() {
  // QuickJS uses the reported size as writable capacity. Report the exact request.
  const JSMallocFunctions allocator{allocateJs, freeJs, resizeJs, jsAllocationSize};
  jsRuntime = JS_NewRuntime2(&allocator, nullptr);
  if (!jsRuntime) return false;
  js = JS_NewContext(jsRuntime);
  if (!js) return false;

  JSValue global = JS_GetGlobalObject(js);
  JSValue buffer = JS_NewArrayBuffer(js, reinterpret_cast<uint8_t*>(frame), sizeof(frame),
                                     nullptr, nullptr, false);
  if (JS_SetPropertyStr(js, global, "aquariumFramebuffer", buffer) < 0) {
    JS_FreeValue(js, global);
    return jsError();
  }
  JSValue result = JS_Eval(js, javascriptScene, sizeof(javascriptScene) - 1, "scene.js", JS_EVAL_TYPE_GLOBAL);
  if (JS_IsException(result)) {
    JS_FreeValue(js, global);
    return jsError();
  }
  JS_FreeValue(js, result);
  jsDraw = JS_GetPropertyStr(js, global, "aquariumDraw");
  JS_FreeValue(js, global);
  return JS_IsFunction(js, jsDraw);
}

uint16_t* drawJs(int tick) {
  JSValue argument = JS_NewInt32(js, tick);
  JSValue result = JS_Call(js, jsDraw, JS_UNDEFINED, 1, &argument);
  if (JS_IsException(result)) {
    jsError();
    return nullptr;
  }
  JS_FreeValue(js, result);
  return frame;
}

bool luaOk(int result) {
  if (result == LUA_OK) return true;
  const char* message = lua_tostring(lua, -1);
  Serial.printf("Lua error: %s\n", message ? message : "unknown");
  lua_pop(lua, 1);
  return false;
}

int writeLuaPixel(lua_State* state) {
  const lua_Integer index = luaL_checkinteger(state, 2);
  const lua_Integer color = luaL_checkinteger(state, 3);
  luaL_argcheck(state, index > 0 && index <= lua_Integer(framePixels), 2, "pixel index out of range");
  luaL_argcheck(state, color >= 0 && color <= UINT16_MAX, 3, "RGB565 value out of range");
  auto* pixels = static_cast<uint16_t*>(lua_touserdata(state, lua_upvalueindex(1)));
  pixels[index - 1] = uint16_t(color);
  return 0;
}

void pushLuaFramebuffer() {
  lua_newuserdatauv(lua, 0, 0);
  lua_createtable(lua, 0, 1);
  lua_pushlightuserdata(lua, frame);
  lua_pushcclosure(lua, writeLuaPixel, 1);
  lua_setfield(lua, -2, "__newindex");
  lua_setmetatable(lua, -2);
}

bool startLua(bool direct) {
  lua = luaL_newstate();
  if (!lua) return false;
  luaL_requiref(lua, LUA_MATHLIBNAME, luaopen_math, 1);
  lua_pop(lua, 1);
  luaL_requiref(lua, LUA_STRLIBNAME, luaopen_string, 1);
  lua_pop(lua, 1);
  luaL_requiref(lua, LUA_TABLIBNAME, luaopen_table, 1);
  lua_pop(lua, 1);
  if (!luaOk(luaL_loadbufferx(lua, luaScene, sizeof(luaScene) - 1, "scene.lua", "t"))) return false;
  if (direct) pushLuaFramebuffer();
  if (!luaOk(lua_pcall(lua, direct ? 1 : 0, 2, 0))) return false;
  if (!lua_isfunction(lua, -2) || !lua_isfunction(lua, -1)) return false;
  luaSerializer = luaL_ref(lua, LUA_REGISTRYINDEX);
  luaDraw = luaL_ref(lua, LUA_REGISTRYINDEX);
  return true;
}

uint16_t* drawLua(int tick) {
  lua_rawgeti(lua, LUA_REGISTRYINDEX, luaDraw);
  lua_pushinteger(lua, tick);
  return luaOk(lua_pcall(lua, 1, 0, 0)) ? frame : nullptr;
}

bool exportLua() {
  lua_rawgeti(lua, LUA_REGISTRYINDEX, luaSerializer);
  if (!luaOk(lua_pcall(lua, 0, 1, 0))) return false;

  size_t bytes;
  const char* data = lua_tolstring(lua, -1, &bytes);
  if (!data || bytes != sizeof(frame)) {
    lua_pop(lua, 1);
    Serial.println("Lua returned an invalid RGB565 frame");
    return false;
  }
  std::memcpy(frame, data, sizeof(frame));
  lua_pop(lua, 1);
  return true;
}

uint16_t* drawCpp(int tick) {
  drawNativeScene(frame, tick);
  return frame;
}

bool wasmOk(M3Result result) {
  if (!result) return true;
  Serial.printf("wasm3 error: %s\n", result);
  return false;
}

bool startWasm() {
  wasmEnvironment = m3_NewEnvironment();
  if (!wasmEnvironment) return false;
  wasmRuntime = m3_NewRuntime(wasmEnvironment, 24 * 1024, nullptr);
  if (!wasmRuntime) return false;

  IM3Module module;
  if (!wasmOk(m3_ParseModule(wasmEnvironment, &module, wasmScene, sizeof(wasmScene)))) return false;
  if (!wasmOk(m3_LoadModule(wasmRuntime, module))) {
    m3_FreeModule(module);
    return false;
  }
  IM3Function initialize;
  return wasmOk(m3_FindFunction(&initialize, wasmRuntime, "_initialize")) &&
         wasmOk(m3_CallV(initialize)) &&
         wasmOk(m3_FindFunction(&wasmDraw, wasmRuntime, "draw_scene"));
}

uint16_t* drawWasm(int tick) {
  const void* args[] = {&tick};
  if (!wasmOk(m3_Call(wasmDraw, 1, args))) return nullptr;
  uint32_t offset;
  const void* results[] = {&offset};
  if (!wasmOk(m3_GetResults(wasmDraw, 1, results))) return nullptr;
  uint32_t bytes = 0;
  uint8_t* memory = m3_GetMemory(wasmRuntime, &bytes, 0);
  if (!memory || offset > bytes || bytes - offset < sizeof(frame) || offset % alignof(uint16_t)) return nullptr;
  return reinterpret_cast<uint16_t*>(memory + offset);
}

uint16_t* drawRv32(int tick) {
  MiniRV32IMAState core{};
  core.pc = rv32Entry;
  core.extraflags = 3;
  core.regs[2] = rv32Base + rv32RamBytes - 16;
  core.regs[10] = tick;
  for (unsigned batch = 0; batch < 16384; ++batch) {
    const int32_t result = MiniRV32IMAStep(&core, rv32Ram, rv32Base, 0, 8192);
    if (result == rv32FrameReturned) {
      const uint32_t offset = core.regs[10] - rv32Base;
      if (offset > rv32RamBytes - sizeof(frame) || offset % alignof(uint16_t)) return nullptr;
      return reinterpret_cast<uint16_t*>(rv32Ram + offset);
    }
    if (result || core.mcause || core.pc < rv32Base || core.pc >= rv32Base + rv32RamBytes) return nullptr;
  }
  return nullptr;
}

struct Measurements {
  uint32_t duration[samples];
  unsigned sum = 0;

  void record(int i, uint32_t value) {
    duration[i] = value;
    sum += value;
  }

  void print(const char* phase) {
    std::sort(duration, duration + samples);
    constexpr int p95 = (95 * samples + 99) / 100 - 1;
    Serial.printf("SCENE %s avg_us=%.2f p95_us=%lu\n", phase, double(sum) / samples,
                  static_cast<unsigned long>(duration[p95]));
  }
};

void finishPresent() {
  if (queued) {
    display.endWrite();
    queued = false;
  }
}

bool measure(const char* name, uint16_t* (*draw)(int), bool (*exportFrame)(), uint16_t* reference) {
  Measurements drawing, exporting, submission;
  if (!draw(0) || (exportFrame && !exportFrame())) return false;
  const uint32_t start = micros();
  for (int i = 0; i < samples; ++i) {
    const uint32_t drawStart = micros();
    uint16_t* pixels = draw(i * 60);
    if (!pixels) return false;
    const uint32_t drawn = micros();
    uint32_t ready = drawn;
    if (exportFrame) {
      if (!exportFrame()) return false;
      ready = micros();
    }
    present(pixels);
    const uint32_t submitted = micros();
    drawing.record(i, drawn - drawStart);
    exporting.record(i, ready - drawn);
    submission.record(i, submitted - ready);
    delay(1);
  }
  finishPresent();
  const uint32_t elapsed = micros() - start;
  Serial.printf("SCENE mode=%s frames=%d elapsed_us=%lu fps=%.3f\n", name, samples,
                static_cast<unsigned long>(elapsed), 1e6 * samples / elapsed);
  drawing.print("draw");
  exporting.print("export");
  submission.print("submit");

  if (reference) {
    size_t different = 0;
    for (int i = 0; i < samples; ++i) {
      drawNativeScene(reference, i * 60);
      const uint16_t* pixels = draw(i * 60);
      if (!pixels || (exportFrame && !exportFrame())) return false;
      for (size_t j = 0; j < framePixels; ++j) different += pixels[j] != reference[j];
      delay(1);
    }
    Serial.printf("SCENE compare mode=%s different=%u total=%u\n",
                  name, unsigned(different), unsigned(samples * framePixels));
  }
  return true;
}

}  // namespace

void setup() {
  pinMode(4, OUTPUT);
  digitalWrite(4, HIGH);
  Serial.begin(115200);
  display.init();
  display.setRotation(1);
  display.setSwapBytes(true);
  dmaPixels = static_cast<uint16_t*>(heap_caps_malloc(sizeof(frame), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
  auto* reference = static_cast<uint16_t*>(heap_caps_malloc(sizeof(frame), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!dmaPixels || !reference || !display.initDMA()) {
    Serial.println("SCENE DMA or PSRAM unavailable");
    return;
  }
  heap_caps_malloc_extmem_enable(4096);
  if (!measure("cpp", drawCpp, nullptr, nullptr) || !startJs() ||
      !measure("quickjs", drawJs, nullptr, reference)) {
    Serial.println("SCENE C++ or QuickJS failed");
    return;
  }
  JS_FreeValue(js, jsDraw);
  JS_FreeContext(js);
  JS_FreeRuntime(jsRuntime);
  if (!startLua(false) || !measure("lua-table", drawLua, exportLua, reference)) {
    Serial.println("SCENE Lua table failed");
    return;
  }
  lua_close(lua);
  if (!startLua(true) || !measure("lua-rgb565", drawLua, nullptr, reference)) {
    Serial.println("SCENE Lua RGB565 failed");
    return;
  }
  lua_close(lua);
  if (!startWasm() || !measure("wasm3", drawWasm, nullptr, reference)) {
    Serial.println("SCENE wasm3 failed");
    return;
  }
  m3_FreeRuntime(wasmRuntime);
  m3_FreeEnvironment(wasmEnvironment);

  rv32Ram = static_cast<uint8_t*>(heap_caps_calloc(1, rv32RamBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!rv32Ram) {
    Serial.println("SCENE RV32 memory unavailable");
    return;
  }
  std::memcpy(rv32Ram, rv32Scene, sizeof(rv32Scene));
  if (!measure("rv32im", drawRv32, nullptr, reference)) {
    Serial.println("SCENE RV32 failed");
    return;
  }
  heap_caps_free(rv32Ram);
  heap_caps_free(reference);
  Serial.println("SCENE complete");
}

void loop() {
  delay(100);
}
