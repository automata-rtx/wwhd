/* d_a_swhit0_t60.h (WWHD, true 60 build, 2026-11-22): d_a_swhit0.cpp on a general step length
 * (dt = 1/N). Decomp build only. Separate file:
 *the actor's source keeps thin calls.
 *
 * The hit switch (SW_HIT0): its frame decides from switches / event state / Link and plays its animations and effects. Whole
 * form (the whole-frame form rule + addendum, d/t60_objw.h): the execute runs once per 30 Hz frame on the tick30 step at dt 1 from
 * the frame-start state; the earlier steps change no logic state and are picture steps (frame interpolation: the model drawn
 * between its frame ends). dt 1: the original. Negative control: T60C_NEGCTRL. */
#pragma once
#include "d/t60_objw.h"
#include "d/actor/fork_puzzle.h"

namespace hybridPuzzle {
// Keep integer timers in original frames. Each advances on the phase
// that started it: a midpoint hit must not lose a half-frame at tick30.
// Another strike can play a sound without restarting the on duration.
struct Crystal {
    bool hitMid, activationMid;

    bool hitDue() const { return hitMid == t60::first_step(); }
};

static inline Crystal* clockFor(daSwhit0_c* actor) {
    return pair() ? history<Crystal>(actor) : nullptr;
}

static inline void struck(daSwhit0_c* actor) {
    if (auto* clock = clockFor(actor)) {
        clock->hitMid = t60::first_step();
        if (actor->mState == OFF_WAIT) clock->activationMid = clock->hitMid;
    }
}

static inline bool actionDue(daSwhit0_c* actor) {
    if (auto* clock = clockFor(actor)) {
        // OFF_WAIT has no clock other than checkHit's own cooldown.
        if (actor->mState == OFF_WAIT || clock->activationMid == t60::first_step()) return true;
        if ((actor->mState == ON_WAIT || actor->mState == ON_TIMER) && actor->checkHit())
            fopAcM_seStart(actor, JA_SE_OBJ_COL_SWC_NSTONE, 0);
        return false;
    }
    return true;
}
}
