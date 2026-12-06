#pragma once

#include <cstdint>

void initEsp32C3Display();
void queueEsp32C3Frame(const uint16_t* pixels);
