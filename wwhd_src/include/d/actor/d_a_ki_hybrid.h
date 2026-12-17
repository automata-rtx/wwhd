// Hybrid Keese. This table belongs only to daKi_Execute's unit.
// Only the closing dispatch may spend a roll, join a group or change paths.
#pragma once
#include <algorithm>
#include "d/actor/fork_keese.h"
#include "d/actor/fork_enemy_attack.h"
#include "d/fork_contact.h"

namespace fork60::keese {
enum class Route {
    Whole, Hit, Wait, Settle, Wander, Retarget, Path, Home,
    Lunge, Retreat, Circle, Reserve, Pursuit, Flame, Rise, Knock
};

inline bool available(ki_class* k) {
    // enemy_ice initializes 0 -> 1, idles in 1 and returns there on thaw.
    // A burn owns its separate joint sphere and clock after model setup.
    // Neither the active burn nor the fire variant supplies flight motion.
    if (l_kiHIO.mDebugPause || k->mVanish || k->mAppearSwitch ||
        k->mEnemyIce.mFreezeDuration || k->mEnemyIce.mLightShrinkTimer || k->mEnemyIce.mMode != 1 ||
        k->mEnemyFire.mFireDuration || (k->mEnemyFire.mMode != 0 && k->mEnemyFire.mMode != 1))
        return false;
    return !k->mNoHitTimer || (k->mAction == ki_class::ACT_DAMAGE_MOVE_e && !k->mCurrKiPathIndex &&
                              k->mBehaviorType == 1 && k->mNoHitTimer > 1);
}

inline Route route(ki_class* k) {
    if (!available(k)) return Route::Whole;
    const int action = k->mAction, behavior = k->mBehaviorType;
    if (action == ki_class::ACT_DAMAGE_MOVE_e && !k->mCurrKiPathIndex && behavior == 1 &&
        k->mNoHitTimer > 1 && k->mKnockbackSpeed > .1f && !k->mAcch.ChkWallHit())
        return Route::Knock;
    if (action != ki_class::ACT_ATTACK_MOVE_e && k->mCurrKiPathIndex) {
        // An arrival can delete this actor or change the route.
        if (behavior != 1) return Route::Whole;
        const auto& p = k->actor.current.pos;
        const float x = k->mPosMove.x - p.x, y = k->mPosMove.y - p.y, z = k->mPosMove.z - p.z;
        return std_sqrtf(gabi::fmadds(z,z,gabi::fmadds(x,x,y*y))) <
               gabi::fmadds(REG0_F(10),10.f,200.f) ? Route::Whole : Route::Path;
    }
    if (action == ki_class::ACT_FLY_MOVE_e && behavior == 1) {
        const float x = k->mPosMove.x - k->actor.current.pos.x;
        const float z = k->mPosMove.z - k->actor.current.pos.z;
        return k->mTimers[1] <= 1 || std_sqrtf(gabi::fmadds(x,x,z*z)) < 50.f ?
               Route::Retarget : Route::Wander;
    }
    if (action == ki_class::ACT_WAIT_MOVE_e) {
        if (behavior == 10) return Route::Home;
        if (behavior == 11) return Route::Settle;
        if (behavior >= 0 && behavior <= 3) return Route::Wait;
    }
    if (action == ki_class::ACT_FIRE_SET_MOVE_e) {
        // Leave emitter creation/removal and the vanish transition at the boundary.
        if (behavior == 1 && k->actor.speed.y >= REG_F(8, 11) - 70.f) return Route::Flame;
        if (behavior == 11 && k->mTimers[1] > 1) return Route::Rise;
    }
    if (action == ki_class::ACT_ATTACK_MOVE_e || action == ki_class::ACT_ATTACK_MOVE_INDEX_e) {
        // Case zero falls through to the same command. Its draw still runs at close.
        if (behavior == 0 || behavior == 1) return Route::Pursuit;
        if (behavior == 2 && k->mTimers[2] > 1) return Route::Circle;
        if (behavior == 10) return Route::Reserve;
        if (behavior == 3) return Route::Lunge;
        if (behavior == 4) return Route::Retreat;
    }
    return Route::Whole;
}

// ki_pos_move first chooses a discrete heading, then adds the new forward
// speed along it. For a capped speed increment d, travel at fraction t is
// v*t + d*t*(t+1)/2. Use the actual rotated vectors, including a stop at 0.
// Keep the rounding residual only for undisturbed motion. A correction
// changes the origin of the remaining travel, never the other way around.
struct Flight {
    unsigned id, stamp, state;
    Route route;
    bool pending, reaim, corrected, rebound, wall, turned, stopped, blocked;
    Vec3f start, middle, end, remaining, velocity, halfVelocity, push;
    s16 pitch, yaw, midPitch, midYaw, shapeStart, shapeMiddle;
    float before;
    float speed, halfSpeed, knockEnd;
    float extraX, extraZ;

    bool background() const {
        return route != Route::Home && route != Route::Path && route != Route::Wait &&
               route != Route::Settle && route != Route::Flame;
    }
    bool attacking() const {
        return route == Route::Pursuit || route == Route::Lunge || route == Route::Retreat ||
               route == Route::Circle || route == Route::Reserve;
    }
    // Apply the pose turn at its own rate. The closing command samples
    // its target again from the same initial facing. A canceled command
    // keeps the last evaluated pose.
    void face(fopAc_ac_c& a, s16 target, int scale, int cap) {
        const float dt = t60_set_dt(.5f);
        cLib_addCalcAngleS2(&a.shape_angle.y, target, scale, cap);
        t60_set_dt(dt);
        shapeMiddle = a.shape_angle.y;
    }
    void resumeFacing(fopAc_ac_c& a) const {
        if (a.shape_angle.y == shapeMiddle) a.shape_angle.y = shapeStart;
    }

    void settle(fopAc_ac_c& a) {
        auto axis = [](float p, float home, float v, float& mid, float& last, float& rest) {
            const float cap = std::fabs(v) + 1.f, gap = home - p;
            const float move = std::clamp(gap*.5f, -cap, cap);
            const float part = std::clamp(gap*t60_ratio(.5f,.5f), -cap*.5f, cap*.5f);
            mid = p + part;
            last = p + move;
            rest = move - part;
        };
        axis(start.x, a.home.pos.x, a.speed.x, middle.x, end.x, remaining.x);
        axis(start.y, a.home.pos.y, a.speed.y, middle.y, end.y, remaining.y);
        axis(start.z, a.home.pos.z, a.speed.z, middle.z, end.z, remaining.z);
        a.current.pos = middle;
        velocity = halfVelocity = a.speed.get();
        speed = halfSpeed = a.speedF;
    }

    // kiT60_circle samples one fixed target per phase count. Compound
    // the 10% ease over half a tick, or split a capped step uniformly.
    void circle(ki_class* k) {
        auto& a = k->actor;
        const int phase = s16(k->mFrameCounter + 1);
        const bool reserve = route == Route::Reserve;
        const float radius = reserve ? 100.f : 50.f;
        // A new random target starts with zero travel on this command.
        const float cap = k->mTimers[1] <= 1 ? 0.f :
            (reserve ? l_kiHIO.mReserveMoveSpeed : l_kiHIO.mCircleMoveRate) * k->mPosMoveDist;
        auto axis = [cap](float origin, float target, float& mid, float& last, float& rest) {
            const float gap = target - origin;
            const float move = std::clamp(gap * .1f, -cap, cap);
            const float part = std::clamp(gap * t60_ratio(.1f, .5f), -cap * .5f, cap * .5f);
            mid = origin + part;
            last = origin + move;
            rest = move - part;
        };
        axis(start.x, k->mPosMove.x + cM_ssin(phase * 0x76C) * radius, middle.x, end.x, remaining.x);
        axis(start.y, k->mPosMove.y + cM_ssin(phase * 0x9C4) * 60.f, middle.y, end.y, remaining.y);
        axis(start.z, k->mPosMove.z + cM_scos(phase * 0x5DC) * radius, middle.z, end.z, remaining.z);
        a.current.pos = middle;
        velocity = halfVelocity = a.speed.get();
        speed = halfSpeed = a.speedF;
    }

    void advance(fopAc_ac_c& a, Vec3f initial, float before) {
        end = a.current.pos.get();
        velocity = a.speed.get();
        speed = a.speedF;
        halfSpeed = (speed + before) * .5f;
        auto axis = [](float origin, float v, float w, float& mid, float& rest, float& half) {
            const float correction = (w-v)*.125f;
            mid = origin + (w*.5f - correction);
            rest = w*.5f + correction;
            half = (v+w)*.5f;
        };
        axis(start.x, initial.x, velocity.x, middle.x, remaining.x, halfVelocity.x);
        axis(start.y, initial.y, velocity.y, middle.y, remaining.y, halfVelocity.y);
        axis(start.z, initial.z, velocity.z, middle.z, remaining.z, halfVelocity.z);
        a.current.pos = middle;
        a.speed = halfVelocity;
        a.speedF = halfSpeed;
    }
    void flame(fopAc_ac_c& a, Vec3f travel, float gravity) {
        // Explicit fall: displacement v*t - g*t*(t-1)/2. The rise
        // instead resets its vertical speed before each command.
        const bool fall = route == Route::Flame;
        const float arc = fall ? gravity * .125f : 0.f;
        end = {start.x + travel.x, start.y + travel.y, start.z + travel.z};
        remaining = {travel.x*.5f, travel.y*.5f - arc, travel.z*.5f};
        middle = {start.x + remaining.x, start.y + travel.y*.5f + arc, start.z + remaining.z};
        velocity = halfVelocity = a.speed.get();
        velocity.y = travel.y - gravity;
        halfVelocity.y = fall ? travel.y - gravity*.5f : velocity.y;
        speed = halfSpeed = a.speedF;
        a.current.pos = middle;
        a.speed = halfVelocity;
    }
    // Damage moves at the old speed and decays afterward. The actor's
    // ordinary velocity is not the source of this displacement.
    void knock(ki_class* k) {
        auto& a = k->actor;
        const float knockStart = k->mKnockbackSpeed;
        cLib_addCalc0(&k->mKnockbackSpeed, 1.f, l_kiHIO.mKnockbackDecay);
        knockEnd = k->mKnockbackSpeed;
        const float half = (knockStart + knockEnd)*.5f;
        k->mKnockbackSpeed = half;
        cMtx_YrotS(calc_mtx(), k->mKnockbackAngleY);
        cMtx_XrotM(calc_mtx(), k->mRand2000);
        gabi::Local<cXyz> local, full, part;
        local->set(0.f, 0.f, -knockStart);
        MtxPosition(local, full);
        local->z = -(knockStart*.5f + (knockStart-knockEnd)*.125f);
        MtxPosition(local, part);
        middle = {start.x + part->x, start.y + part->y, start.z + part->z};
        end = {start.x + full->x, start.y + full->y, start.z + full->z};
        remaining = {full->x - part->x, full->y - part->y, full->z - part->z};
        a.current.pos = middle;
        a.speedF = speed = halfSpeed = 0.f;
        velocity = halfVelocity = a.speed.get();
    }
    // The previous closing Move has already resolved both bodies. Consume
    // that displacement once, after steering, in the native addition order.
    void separate(ki_class* k) {
        if (!push.x && !push.y && !push.z) return;
        auto axis = [](float d, float& mid, float& rest, float& last) {
            mid += d*.5f;
            rest += d*.5f;
            last += d;
        };
        axis(push.x, middle.x, remaining.x, end.x);
        axis(push.y, middle.y, remaining.y, end.y);
        axis(push.z, middle.z, remaining.z, end.z);
        k->actor.current.pos = middle;
        // If the action is cancelled before take(), the new dispatch
        // must find only the unspent half of the native displacement.
        k->mStts.m_cc_move.set(push.x*.5f, push.y*.5f, push.z*.5f);
    }
    bool untouched(fopAc_ac_c& a) const {
        const auto p = a.current.pos.get();
        return p.x == middle.x && p.y == middle.y && p.z == middle.z;
    }
    void finish(fopAc_ac_c& a) {
        const Vec3f p = a.current.pos.get(), v = a.speed.get();
        if (a.speedF != halfSpeed) {
            stopped = true;
            return;
        }
        const bool vx = v.x == halfVelocity.x, vy = v.y == halfVelocity.y, vz = v.z == halfVelocity.z;
        const bool free = vx && vy && vz && untouched(a) && !corrected;
        if (route == Route::Pursuit && free &&
            a.current.angle.x == midPitch && a.current.angle.y == midYaw) {
            // Both samples use Link at that time and the same pre-turn
            // state. Case 1 needs that state for its range and shape too.
            // old.pos stays at the checked midpoint for the next sweep.
            a.current.pos = start;
            a.current.angle.x = pitch;
            a.current.angle.y = yaw;
            a.speedF = before;
            reaim = true;
            return;
        }
        if (free)
            a.current.pos = end;
        else {
            // A ground correction can zero only Y. Keep the new component,
            // the other two legs and the independent half of the Co push.
            a.current.pos.set(p.x + (vx ? remaining.x : push.x*.5f),
                              p.y + (vy ? remaining.y : push.y*.5f),
                              p.z + (vz ? remaining.z : push.z*.5f));
        }
        a.speed.set(vx ? velocity.x : v.x, vy ? velocity.y : v.y, vz ? velocity.z : v.z);
        a.speedF = speed;
    }
};

static std::unordered_map<const ki_class*, Flight> flights;

struct PoseStep { unsigned id, stamp; };
static std::unordered_map<const ki_class*, PoseStep> poses;
static bool closePose(ki_class* k) {
    if (!contact::active() || !t60::tick30()) return false;
    auto it = poses.find(k);
    if (it == poses.end()) return false;
    const auto pose = it->second;
    poses.erase(it);
    return pose.id == fopAcM_GetID(&k->actor) && hit_clock::stamp() - pose.stamp == 1;
}

// The last active bite is submitted after case 3 has changed to case 1.
// A closing path hit can also precede a whole-frame arrival or AI choice.
// Keep the owner and post-dispatch state of that Move, not a sticky flag.
struct LastMove { unsigned id, stamp, state; bool finalBite; };
static std::unordered_map<const ki_class*, LastMove> moves;
static Route opening(ki_class* k) {
    const Route next = route(k);
    auto it = moves.find(k);
    if (it == moves.end()) return next;
    const auto last = it->second;
    moves.erase(it);
    if (last.id != fopAcM_GetID(&k->actor) || last.state != ki_t60_state(k) ||
        hit_clock::stamp() - last.stamp != 1) return next;
    if (last.finalBite && next == Route::Pursuit &&
        (k->mAtSph.ChkAtHit() || k->mDamageSphere.ChkCoHit())) return Route::Lunge;
    if (next == Route::Whole && !k->mNoHitTimer && available(k) && k->mDamageSphere.ChkTgHit())
        return Route::Hit;
    return next;
}
static Flight* take(ki_class* k) {
    if (!enemy::pair() || !t60::tick30()) return nullptr;
    auto it = flights.find(k);
    if (it == flights.end()) return nullptr;
    auto& f = it->second;
    if (!f.pending || f.route == Route::Whole || f.id != fopAcM_GetID(&k->actor) ||
        hit_clock::stamp() - f.stamp != 1 || f.state != ki_t60_state(k)) {
        flights.erase(it);
        return nullptr;
    }
    f.pending = false;
    return &f;
}

inline void lunge(ki_class* k) {
    k->mAtSph.SetR(30.f);
    k->mDamageSphere.SetR(20.f);
    k->mCoSph.SetR(0.f);
    k->mAtSph.SetAtAtp(k->mDamageType == 0 ? 1 : 2);
    enemy::mark(k->mAtSph);
}

// Set records Co membership immediately. Body separation has its own
// midpoint solver. Do not also register an ordinary Co response.
inline void submit(ki_class* k, dCcD_Sph& sphere) {
    const unsigned co = sphere.mObjCo.mSPrm & 1;
    sphere.OffCoSPrmBit(1);
    sphere.mSph.SetC(&k->actor.current.pos);
    dComIfG_Ccsp_Set(&sphere);
    if (co) sphere.OnCoSPrmBit(1);
}
} // namespace fork60::keese
