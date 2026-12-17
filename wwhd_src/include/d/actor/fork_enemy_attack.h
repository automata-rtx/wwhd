// FORK: one weapon registration and its result, local to the fight unit.
#pragma once
#include "d/actor/d_a_bk_hybrid.h"

namespace fork60::enemy {
template<class Collider>
inline void mark(Collider& at) {
    wwhd_t60_latch_set(gabi::ea(&at) + 5, t60_step_counter());
}

// The attack shape is a sphere, not a capsule. MoveCAt's displacement is
// passed to Link as an impulse (procDamage_init). Use original-frame units
// at the midpoint and the original start for the complete closing delta.
struct Strike {
    unsigned id, step;
    int kind;
    Vec3f origin;
};
static std::unordered_map<const void*, Strike> strikes;

// Pre-move poses (ChuChu) and last-model-calc poses (Bokoblin) lag
// motion by one original interval. Its real intermediate pose was visible
// at the preceding closing execute, before the frame-start hold.
struct Pose {
    unsigned id, step;
    int kind;
    Vec3f pos;
    bool fresh(unsigned process, int attack) const {
        return id == process && kind == attack && t60_step_counter() - step == 1;
    }
};

template<class Sphere>
static bool previous(Sphere& at, unsigned id, int kind) {
    auto it = strikes.find(&at);
    return it != strikes.end() && it->second.id == id && it->second.kind == kind &&
           t60_step_counter() - it->second.step == 1;
}

template<class Sphere, class Move>
static void publish(Sphere& at, unsigned id, int kind, Move move) {
    if (midpoint()) {
        strikes[&at] = {id, t60_step_counter(), kind, at.mSph.mCenter.get()};
        move();
        auto& v = at.mGObjAt.mVec;
        v.x *= 2.0f;
        v.y *= 2.0f;
        v.z *= 2.0f;
    } else {
        if (previous(at, id, kind)) at.mSph.mCenter = strikes[&at].origin;
        strikes[&at] = {id, t60_step_counter(), kind, {}};
        move();
    }
    mark(at);
}

// The first hit flag belongs to the preceding Move. Read even on the
// first step outside the window, never on re-entry with stale flags.
template<class Sphere>
static Sphere* result(Sphere& a, Sphere& b, unsigned id, int kind) {
    if (!previous(a, id, kind)) return nullptr;
    if (a.ChkAtHit()) return &a;
    return b.ChkAtHit() ? &b : nullptr;
}
template<class Sphere>
static bool blocked(Sphere& at) {
    // ChkShield at collision time and Link's checkSuccessGuard category.
    return (at.mGObjAt.mRPrm & 1) && at.mGObjAt.mSpl < 8;
}
} // namespace fork60::enemy
