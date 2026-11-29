#pragma once
#include <cstdint>

namespace backlight {
constexpr unsigned minLevel=1, maxLevel=5, idlePercent=8;
constexpr uint32_t idleMs=120000, wakeQuietMs=250, saveQuietMs=800;

struct State {
    unsigned level=maxLevel;
    bool dimmed=false, waking=false;
    uint32_t lastInput=0;

    unsigned percent() const { return dimmed ? idlePercent : level*20; }

    // Keep the entire waking gesture, including the tail of a spin, out of play.
    bool input(uint32_t now) {
        waking=dimmed || (waking && now-lastInput<wakeQuietMs);
        lastInput=now;
        dimmed=false;
        return waking;
    }
    bool idle(uint32_t now) {
        if (dimmed || now-lastInput<idleMs) return false;
        dimmed=true;
        return true;
    }
    bool adjust(int steps) {
        unsigned next=level;
        if (steps>=int(maxLevel-level)) next=maxLevel;
        else if (steps<=int(minLevel)-int(level)) next=minLevel;
        else next=unsigned(int(level)+steps);
        if (next==level) return false;
        level=next;
        return true;
    }
};
}
