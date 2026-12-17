// FORK: normal ground locomotion only. The two player ranges share one
// command interval. Nothing survives a skipped step or a different actor.
#pragma once
#include "d/actor/d_a_player_contact_hybrid.h"
#include "d/actor/d_a_player_heading_t60.h"

namespace hybridLink {
struct Walk {
    struct State {
        float speed;
        s16 yaw, shape;
        template<class L> static State read(L* p) {
            return {p->mNormalSpeed, p->current.angle.y, p->shape_angle.y};
        }
        template<class L> void write(L* p) const {
            p->mNormalSpeed = speed;
            p->current.angle.y = yaw;
            p->shape_angle.y = shape;
        }
        bool operator==(const State&) const = default;
    };
    const void* player;
    u32 id, stamp;
    float stick;
    s16 target;
    State sample, end;
    bool partial, entry;

    template<class L> bool recent(L* p, u32 age) const {
        return split() && player == p && t60_step_counter() - stamp == age &&
               id == p->mBsPcId;
    }
    template<class L> bool matches(L* p, u32 age) const {
        return recent(p, age) && sample == State::read(p);
    }
    template<class L> bool eligible(L* p) const {
        return split() && !p->mDemo.mDemoType && !p->mActorKeepGrab.mActor &&
               !(p->mNoResetFlg0 & 0x80001000u) && p->mCurrAttributeCode != 15 &&
               p->mGrabItemOffsetY >= 0 && p->mMaxNormalSpeed == 17 &&
               (p->mAcch.m_flags & (obstruction | dBgS_Acch::GROUND_HIT)) == dBgS_Acch::GROUND_HIT &&
               !p->checkHeavyStateOn() && !p->getSlidePolygon();
    }

    // The native rule chooses a bounded change once per original interval,
    // including the cosine AFTER steering, the speed threshold and shape
    // snap. Divide that change, not the target. A new command starts a new
    // interval from the actual halfway state, including across angle wrap.
    template<class L> void advance(L* p) {
        const State start = State::read(p);
        const bool resume = !t60::first_step() && matches(p, 1) &&
                            stick == p->mStickDistance && (stick <= .05f || target == p->mMoveTargetAngleY);
        if (resume) {
            sample = end;
            sample.write(p);
        } else {
            const float dt = t60_set_dt(1);
            p->setSpeedAndAngleNormal(0xBB8);
            t60_set_dt(dt);
            end = State::read(p);
            sample = {(start.speed + end.speed) * .5f,
                      (s16)(start.yaw + (s16)(end.yaw - start.yaw) / 2),
                      (s16)(start.shape + (s16)(end.shape - start.shape) / 2)};
            sample.write(p);
            if (t60::first_step()) lkT60_headingNote(start.yaw, end.yaw);
        }
        player = p;
        id = p->mBsPcId;
        stamp = t60_step_counter();
        stick = p->mStickDistance;
        target = p->mMoveTargetAngleY;
        partial = !resume;
        entry = p->mCurProc == 4;
    }
};
// The fast build can localize hidden definitions separately. Keep the
// command and the call into setSpeedAndAngleNormal in range 04b.
#if defined(GABI_GAME_BUILD) && GABI_T60
extern "C" __attribute__((visibility("default"))) Walk* wwhd_fork_walk();
extern "C" __attribute__((visibility("default"))) void wwhd_fork_walk_entry(daPy_lk_c*);
#else
inline Walk* wwhd_fork_walk() { static Walk unused{}; return &unused; }
inline void wwhd_fork_walk_entry(daPy_lk_c*) {}
#endif
} // namespace hybridLink
