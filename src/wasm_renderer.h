#pragma once

#include "aquarium_scene.h"

bool startWasmRenderer();
uint16_t* renderWasmFrame(float seconds, const aquarium::Events& events, aquarium::View view);
bool benchmarkWasmRenderer(uint16_t* nativePixels, void (*present)(uint16_t*));
