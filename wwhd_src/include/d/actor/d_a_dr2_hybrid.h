// FORK: a falling ceiling is free between the scripted drop and joint 3.
// DR2 owns the flight. BTD can acknowledge the contact before DR2 closes it.
#pragma once
#include "d/actor/fork_gohma_floor.h"
#include "d/actor/d_a_bmd_btd_hybrid.h"

namespace fork60::gohma {
struct Fall {
    u32 actor, process, target, targetId;
    float y, speed, gravity, halfY, halfSpeed;
    bool contact;

    bool matches(dr2_class* a) const {
        return actor && actor == gabi::ea(a) && process == a->mBsPcId &&
               a->mRockState == DR2_ROCK_FALL && a->mRockPos.y == halfY && a->speed.y == halfSpeed;
    }

    void midpoint(dr2_class* a, fopAc_ac_c* boss, float g, float offset) {
        // A pause can intervene between the two executes. Do not spend
        // another half while the matching closing update is outstanding.
        if (matches(a)) return;
        actor = 0;
        if (!paired() || a->mRockState != DR2_ROCK_FALL || !boss) return;
        auto* body = reinterpret_cast<Dr2Btd*>(boss);
        if (body->mRockHitState) return;
        actor = gabi::ea(a);
        process = a->mBsPcId;
        target = gabi::ea(boss);
        targetId = boss->mBsPcId;
        y = a->mRockPos.y;
        speed = a->speed.y;
        gravity = g;
        // Move before gravity: y(t) = y + v*t + g*t*(t-1)/2.
        halfY = (y + speed * .5f) - g * .125f;
        halfSpeed = speed + g * .5f;
        const float joint = body->mJointPos[3].y + offset;
        contact = halfY < joint;
        if (contact) halfY = joint;
        a->mRockPos.y = halfY;
        a->speed.y = halfSpeed;
        if (contact) forest::rock::publish(target, targetId, a);
    }

    bool acknowledged(dr2_class* a, fopAc_ac_c* boss) const {
        if (!contact || !matches(a) || !boss || target != gabi::ea(boss) ||
            targetId != boss->mBsPcId || reinterpret_cast<Dr2Btd*>(boss)->mRockHitState != 2)
            return false;
        const unsigned stamp = hit_clock::stamp() - 1;
        return forest::rock::due(target, targetId, stamp) && forest::rock::matches(target, a) &&
               wwhd_t60_latch_pending(forest::rock::key(target)+6, stamp);
    }

    bool finish(dr2_class* a, fopAc_ac_c* boss, float g, bool accepted) {
        if (!matches(a)) return false;
        actor = 0;
        // Sum the original interval once without accumulating half-step
        // rounding. A changed force applies only over the remaining half.
        const float dg = g - gravity;
        a->speed.y = (speed + gravity) + dg * .5f;
        if (contact && boss && target == gabi::ea(boss) && targetId == boss->mBsPcId &&
            (accepted || !reinterpret_cast<Dr2Btd*>(boss)->mRockHitState))
            return true;
        a->mRockPos.y = (y + speed) - dg * .125f;
        return false;
    }
};
} // namespace fork60::gohma
