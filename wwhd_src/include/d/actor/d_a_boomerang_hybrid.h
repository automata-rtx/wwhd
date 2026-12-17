// FORK: one steering impulse, two sweeps. Link owns one boomerang.
#pragma once
#include "d/actor/d_a_projectile_hybrid.h"
#include "d/fork_projectile.h"

namespace hybridBoom {
struct Flight {
    u32 actor, id, frame;
    struct Point { float x, y, z; };
    Point start, mid, end;
    s16 yaw, pitch;
    float speed;
    bool blocked, returning, catchDue;

    bool paired(daBoomerang_c* a) const {
        return t60::tick30() && actor == gabi::ea(a) && id == a->mBsPcId &&
               frame == t60c::frameTag();
    }

    bool continuous(daBoomerang_c* a) const {
        const auto& p = a->current.pos;
        // A teleport or external turn invalidates the old
        // chord too. Never attack across a discontinuity.
        return mid.x == p.x && mid.y == p.y && mid.z == p.z &&
               yaw == a->current.angle.y && pitch == a->current.angle.x &&
               speed == a->speedF && returning == bool(a->mIsReturning);
    }

    void first(daBoomerang_c* a, float nextX, float nextY, float nextZ, float horizontal,
               float sinYaw, float sinPitch, float cosYaw, bool pendingCatch) {
        actor = gabi::ea(a);
        id = a->mBsPcId;
        frame = t60c::frameTag();
        start = {a->old.pos.x, a->old.pos.y, a->old.pos.z};
        end = {nextX, nextY, nextZ};
        speed = a->speedF;
        catchDue = pendingCatch;
        // Same multiply-add order as the full step. The endpoint remains
        // private until the first terrain sweep and the resume checks pass.
        auto& p = a->current.pos;
        p.set(gabi::fmadds(.5f * horizontal, sinYaw, p.x),
              -gabi::fmadds(.5f * speed, sinPitch, -p.y),
              gabi::fmadds(.5f * horizontal, cosYaw, p.z));
        blocked = false;
        if (!a->mIsReturning) {
            a->checkBgHit(&a->old.pos, &a->current.pos);
            blocked = a->mIsReturning;
        }
        returning = a->mIsReturning;
        yaw = a->current.angle.y;
        pitch = a->current.angle.x;
        mid = {p.x, p.y, p.z};
    }

    void second(daBoomerang_c* a) {
        // checkBgHit already reversed yaw and reset locks on a first-half
        // impact. Keep the capsule up to the wall and steer home next tick.
        if (blocked) return;
        // The closing Move replaces the preceding attack result. Consume
        // a short lock hit or shield here, before publishing another arc.
        if (!returning && boomerang_checkAttackHit(&a->mCps)) {
            const unsigned index = a->mCurLockIdx;
            if (index < a->mLockCnt && index < 5 && a->mLockActors[index].v &&
                boomerang_getHitActor(&a->mCps.mGObjAt) == a->mLockActors[index].v) {
                a->mJustHit = 1;
                a->mLockActors[index].v = 0;
                a->mLockActorIDs[index] = fpcM_ERROR_PROCESS_ID_e;
                a->mCurLockIdx = index + 1;
                a->mFreeFlyOut = 0;
            }
            if ((a->mCps.mGObjAt.mRPrm & 1) || (!a->mFreeFlyOut && a->mCurLockIdx >= a->mLockCnt)) {
                a->mIsReturning = 1;
                a->mJustHit = 1;
                a->resetLockActor();
                a->mCancelFlg = 0;
                a->mFreeFlyOut = 0;
                blocked = true;
                return;
            }
        }
        a->current.pos.set(end.x, end.y, end.z);
        if (!returning) a->checkBgHit(&a->old.pos, &a->current.pos);
        // Link can cancel after the heading was chosen. Consume that
        // request before the next steering impulse, without losing a wall.
        if (!a->mIsReturning && a->mCancelFlg) {
            a->mIsReturning = 1;
            a->mJustHit = 1;
            a->resetLockActor();
            a->mCancelFlg = 0;
            a->mFreeFlyOut = 0;
        }
    }
};
static Flight flight;
} // namespace hybridBoom
