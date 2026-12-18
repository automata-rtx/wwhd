// FORK: one free surface stroke. Keep the native stroke phase and full
// turn for its direction, but spend only the time since the last command.
#pragma once
#include "d/actor/d_a_player_terrain_hybrid.h"

namespace hybridLink {
struct Swim {
    const void* player;
    u32 id, stamp; // last live stroke, excluding frozen actor updates
    float stick, start, end;
    s16 target, yaw, shape, midYaw, midShape;
    bool partial;

    template<class L> bool recent(L* p, unsigned age) const {
        return split() && player == p && p->mBsPcId == id && fork60::hit_clock::stamp() - stamp == age;
    }
    template<class L> bool eligible(L* p) const {
        return split() && ordinary(p) && (p->mNoResetFlg0 & 0x100) &&
               (p->mCurProc == 0x36 || p->mCurProc == 0x37) && p->mStickDistance > .05f &&
               !(p->mAcch.m_flags & (dBgS_Acch::GROUND_HIT | dBgS_Acch::WALL_HIT |
                                     dBgS_Acch::LINE_CHECK_HIT | dBgS_Acch::ROOF_HIT));
    }
    template<class L> void advance(L* p) {
        // A backwards snap also ends both tails. Never run it twice, or
        // reinterpret the second half of that snap as forward acceleration.
        const float before = p->mNormalSpeed;
        // A late command ends on the next opening step. The scheduler
        // boundary alone never starts the next acceleration.
        if (partial && p->mCurProc == 0x37 && recent(p, 1) && stick == p->mStickDistance &&
            target == p->mMoveTargetAngleY && midYaw == p->current.angle.y &&
            midShape == p->shape_angle.y && before == (start + end) * .5f) {
            p->current.angle.y = yaw;
            p->shape_angle.y = shape;
            p->mNormalSpeed = end;
            partial = false;
            stamp = fork60::hit_clock::stamp();
            return;
        }
        const s16 oldYaw = p->current.angle.y, oldShape = p->shape_angle.y;
        const bool snap = p->getDirectionFromShapeAngle() == 1; // DIR_BACKWARD
        const float dt = t60_set_dt(1.f);
        p->setSpeedAndAngleSwim();
        t60_set_dt(dt);
        *this = {p, p->mBsPcId, fork60::hit_clock::stamp(), p->mStickDistance, before,
                 p->mNormalSpeed, p->mMoveTargetAngleY, p->current.angle.y, p->shape_angle.y,
                 p->current.angle.y, p->shape_angle.y, true};
        if (!snap) {
            midYaw = oldYaw + (s16)(yaw - oldYaw) / 2;
            midShape = oldShape + (s16)(shape - oldShape) / 2;
            p->current.angle.y = midYaw;
            p->shape_angle.y = midShape;
        }
    }
};
#if defined(GABI_GAME_BUILD) && GABI_T60
extern "C" __attribute__((visibility("default"))) Swim* wwhd_fork_swim();
#else
inline Swim* wwhd_fork_swim() { static Swim unused{}; return &unused; }
#endif
} // namespace hybridLink
