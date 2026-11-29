#include "../firmware/Companion/battery_estimate.h"
#include <cassert>
#include <initializer_list>

int main() {
    battery::Gauge gauge;
    gauge.sample(4800,false); // A wall charger has no enumerated USB host.
    assert(gauge.charger && gauge.lastPercent==-1 && gauge.currentPercent==-1);
    gauge.sample(4010,true); // USB host overrides even a plausible cell voltage.
    assert(gauge.charger && gauge.lastPercent==-1);
    gauge.sample(4010,false);
    assert(!gauge.charger && gauge.currentPercent==-1);
    gauge.sample(4010,false);
    assert(gauge.currentPercent==80 && gauge.lastPercent==80);
    gauge.sample(4900,true);
    assert(gauge.charger && gauge.currentPercent==-1 && gauge.lastPercent==80);
    for (int mv:{0,2799,4300}) {
        gauge.sample(mv,false);
        assert(!gauge.charger && gauge.currentPercent==-1 && gauge.lastPercent==80);
    }
    gauge.sample(3780,false);
    assert(gauge.currentPercent==-1);
    gauge.sample(3780,false);
    assert(gauge.currentPercent==30 && gauge.lastPercent==30);
    for (int mv=2800;mv<=4250;++mv) {
        int p=battery::estimate(mv);
        assert(0<=p && p<=100 && p%10==0 && p>=battery::estimate(mv-1));
    }
    assert(battery::estimate(2800)==0 && battery::estimate(4200)==100);
}
