#include "../firmware/Companion/party_ballot.h"
#include <cassert>
#include <cstdio>
#include <cstring>

int main(int argc, char **argv) {
    const bool emit = argc == 2 && std::strcmp(argv[1], "--cases") == 0;
    unsigned cases = 0;
    for (unsigned seats = 2; seats <= 8; ++seats) {
        const unsigned roster = (1u << seats) - 1;
        for (unsigned target = 0; target < seats; ++target) {
            for (unsigned proposer = 0; proposer < seats; ++proposer) {
                auto initial = party::RemovalBallot::propose(roster, 42, proposer, target);
                if (proposer == target) { assert(!initial.passed(42)); continue; }
                assert(initial.passed(42) == (seats == 2));
                for (unsigned mask = 0; mask <= roster; ++mask) {
                    auto ballot = initial;
                    int voters = 1;
                    for (unsigned v = 0; v < seats; ++v) {
                        if (!(mask & (1u << v))) continue;
                        assert(ballot.approve(42, v) == (v != target));
                        ballot.approve(42, v);
                        if (v != proposer && v != target) ++voters;
                    }
                    assert(ballot.passed(42) == (voters >= int((seats-1)/2 + 1)));
                    assert(!ballot.approve(43, proposer) && !ballot.passed(43));
                    if (emit) std::printf("%u %u %u %u %d\n", seats, target, proposer, mask, ballot.passed(42));
                    ++cases;
                }
            }
        }
    }
    if (!emit) std::printf("%u removal ballots passed, 2–8 seats\n", cases);
}
