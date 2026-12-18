// FORK: physical half steps for supported rigid carriers.
#pragma once
#include "d/fork_hybrid.h"
#include "d/fork_passengers.h"
#include "d/t60_whole.h"

namespace fork60::surface {
enum class Change { Transform, Registration };
struct Step {
    bool split = false;
    bool held = false;
    float previous = 1.f;

    template<class A>
    Step(A* actor, bool supported, Change change = Change::Transform) {
        if (!supported || !enabled() || !step() || t60::dt() != .5f || t60::steps() != 2)
            return;
        // Only defer for a held Link on this carrier. Retire the whole
        // marker even in that case so the one-frame hold can expire.
        const unsigned riders = passengers::state(gabi::ea(actor), actor->mBsPcId);
        // Adding or dropping a fixed floor carries nobody. A slower rider
        // needs no transform history to see the updated registry.
        if (change == Change::Transform && riders == passengers::Mixed)
            return;
        held = riders == passengers::PlayerHeld;
        split = true;
        // Let the existing Guard see dt 1. Do not schedule a picture or
        // record whole-frame carry when the mesh has its own midpoint.
        previous = t60_set_dt(1.f);
        if (t60::tick30()) {
            t60py_swap_begin();
        } else {
            // Retire this actor's persistent marker after an F1 switch or
            // a compatible 30 Hz state. The next whole Guard sets it again.
            const u32 address = gabi::ea(actor);
            wwhd_t60_latch_set(t60wc::keyWhole(address), ~u32(actor->mBsPcId));
        }
    }
    ~Step() {
        if (split) {
            if (t60::tick30())
                t60py_swap_end();
            t60_set_dt(previous);
        }
    }
    bool midpoint() const { return split && !t60::tick30(); }
};

template<class Wheel>
bool running(Wheel* a) {
    if (!enabled() || a->mRotState != 1 || a->mEventState != 0)
        return false;
    for (int i = 0; i < 6; ++i)
        if (!a->mpBgW[i] || !a->mpBgW[i]->ChkUsed())
            return false;
    return true;
}

template<class Wheel>
void wheelMidpoint(Wheel* a) {
    const s16 angle = a->mRotAngle, wave = a->mGondolaWaveAngle, timer = a->mGondolaWaveTimer;
    // The outgoing speed is applied BEFORE rot_mng accelerates. Evaluate
    // the original arc and counterrotation independently for each background.
    a->mRotAngle = s16(angle + s16(a->mRotSpeed) / 2);
    a->mGondolaWaveTimer = s16(timer - 250);
    a->angle_mng(); // +500, half a cycle increment from the saved timer
    for (int i = 0; i < 6; ++i) {
        a->set_mtx(i);
        a->mpBgW[i]->Move();
    }
    // The side cylinders use mMtx, but the hanging points rebuild their
    // own rotation. Register both before restoring the decision state.
    a->set_collision();
    a->mRotAngle = angle;
    a->mGondolaWaveAngle = wave;
    a->mGondolaWaveTimer = timer;
}
} // namespace fork60::surface
