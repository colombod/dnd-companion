#pragma once
#include <cstdint>

namespace party {
// Slots are assigned by the authenticated roster. Any membership change
// advances its revision before slots can be reused. Eight seats include the DM.
struct RemovalBallot {
    uint32_t revision;
    uint8_t eligible, yes;

    static RemovalBallot propose(uint8_t roster, uint32_t revision,
                                 unsigned proposer, unsigned subject) {
        if (subject >= 8 || proposer >= 8 || proposer == subject ||
            !(roster & (1u << subject)) || !(roster & (1u << proposer)))
            return {revision, 0, 0};
        return {revision, uint8_t(roster & ~(1u << subject)), uint8_t(1u << proposer)};
    }

    bool approve(uint32_t currentRevision, unsigned voter) {
        if (currentRevision != revision || voter >= 8 || !(eligible & (1u << voter)))
            return false;
        yes |= uint8_t(1u << voter);
        return true;
    }

    bool passed(uint32_t currentRevision) const {
        return currentRevision == revision && 2 * __builtin_popcount(yes & eligible) >
                                               __builtin_popcount(eligible);
    }
};
}
