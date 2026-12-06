#pragma once

#include <cstddef>
#include <cstdint>

constexpr int frameWidth = 240;
constexpr int frameHeight = 135;
constexpr size_t framePixels = frameWidth * frameHeight;

void drawNativeScene(uint16_t* pixels, int tick);
