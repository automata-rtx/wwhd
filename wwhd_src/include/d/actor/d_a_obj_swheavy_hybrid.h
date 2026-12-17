// FORK: pressure, spring and collision of an Iron Boots switch.
#pragma once
#include "d/actor/fork_pressure.h"

namespace hybridPuzzle {
struct Plate : Spring {
    using Actor = daObjSwheavy::Act_c;

    void advance(Actor* a, const daObjSwheavy::Attr_c* p) {
        // rideCB can run before or after this actor. Its guest flags
        // already accumulate to the next read. Only dt=1 riders own two.
        extend(a->mRiding,a->mHeavyRiding,[](fopAc_ac_c* rider) {
            return reinterpret_cast<SwheavyPlayer*>(rider)->mEquipFlags & 0x02000000;
        });
        bool light = mini.sample(a->mRiding, p->mMiniPushDelay, a->mMiniPushTimer, a->mMiniPushFlg);
        bool boots = heavy.sample(a->mHeavyRiding, p->mPushDelay, a->mPushTimer, a->mPushFlg);
        const unsigned mode = a->mMode;
        const bool stable = mode == 0 || mode == 2;
        const bool continuous = half && midX == a->mCurHFrac && midV == a->mVSpeed && goal == a->mTargetHFrac;
        if (stable) {
            if (retry) {
                a->mTopAimTimer = aimTimer;
                a->mTopAimReqHFrac = aim;
                if (mode == 2) a->mTargetHFrac = 0.f;
                retry = false;
            }
            aimTimer = a->mTopAimTimer;
            aim = a->mTopAimReqHFrac;
            const bool miniFlag = a->mMiniPushFlg, pushFlag = a->mPushFlg;
            a->mMiniPushFlg = light;
            a->mPushFlg = boots;
            if (mode == 0) a->mode_upper();
            else a->mode_lower();
            a->mMiniPushFlg = miniFlag;
            a->mPushFlg = pushFlag;
        }
        if (continuous && goal == a->mTargetHFrac) {
            // Reproduce the original rounded spring step and its pre-move
            // threshold read. A new force or impulse starts at the live pose.
            half = false;
            a->mCurHFrac = x;
            a->mVSpeed = v;
            if (mode == 1) a->mode_u_l();
            if (mode == 3) a->mode_l_u();
        } else {
            midpoint(a, a->mVSpeed, p->mVSpeedDecay, p->mVSpring);
        }
        a->calc_top_pos();
        const bool required = p->mFlags & Actor::FLAG_REQ_HEAVY;
        const bool pressing = a->mMiniPushFlg && (!required || a->mPushFlg);
        if (stable && mode != a->mMode && pressing != (light && (!required || boots))) {
            // No switch or sound is emitted by the initializers. Keep the
            // physical half stroke but recheck eligibility before latching.
            a->mMode = mode;
            a->mChangingState = 0;
            retry = true;
        }
    }
};

static inline Plate* plateClock(daObjSwheavy::Act_c* a, const daObjSwheavy::Attr_c* p) {
    // Only split a spring with a real, nonsingular principal half step.
    const double d = 1.0 - float(p->mVSpeedDecay);
    if (!(d >= 0.0 && 1.0 + d - d*float(p->mVSpring) + 2.0*__builtin_sqrt(d) > 0.0))
        return nullptr;
    return history<Plate>(a);
}
} // namespace hybridPuzzle
