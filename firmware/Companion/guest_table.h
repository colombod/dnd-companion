#pragma once
#include <stdint.h>

namespace guestTable {
struct Ticket {
    uint8_t group[8], address[4], port[2], secret[32];
    char name[17];
    uint32_t character;
};
enum class Phase { Idle, Connecting, Online, Failed };
void join(const Ticket &ticket);
void tick(uint32_t character);
void cancel();
bool forget(uint32_t id);
Phase phase();
bool returning();
const char *name(uint32_t character);
}
