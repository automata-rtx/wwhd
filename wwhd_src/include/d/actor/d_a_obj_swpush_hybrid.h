#pragma once
#include "d/actor/fork_pressure.h"

namespace hybridPuzzle {
struct Push : Spring {
    using Actor = daObjSwpush::Act_c;
    bool debounceHalf, vibHalf, demoHalf, preview;
    unsigned demoMode;

    void report(Actor* a, fopAc_ac_c* rider, unsigned riding, bool boots) {
        if (ride(rider,riding,boots)) return;
        a->mRidingMode = riding;
        if (boots) a->mHeavyRiding = 1;
    }

    bool demoDue(unsigned mode) {
        if (demoMode != mode) demoHalf = false;
        demoMode = mode;
        demoHalf = !demoHalf;
        return !demoHalf;
    }

    void advance(Actor* a, const daObjSwpush::Attr_c& p) {
        extend(a->mRidingMode,a->mHeavyRiding,[](fopAc_ac_c* rider) {
            return reinterpret_cast<swpushHD::PlayerStatus*>(rider)->mPlayerStatus & 0x02000000;
        });
        if (a->mVibTimer && !(vibHalf = !vibHalf)) --a->mVibTimer;

        const int delay = a->mMiniPushFlg && a->mRidingMode == 2 ?
            p.mMiniPushDelay2 : p.mMiniPushDelay1;
        const bool light = mini.sample(a->mRidingMode,delay,a->mMiniPushTimer,a->mMiniPushFlg);
        const bool boots = heavy.sample(a->mHeavyRiding,p.mPushDelay,a->mPushTimer,a->mPushFlg);
        const unsigned mode = a->mMode;
        const bool required = p.mFlags & daObjSwpush::FLAG_REQ_HEAVY;
        const bool pressed = a->mMiniPushFlg && (!required || a->mPushFlg);
        const bool stable = mode == Actor::MODE_UPPER || mode == Actor::MODE_LOWER;
        const bool continuous = half && midX == a->mCurHFrac && midV == a->mSpeed;
        if (stable) {
            if (retry) {
                a->mTopAimTimer = aimTimer;
                a->mTopAimReqHFrac = aim;
                if (mode == Actor::MODE_LOWER) a->mTargetHFrac = 0.f;
                retry = false;
            }
            aimTimer = a->mTopAimTimer;
            aim = a->mTopAimReqHFrac;
            const bool miniFlag = a->mMiniPushFlg, pushFlag = a->mPushFlg;
            a->mMiniPushFlg = light;
            a->mPushFlg = boots;
            preview = pressed != (light && (!required || boots));
            const int debounce = a->mDebounceTimer;
            if (mode == Actor::MODE_UPPER) {
                a->mode_upper();
                if (debounce > 0 && (debounceHalf = !debounceHalf))
                    a->mDebounceTimer = debounce;
                if (debounce <= 0) debounceHalf = false;
            } else a->mode_lower();
            a->mMiniPushFlg = miniFlag;
            a->mPushFlg = pushFlag;
        }
        // mode_u_l_init re-applies the initial speed on confirmation.
        // Finish the original stroke only if the force stayed the same.
        if (continuous && goal == a->mTargetHFrac &&
            (a->mSpeed == midV || (stable && a->mMode == Actor::MODE_U_L))) {
            half = false;
            a->mCurHFrac = x;
            a->mSpeed = v;
            if (mode == Actor::MODE_U_L) a->mode_u_l();
            if (mode == Actor::MODE_L_U) a->mode_l_u();
        } else midpoint(a,a->mSpeed,p.mSpeedDecay,p.mSpring);
        a->calc_top_pos();
        if (stable && preview && mode != unsigned(a->mMode)) {
            a->mMode = mode;
            a->mChangingState = 0;
            retry = true;
        }
        preview = false;
    }
};
static inline Push* pushClock(daObjSwpush::Act_c* a) {
    return pair() && unsigned(a->mType)<4 ? history<Push>(a) : nullptr;
}
} // namespace hybridPuzzle
