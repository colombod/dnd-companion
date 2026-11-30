#pragma once
#include <cstdint>

namespace idle_scene {
void show(uint32_t now);
void tick(uint32_t now);
void dismiss();
}
