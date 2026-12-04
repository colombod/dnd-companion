#pragma once
#include <Arduino.h>

namespace party {
const char *name(uint32_t character);
const char *founderName(uint32_t character);
const char *suggestion(int index);
bool found(uint32_t character,int index);
bool leave(uint32_t character);
}
