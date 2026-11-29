#pragma once

namespace battery {
// Typical single-cell Li-ion open-circuit curve, rounded to mV, at 10% intervals.
// Analog Devices AN4189, as tabulated in Zephyr's dt-bindings/battery/battery.h.
// The board measures a loaded supply rail, so display coarse estimates.
inline int estimate(int mv) {
    constexpr int curve[]={3306,3687,3741,3775,3793,3821,3884,3945,4008,4086,4177};
    for (int i=0;i<10;++i) {
        if (2*mv < curve[i]+curve[i+1]) return i*10;
    }
    return 100;
}

struct Gauge {
    bool charger=false;
    int lastPercent=-1;
    int currentPercent=-1;
    int filteredMv=0;

    void sample(int railMv,bool usbHost) {
        charger=usbHost || railMv>4350;
        if (charger || railMv<2800 || railMv>4250) {
            currentPercent=-1;
            filteredMv=0;
            return;
        }
        // Wait for a second cell-range reading after unplugging. Never mix USB into the filter.
        if (filteredMv==0) {
            filteredMv=railMv;
            return;
        }
        filteredMv=(filteredMv+railMv+1)/2;
        currentPercent=estimate(filteredMv);
        lastPercent=currentPercent;
    }
};
}
