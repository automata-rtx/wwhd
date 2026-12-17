#pragma once
#include <cstring>
#include "d/actor/fork_npc.h"

namespace hybridNpc {
// chkInside advances the area cursor, GetCoHitAc caches the hit actor,
// and getSpeedF consumes the turn scale. Keep those writes and the route
// timers in guest scratch. Only the move command leaves this call.
template<class A, class Preview>
static inline void previewSteering(A* actor, Preview preview, bool chase = true) {
    if (!midpoint() || !ordinary(actor)) return;
    float speed;
    short yaw;
    {
        gabi::Local<A> copy;
        std::memcpy(copy.get(), actor, sizeof(A)); // guest layout, including unions
        const float dt = t60_set_dt(1.0f);
        const bool moving = preview(copy.get());
        t60_set_dt(dt);
        if (!moving) return;
        speed = copy->speedF;
        yaw = copy->current.angle.y;
    } // Release the guest stack space before terrain correction.
    steer(actor, [=] {
        actor->current.angle.y = yaw;
        actor->speedF = speed;
    }, chase);
}

template<class A> static inline bool visitSpeed(A* a, float target) {
    cLib_chaseF(&a->speedF, target, target >= a->speedF ? 1.1f : 2.8f);
    return true;
}

} // namespace hybridNpc
