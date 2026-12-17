// FORK: the closing Run restores the camera, then runs at dt=1. Only a
// physical half step and its immediate closing Run may exchange samples.
#pragma once
#include "d/d_camera.h"
#include "d/d_camera_key_t60.h"
#include "d/fork_hybrid.h"

namespace hybridCamera {
inline bool automatic(u32 alg) { return alg == 1 || alg == 2 || alg == 8; }
inline bool pair() {
    return t60::steps() == 2 && fork60::mode() == 1 &&
           ((t60::first_step() && !t60::tick30() && t60::dt() == .5f) ||
            (!t60::first_step() && t60::tick30() && t60::dt() == 1.f));
}

// PerCam supplies the generation. Check the body and actor IDs as well:
// a new target can occupy the same address without a camera style change.
struct Sample {
    u32 step, body, player, target;
    s32 type, mode, style;
    bool valid;

    bool matches(dCamera_c* c, fopAc_ac_c* actor) const {
        return valid && step + 1 == t60_step_counter() && body == gabi::ea(c) &&
               type == c->mCurType && mode == c->mCurMode && style == c->mCurStyle &&
               c->mpPlayerActor.get() && player == c->mpPlayerActor->mBsPcId.get() &&
               target == (actor ? actor->mBsPcId.get() : 0xFFFFFFFFu);
    }
    void record(dCamera_c* c, fopAc_ac_c* actor) {
        step = t60_step_counter();
        body = gabi::ea(c);
        type = c->mCurType;
        mode = c->mCurMode;
        style = c->mCurStyle;
        valid = c->mpPlayerActor.get() != nullptr;
        if (valid) player = c->mpPlayerActor->mBsPcId.get();
        target = actor ? actor->mBsPcId.get() : 0xFFFFFFFFu;
    }
};

// For a linear target, split x += r*(target-x) into two equal
// exponential chases. With s=sqrt(1-r), the lead on each half's target
// displacement is s/(1+s) (camChaseLead at dt=.5). No future geometry
// is queried. Keep the original single rounded add at the shared time.
struct Centre {
    Sample end;
    f32 x, y, z;
    static f32 lead(f32 r) {
        if (!(r > 0 && r < 1)) return 0;
        const double s = __builtin_sqrt(1.0 - r);
        return (f32)(s / (1 + s));
    }
    void track(dCamera_c* c, fopAc_ac_c* actor, const cXyz& goal, cXyz& delta, f32 rx, f32 ry) {
        if (!pair()) return;
        if (t60::tick30()) {
            end.record(c, actor);
            x = goal.x;
            y = goal.y;
            z = goal.z;
        } else if (end.matches(c, actor) && c->mCurStyleTimer && c->mCurModeTimer) {
            delta.x += lead(rx) * (goal.x - x);
            delta.y += lead(ry) * (goal.y - y);
            delta.z += lead(rx) * (goal.z - z);
        }
    }
};
} // namespace hybridCamera
