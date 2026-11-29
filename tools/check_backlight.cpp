#include "../firmware/Companion/backlight.h"
#include <cassert>
#include <climits>

int main() {
    backlight::State light;
    // Include the counter wrap during the idle interval.
    const uint32_t start=UINT32_MAX-500;
    assert(!light.input(start));
    assert(light.adjust(INT_MIN) && light.percent()==20);
    assert(!light.adjust(-1));
    assert(light.adjust(INT_MAX) && light.percent()==100);
    assert(light.adjust(-2) && light.percent()==60);
    uint32_t now=start+backlight::idleMs;
    assert(!light.idle(now-1));
    assert(light.idle(now) && light.percent()==8 && !light.idle(now+1));
    // A waking tap, a held contact or the tail of one spin gets no play action.
    assert(light.input(now+10) && light.percent()==60);
    for (int i=0;i<20;++i) {
        now+=100;
        assert(light.input(now));
    }
    assert(!light.input(now+backlight::wakeQuietMs));
    now+=backlight::wakeQuietMs;
    assert(!light.idle(now+backlight::idleMs-1));
    assert(light.idle(now+backlight::idleMs));
    assert(light.input(now+backlight::idleMs+1) && light.percent()==60);
}
