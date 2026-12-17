// FORK: private to d_grass.cpp. The guest still owns all 96 bend slots.
#pragma once
#include "d/fork_hybrid.h"
namespace fork60::grass {
inline bool active() { return mode() == 1 && t60::steps() == 2; }
struct Touch {
    unsigned packet, step;
    bool midRecovery, pushed, bent;
    // Keep recovery ticks on the phase of the last real bend. At most
    // one random no-cut response and one initial push per pair, even
    // when the guest slot allocator failed. Cuts always take priority.
    bool sample(unsigned owner, bool& push, bool& attack, bool noCut, bool hasSlot) {
        const unsigned now = t60_step_counter();
        const bool close = t60::tick30();
        const bool adjacent = packet == owner && now == step + 1;
        if (!adjacent) midRecovery = false;
        packet = owner;
        step = now;
        if (!push && !attack) {
            pushed = bent = false;
            return close != midRecovery;
        }
        const bool repeat = adjacent && close;
        const bool skipPush = repeat && pushed && !hasSlot;
        const bool skipBend = repeat && bent && noCut;
        pushed = push;
        bent = attack && noCut;
        push &= !skipPush;
        attack &= !skipBend;
        if (push || attack) midRecovery = !close;
        return false;
    }
};
static Touch touches[1500];
inline Touch& touch(unsigned packet, unsigned data) {
    const unsigned offset = data - packet - 0x9c;
    if (packet && offset % 0x44 == 0 && offset / 0x44 < 1500) return touches[offset / 0x44];
    // A detached node cannot inherit or retain another plant's history.
    static Touch detached;
    detached = {};
    return detached;
}
inline bool resetSound(unsigned packet) {
    static unsigned previous, step;
    const bool reset = !active() || !t60::tick30() || previous != packet || step + 1 != t60_step_counter();
    previous = active() ? packet : 0;
    step = t60_step_counter();
    return reset;
}
} // namespace fork60::grass
