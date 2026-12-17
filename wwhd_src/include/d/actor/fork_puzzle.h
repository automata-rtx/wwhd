// FORK: host-only state for successive physical samples of a puzzle actor.
#pragma once
#include "d/fork_hybrid.h"

namespace hybridPuzzle {
inline bool pair() {
    return t60::steps() == 2 && fork60::mode() == 1;
}

// Keep the last sample only across adjacent executes of the same process.
// Never displace another active actor. Without history keep point tests and
// the original timer cadence. Each state type belongs to one actor unit.
template<class State, class Actor> static State* history(Actor* actor) {
    struct Entry {
        Actor* actor;
        unsigned id, step;
        State state;
    };
    static Entry slots[1024];
    const unsigned id = actor->mBsPcId, now = t60_step_counter();
    Entry* freeSlot = nullptr;
    for (unsigned i = 0; i < 1024; ++i) {
        Entry& e = slots[(id + i) % 1024];
        if (!e.actor) {
            if (!freeSlot) freeSlot = &e;
            break;
        }
        if (now - e.step > 1) {
            if (!freeSlot) freeSlot = &e;
        } else if (e.actor == actor && e.id == id) {
            e.step = now;
            return &e.state;
        }
    }
    if (!freeSlot) return nullptr;
    *freeSlot = {actor, id, now, {}};
    return &freeSlot->state;
}

// A room reload can recycle both address and process number.
template<class State, class Actor> static void reset(Actor* actor) {
    if (fork60::enabled()) {
        if (auto* state = history<State>(actor)) *state = {};
    }
}
} // namespace hybridPuzzle
