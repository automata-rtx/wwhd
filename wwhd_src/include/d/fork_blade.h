// FORK: Link's actual sword poses. Only validated two-step receivers join
// the first Move. Other receivers keep the full sweep at the second Move.
#pragma once
#include "d/fork_hybrid.h"

namespace fork60::blade {
inline bool active() { return mode() == 1 && t60::steps() == 2; }
// The Skull Hammer uses the same three cut capsules. Its own reach is
// already built by setSwordAtCollision, without the sword's scale.
inline bool hammer(unsigned item) { return item == 0x33; }

// Orca's lesson still runs once per frame.
// Only expose an existing target to a sword. Don't clear an unread hit,
// register a second push or spend another tick of the effect cooldown.
template<class Shape, class Submit>
inline void swordTarget(Shape& guard, unsigned id, Submit submit) {
    if (!(guard.mObjTg.mSPrm & 1) || (guard.mObjTg.mRPrm & 1)) return;
    const auto address = gabi::ea(&guard);
    wwhd_t60_latch_set(address + 1, t60_step_counter());
    wwhd_t60_latch_set(address + 2, id);
    const unsigned at = guard.mObjAt.mSPrm, co = guard.mObjCo.mSPrm;
    guard.mObjAt.mSPrm = at & ~1u;
    guard.mObjCo.mSPrm = co & ~1u;
    submit(&guard);
    guard.mObjAt.mSPrm = at;
    guard.mObjCo.mSPrm = co;
}

template<class Cylinder, class Submit>
inline void lessonGuard(Cylinder& guard, unsigned id, Submit submit) {
    swordTarget(guard, id, submit);
}

inline bool submitted(unsigned guard, unsigned id) {
    return wwhd_t60_latch_pending(guard + 1, t60_step_counter() - unsigned(t60::tick30())) &&
           wwhd_t60_latch_pending(guard + 2, id);
}

// Fast decomp units have private statics. Share just the registration tag
// through the port latch, keyed by reserved bytes inside the attack object.
// Bottle catches and other reuses of the same capsules never publish here.
inline void mark(unsigned base, bool start, bool extra) {
    const unsigned step = t60_step_counter();
    wwhd_t60_latch_set(base + 1, step);
    if (start) wwhd_t60_latch_set(base + 2, step);
    if (extra) wwhd_t60_latch_set(base + 3, step);
}
} // namespace fork60::blade
