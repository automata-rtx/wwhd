#pragma once
#include "d/fork_hybrid.h"

namespace sailing {
// A chase changes speed before the move. Keep the native clamped change
// in original-frame units. Only a matching second sample spends its rest.
struct Step {
    const daShip_c* ship;
    u32 id, tick;
    int mode;
    s16 tillerTarget, tiller, tillerEnd, yaw0, yaw, yawEnd;
    f32 target, limit, minimum, turnSpeed, start, speed, end;
    bool chase, launched;
    f32 x0, z0, x, z, pitchMove;
    bool moved, airborne, paired;
};

// One player ship. Keep both samples off the guest actor.
inline Step history[2];

inline bool active() { return t60::dt() == .5f && t60::steps() == 2 && fork60::mode() == 1; }

inline Step* sample(const daShip_c* a, unsigned ago = 0) {
    if (!active() || (ago && t60::first_step())) return nullptr;
    const unsigned tick = t60_step_counter() - ago;
    auto& s = history[tick & 1];
    return s.ship == a && s.id == a->mBsPcId && s.mode == a->mCurMode && s.tick == tick ? &s : nullptr;
}

inline Step* begin(daShip_c* a) {
    if (!active() || (a->mCurMode != MODE_STEER_MOVE_e && a->mCurMode != MODE_PADDLE_MOVE_e) ||
        a->mTornadoActor || a->mWhirlActor) return nullptr;
    auto& s = history[t60_step_counter() & 1];
    s = {};
    s.ship = a;
    s.tick = t60_step_counter();
    s.id = a->mBsPcId;
    s.mode = a->mCurMode;
    s.yaw0 = s.yaw = s.yawEnd = a->shape_angle.y;
    s.turnSpeed = s.start = s.speed = s.end = a->speedF;
    return &s;
}

inline void tiller(daShip_c* a, Step& s, s16 target) {
    const Step* prev = sample(a, 1);
    s.tillerTarget = target;
    const s16 from = a->mTillerAngle;
    if (prev && prev->tiller == from && prev->tillerTarget == target) {
        s.tiller = s.tillerEnd = prev->tillerEnd;
        // A boost happens after steering, so the pre-boost speed owns this turn.
        if (prev->yaw == s.yaw0 && prev->speed == s.start) s.turnSpeed = prev->turnSpeed;
    } else {
        Ship60Dt1<> native(true);
        cLib_addCalcAngleS(&a->mTillerAngle, target, 4, 700, 0x100);
        s.tillerEnd = a->mTillerAngle;
        s.tiller = from + (s.tillerEnd - from) / 2;
    }
    a->mTillerAngle = s.tiller;
}

inline f32 accelerate(daShip_c* a, f32 target, f32 limit, f32 minimum) {
    Step* s = sample(a);
    if (!s || s->chase) return cLib_addCalc(&a->speedF, target, .1f, limit, minimum);
    const Step* prev = sample(a, 1);
    s->chase = true;
    s->start = a->speedF; // includes a sail-raise impulse, if any
    s->target = target;
    s->limit = limit;
    s->minimum = minimum;
    if (prev && prev->chase && prev->speed == s->start && prev->target == target &&
        prev->limit == limit && prev->minimum == minimum) {
        s->speed = prev->end;
        // Full-rate velocity from this half's origin, used if the course
        // changed independently or a wall corrected the first move.
        s->end = s->speed + (s->speed - s->start);
    } else {
        Ship60Dt1<> native(true);
        cLib_addCalc(&a->speedF, target, .1f, limit, minimum);
        s->end = a->speedF;
        s->speed = (s->start + s->end) * .5f;
    }
    a->speedF = s->speed;
    return std::fabs(target - s->speed);
}

// The launch step still owns one turn and one speed chase. Finish their
// second halves in flight only for an opening press, before freezing both.
inline void finishLaunch(daShip_c* a, Step& s) {
    const Step* prev = sample(a, 1);
    if (!prev || !prev->launched || prev->yaw != s.yaw0 || prev->speed != s.start) return;
    s.yaw = prev->yawEnd;
    s.yawEnd = s.yaw + (s.yaw - s.yaw0);
    a->shape_angle.y = s.yaw;
    a->current.angle.y = s.yaw;
    a->speedF = s.speed = prev->end;
    s.end = s.speed + (s.speed - s.start);
    if (prev->minimum == 1.f && std::fabs(prev->target - s.speed) < 3.f)
        a->mTargetSpeed = 10000.f;
}

// moveEnd takes a rate at the midpoint and a total at the close. Preserve
// its exact-Y handoff to the buoyancy solver, including late throttle.
inline f32 pitchTravel(daShip_c* a, Step& s, s16 pitch) {
    const Step* prev = sample(a, 1);
    if (!s.moved) return a->speed.y;
    if (prev && prev->moved && !prev->airborne && prev->speed == s.start && prev->end == s.speed)
        return a->speed.y;
    s.pitchMove = -(.125f * s.start + .375f * s.end) * cM_ssin(pitch);
    return prev && prev->moved && !prev->airborne ? prev->pitchMove + s.pitchMove : 2.f * s.pitchMove;
}

// In each component the discrete velocity-first path at t=1/2 moves
// v0/8 + 3*v1/8. A new command starts a new half at the live pose.
// Combine uninterrupted halves before rounding at large sea coordinates.
inline void travel(daShip_c* a, Step& s, f32 x, f32 z, s16 pitch, bool airborne) {
    if (s.speed != a->speedF || s.yaw != a->current.angle.y ||
        a->mStts.m_cc_move.x != 0.f || a->mStts.m_cc_move.z != 0.f) return;
    const Step* prev = sample(a, 1);
    s.paired = prev && prev->moved && prev->airborne == airborne &&
        prev->x == x && prev->z == z && prev->speed == s.start && prev->yaw == s.yaw0 &&
        prev->end == s.speed && prev->yawEnd == s.yaw;
    s.x0 = x;
    s.z0 = z;
    s.airborne = airborne;
    s.moved = true;
    if (s.paired) {
        s.x = prev->x0 + (f32)a->speed.x;
        s.z = prev->z0 + (f32)a->speed.z;
    } else {
        const f32 scale = cM_scos(pitch);
        const f32 vx = (s.start * cM_ssin(s.yaw0)) * scale;
        const f32 vz = (s.start * cM_scos(s.yaw0)) * scale;
        const f32 ex = (s.end * cM_ssin(s.yawEnd)) * scale;
        const f32 ez = (s.end * cM_scos(s.yawEnd)) * scale;
        s.x = x + (.125f * vx + .375f * ex);
        s.z = z + (.125f * vz + .375f * ez);
    }
    a->current.pos.x = s.x;
    a->current.pos.z = s.z;
}
} // namespace sailing
