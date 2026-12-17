// FORK: tree and bush attacks use the physical list. Only the closing
// query writes native body pushes. Paired bodies receive separate installments.
#pragma once
#include "d/fork_hybrid.h"
namespace fork60::plants {
inline bool active() { return mode() == 1 && t60::steps() == 2; }
inline bool midpoint() { return active() && !t60::tick30(); }
inline unsigned flags() { return midpoint() ? 1 : 19; }

// A cut starts its own pair, including when the first half is on tick30.
// Only restore an unchanged preview belonging to this slot and update.
struct Half {
    unsigned address, step;
    bool follows(unsigned slot) const {
        return address && address == slot && step + 1 == t60_step_counter();
    }
    void begin(unsigned slot) { address = slot; step = t60_step_counter(); }
    void clear() { address = 0; }
};

// WorkCo can call Link's setCollisionMode. A sustained overlap gets one
// callback per original interval. A different rider still gets its own.
inline bool react(unsigned slot, unsigned root, unsigned actor, unsigned process) {
    struct Contact { Half half; unsigned actor, process; };
    static Contact contacts[64]{};
    if (slot >= 64) return true;
    auto& c = contacts[slot];
    if (midpoint()) {
        c.half.begin(root);
        c.actor = actor;
        c.process = process;
        return true;
    }
    return !c.half.follows(root) || c.actor != actor || c.process != process;
}

// Timer checks before contact (bush) and after it (flower) use different
// first decrements. Both must allow the next effect only after 2*N steps.
struct Timer {
    Half last;
    bool due;
    void start(unsigned owner, bool afterContact) {
        last.begin(owner);
        due = afterContact;
    }
    bool count(unsigned owner) {
        if (last.address == owner && last.step == t60_step_counter()) return false;
        const bool tick = last.follows(owner) ? due : t60::tick30();
        last.begin(owner);
        due = !tick;
        return tick;
    }
};
} // namespace fork60::plants
