// FORK: midpoint targeting and motion. Neither path submits an extra
// collider or consumes an unread hit. The original execute owns actions.
#pragma once
#include "d/fork_hybrid.h"
#include "gc_api/f_op/f_op_actor.h"
#include "d/actor/d_a_hookshot.h"
#include <unordered_map>

namespace hybridMolgera {
inline bool middle() {
    return fork60::mode() == 1 && t60::steps() == 2 && t60::dt() == .5f && !t60::tick30();
}

template<class Boss>
inline void targetTip(Boss* b) {
    b->attention_info.position.copy(b->eyePos);
    b->attention_info.position.y += 20.0f;
    b->mTongueSph.mSph.mCenter.copy(b->eyePos);
}

// Follow only the actual equipped returning tip. Leave the chain,
// release, invulnerability and native chase seed to sita_move.
template<class Boss, class Chase>
inline void returning(Boss* b, fopAc_ac_c* link, fopAc_ac_c* owner, float limit, Chase chase) {
    if (!middle() || !link || !owner || !b->mTongueHooked || b->mAction != 3 ||
        (b->mMode != 1 && b->mMode != 2) || b->mDemoMode || b->mTongueRetract ||
        b->mTongueSegLength > limit || !b->mTonguePulledTimer || b->mTongueHitCount >= 3 ||
        b->mTongueNoHitTimer <= 1 ||
        (b->mTongueSph.mObjTg.mRPrm & 1) || owner->mProfName != 0xa9 ||
        owner->mInitState != 2 || owner->mBsPcId != b->mHitOwnerId ||
        owner->mParameters != daHookshot_c::Mode_Return ||
        t60_held(link->mBsPcId) || t60_held(owner->mBsPcId) ||
        // daPy_lk_c::mActorKeepEquip.mActor
        gabi::load<unsigned>(gabi::ea(link)+0x6594) != gabi::ea(owner) ||
        static_cast<daHookshot_c*>(owner)->mChainCnt <= 9) return;
    // procReturn also ends at fewer than ten seven-unit links from the root.
    const auto* root = gabi::at<cXyz>(gabi::ea(link)+0x72f0);
    const auto& p = owner->current.pos;
    const float x = p.x-root->x, y = p.y-root->y, z = p.z-root->z;
    if (x*x + y*y + z*z < 70.f*70.f) return;
    b->eyePos.copy(b->mTongueTipPos);
    chase(&b->eyePos.x, p.x, 1.f, 200.f);
    chase(&b->eyePos.y, p.y, 1.f, 200.f);
    chase(&b->eyePos.z, p.z, 1.f, 200.f);
    targetTip(b);
}

// After release, during the quiet part of sita_hit, the final tip chase
// has zero max step. The sole motion is sita_move's floor correction.
// Leave the filter seed in mTongueTipPos for the closing ground query.
template<class Boss, class Ground, class Chase>
inline void tongue(Boss* b, float reach, Ground ground, Chase chase) {
    if (!middle() || b->mAction != 3 || b->mMode != 2 || b->mDemoMode ||
        b->mTongueHooked || b->mTongueRetract || b->mTongueThrashTimer ||
        b->mTongueTipStepScale != 0 || b->mTonguePulledTimer <= 1 ||
        b->mTongueNoHitTimer || b->mTongueHitShakeTimer || b->mTongueHitCount >= 3 ||
        (b->mTongueSph.mObjTg.mRPrm & 1)) return;
    const float dx = b->current.pos.x - b->mTonguePulledPos.x;
    const float dz = b->current.pos.z - b->mTonguePulledPos.z;
    if (gabi::fmadds(dx, dx, dz*dz) >= reach*reach) return;
    const float y = ground(b->mTongueTipPos);
    if (y == -1.0e9f) return;
    b->eyePos.copy(b->mTongueTipPos);
    chase(&b->eyePos.y, y);
    targetTip(b);
}

// Only sample free flight. Keep the native seed for steering, splash
// crossings, attacks and damage. A hook can take over between turns.
struct Flight {
    unsigned id;
    short frame;
    float x, y, z, vx, vy, vz, mx, my, mz, mvx, mvy, mvz;
};
template<class Larva, class Move, class Floor>
inline void airborne(Larva* a, bool stopped, float bounceGravity, float clearance,
                     float jumpGravity, Move move, Floor floor) {
    static std::unordered_map<unsigned, Flight> flights;
    const unsigned key = gabi::ea(a);
    auto& p = a->current.pos;
    auto& v = a->speed;
    auto it = flights.find(key);
    if (it != flights.end()) {
        const Flight f = it->second;
        flights.erase(it);
        // An actor pause can skip a close. Only recover the seed while
        // this exact instance has spent no intervening action update.
        if (a->mBsPcId == f.id && a->mFrameCounter == f.frame) {
            if (p.x == f.mx && p.y == f.my && p.z == f.mz) {
                p.set(f.x, f.y, f.z);
                a->old.pos.copy(p);
            }
            if (v.x == f.mvx) v.x = f.vx;
            if (v.y == f.mvy) v.y = f.vy;
            if (v.z == f.mvz) v.z = f.vz;
        }
    }
    const bool jump = a->mAction == 0 && (a->mMode == 2 || a->mMode == 3);
    const bool bounce = a->mAction == 2 && a->mMode == 1 && a->mTimers[0] > 1;
    if (!middle() || stopped || (!jump && !bounce) || t60_held(a->mBsPcId) ||
        a->mDeleteRequest || a->mKnockbackDist > .01f ||
        (a->actor_status & fopAcStts_HOOK_CARRY_e) ||
        ((a->mBodySph[0].mObjTg.mRPrm | a->mBodySph[0].mObjAt.mRPrm) & 1) ||
        p.y <= a->mSandY + clearance) return;
    Flight f{a->mBsPcId, a->mFrameCounter, p.x, p.y, p.z, v.x, v.y, v.z};
    float vx = v.x, vz = v.z;
    if (jump) {
        // ug_move uses pos_move(0) in both flight modes. Sample its exact
        // heading and velocity without spending a second turn-rate step.
        const short pitch = a->current.angle.x, yaw = a->current.angle.y;
        const float rate = a->mTurnSpeedRate;
        const float dt = t60_set_dt(1.f);
        v.y = f.vy + jumpGravity;
        move(a, 0);
        t60_set_dt(dt);
        vx = v.x;
        vz = v.z;
        p.set(f.x, f.y, f.z);
        v.set(f.vx, f.vy, f.vz);
        a->current.angle.x = pitch;
        a->current.angle.y = yaw;
        a->mTurnSpeedRate = rate;
    }
    const float mx = p.x + .5f*vx, mz = p.z + .5f*vz;
    // Quadratic through native steps: gravity before (ug_move) or
    // after (hook_chance) displacement gives t*(t +/- 1)/2 at t=1/2.
    const float my = p.y + (.5f*v.y + (jump ? .375f*jumpGravity : -.125f*bounceGravity));
    if (mx*mx + mz*mz > 3800.f*3800.f) return;
    const float h = floor(mx, my, mz);
    if (h == -1.0e9f || my <= h + clearance) return;
    const float mvy = v.y + .5f*(jump ? jumpGravity : bounceGravity);
    f.mx = mx; f.my = my; f.mz = mz;
    f.mvx = vx; f.mvy = mvy; f.mvz = vz;
    flights[key] = f;
    p.set(mx, my, mz);
    v.set(vx, mvy, vz);
}
} // namespace hybridMolgera
