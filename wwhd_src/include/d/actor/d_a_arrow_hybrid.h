// FORK: the archer owns one launch. Only completed travel reaches CC.
#pragma once
#include "d/actor/d_a_projectile_hybrid.h"
#include "d/actor/fork_arrow_segment.h"
#include "d/fork_projectile.h"
#include "d/fork_hit_clock.h"

namespace hybridArrow {
// The capsule hit point is on the swept tip. Advancing the origin all
// the way to it would spend the length of the shaft as extra travel.
static inline void stopAt(daArrow_c* a, const cXyz& hit) {
    a->current.pos.set(hit.x - .25f * a->speed.x, hit.y - .25f * a->speed.y,
                       hit.z - .25f * a->speed.z);
}

enum class Surface { None, Wall, Water, WetTip };

// setItemWaterEffect also emits the splash. Probe the same surface without
// effects until Move has delivered the part of the shot above the water.
// A dry origin can still have a submerged tip. Clip the attack in that
// case, but never pull the origin ahead to a water hit beyond this move.
static inline Surface firstSurface(daArrow_c* a, cXyz* end, bool blocked) {
    const auto& from = a->old.pos;
    auto& pos = a->current.pos;
    const bool shortWall = blocked && onSegment(from, pos, *end);
    const cXyz* to = shortWall ? end : &pos;
    gabi::Local<be<f32>> level;
    bool enter = true;
    if (!fopAcM_getWaterY(to, level) || *level < to->y) {
        if (shortWall || !fopAcM_getWaterY(end, level) || *level < end->y)
            return blocked ? Surface::Wall : Surface::None;
        to = end;
        enter = false;
    }

    const float x = from.x, y = from.y, z = from.z;
    const float dx = to->x - x, dy = to->y - y, dz = to->z - z;
    gabi::Local<be<f32>> startLevel;
    const bool hasStart = fopAcM_getWaterY(&from, startLevel);
    if (hasStart && y <= *startLevel) {
        end->copy(from);
    } else if (hasStart && *startLevel == *level) {
        const float t = (*level - y) / dy;
        end->set(x + t * dx, *level, z + t * dz);
    } else {
        // Shoreline or varying wave height. Keep a known wet endpoint
        // instead of projecting the far bank's height onto dry ground.
        gabi::Local<cXyz> sample;
        if (to != end) end->copy(*to);
        float dry = 0.f, wet = 1.f;
        for (int i = 0; i < 16; ++i) {
            const float t = (dry + wet) * .5f;
            sample->set(x + t * dx, y + t * dy, z + t * dz);
            if (fopAcM_getWaterY(sample, level) && sample->y <= *level) {
                wet = t;
                end->copy(*sample);
            } else {
                dry = t;
            }
        }
    }
    if (!enter) return Surface::WetTip;
    pos.copy(*end);
    return Surface::Water;
}

// CC runs after execute. Remember the actual clipped sweep until the
// next read, including terrain or water awaiting a nearer actor hit.
struct Flight {
    daArrow_c* actor;
    u32 id, step, stamp;
    float x, y, z;
    Surface surface;
    bool waiting, removed, moving, native, pausable;
    float vx, vy, vz;
    float tipX, tipY, tipZ;
    s16 yaw, shapeYaw;
    void date(daArrow_c* a) {
        step = t60_step_counter();
        stamp = fork60::hit_clock::stamp();
        pausable = !(a->actor_status & fopAcStts_NOPAUSE_e);
    }
    bool expired() const {
        return t60_step_counter() - step > 1 &&
               (!pausable || fork60::hit_clock::stamp() - stamp > 1);
    }
    bool previous(daArrow_c* a) const {
        const auto& p = a->current.pos;
        if (actor != a || id != a->mBsPcId || p.x != x || p.y != y || p.z != z) return false;
        // The next live actor turn can follow several paused collision
        // passes. An actor exempt from pause still owes every raw turn.
        return t60_step_counter() - step == 1 ||
               (pausable && !(a->actor_status & fopAcStts_NOPAUSE_e) &&
                fork60::hit_clock::stamp() - stamp == 1);
    }
    void remember(daArrow_c* a, Surface hit, bool whole) {
        *this = {};
        actor = a;
        id = a->mBsPcId;
        date(a);
        x = a->current.pos.x;
        y = a->current.pos.y;
        z = a->current.pos.z;
        surface = hit;
        native = whole;
        vx = a->speed.x;
        vy = a->speed.y;
        vz = a->speed.z;
    }
    bool sameHeading(daArrow_c* a) const {
        return vx == a->speed.x && vy == a->speed.y && vz == a->speed.z;
    }
    // Keep the moving mesh sample current while slow targets still own
    // a test of the original, stationary capsule. MoveBgProc keys its
    // history by &mImpactPos. Leave launch and facing intact for a shield.
    void waitForSlow(daArrow_c* a, void* poly) {
        date(a);
        waiting = true;
        if (surface != Surface::Wall) return;
        removed = !cBgS_ChkPolySafe(dComIfG_Bgsp(), poly);
        moving = !removed && dBgS_ChkMoveBG(dComIfG_Bgsp(), poly);
        if (!moving) return;
        gabi::Local<cXyz> launch;
        launch->copy(a->mImpactPos);
        a->mImpactPos.copy(a->mLinChk.mLin.mEnd);
        const s16 angle = a->current.angle.y, shape = a->shape_angle.y;
        dBgS_MoveBgTransPos(dComIfG_Bgsp(), poly, true, &a->mImpactPos,
                            &a->current.angle, &a->shape_angle);
        tipX = a->mImpactPos.x;
        tipY = a->mImpactPos.y;
        tipZ = a->mImpactPos.z;
        yaw = a->current.angle.y;
        shapeYaw = a->shape_angle.y;
        a->mImpactPos.copy(*launch);
        a->current.angle.y = angle;
        a->shape_angle.y = shape;
    }
    void restoreTip(daArrow_c* a) const {
        if (!moving) return;
        a->mImpactPos.set(tipX, tipY, tipZ);
        a->current.angle.y = yaw;
        a->shape_angle.y = shapeYaw;
    }
};
static Flight flights[32]; // five live shot numbers; allow overlapping deletions
static inline Flight* find(daArrow_c* a) {
    Flight* free = nullptr;
    for (auto& f : flights) {
        if (f.actor == a) return &f;
        if (!free && (!f.actor || f.expired())) free = &f;
    }
    return free;
}

static inline ArrowCapsuleGeometry* geometry(daArrow_c* a) {
    return gabi::at<ArrowCapsuleGeometry>(gabi::ea(a->mAtCps.mCps));
}
// Move clears the generic hit flags. Reset the arrow callback's private
// selection too, including any pass-through from the previous Move.
static inline void resetTarget(daArrow_c* a) {
    a->mbHitActor = false;
    a->mpAtHitActor = 0;
    a->mHitActorProcID = 0;
    a->mNearestHitDist = 3.4028235e+38f;
}
static inline bool reached(daArrow_c* a) {
    if (!a->mAtCps.ChkAtHit()) return false;
    if (a->mbHitActor && (!a->mpAtHitActor ||
        fopAcM_GetID(gabi::at<fopAc_ac_c>(a->mpAtHitActor)) != a->mHitActorProcID)) return false;
    const auto& p = a->mbHitActor ? a->mAtHitPos : a->mAtCps.mGObjAt.mHitPos;
    return onSegment(geometry(a)->mStart, geometry(a)->mEnd, p);
}

// procReturn accelerates before moving. Far flight accelerates after
// moving. Use the respective half arcs and round the full move once
// only when both position and velocity survived the first sweep.
static inline void advance(daArrow_c* a, bool bounce, bool gravity) {
    using hybridProjectile::held;
    auto& pos = a->current.pos;
    auto& speed = a->speed;
    const float x = pos.x, z = pos.z, vy = speed.y, y = pos.y;
    pos.x = x + speed.x * .5f;
    pos.z = z + speed.z * .5f;
    hybridProjectile::finish(a, x, z, pos, speed);
    const int site = bounce ? 60 : 52;
    const float start = held(a, site, y), launch = held(a, site + 1, vy);
    if (t60::tick30() && held(a, site + 2, __builtin_nanf("")) == y &&
        held(a, site + 3, __builtin_nanf("")) == vy) {
        float end = gravity ? launch - 2.f : launch;
        if (gravity && !bounce && end < -100.f) end = -100.f;
        speed.y = end;
        pos.y = start + (bounce ? end : launch);
    } else {
        float next = gravity ? vy - 1.f : vy;
        if (gravity && !bounce && next < -100.f) next = -100.f;
        speed.y = next;
        pos.y = y + (.5f * vy + (bounce ? .75f : -.25f) * (next - vy));
        if (t60::first_step()) {
            held(a, site + 2, pos.y);
            held(a, site + 3, next);
        }
    }
}
} // namespace hybridArrow
