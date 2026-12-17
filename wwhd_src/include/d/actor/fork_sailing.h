#pragma once
#include "d/fork_hybrid.h"

namespace sailing {
// Landing is after the decrement site and can occur on either half.
// The helm needs the same phase as the countdown, including on re-entry.
struct ShipWaterTimer {
    const daShip_c* owner;
    u32 process;
    bool half;

    bool matches(const daShip_c* ship) const {
        return owner == ship && process == ship->mBsPcId;
    }
    void advance(daShip_c* ship) {
        if (!matches(ship) || !ship->mLandTimer)
            reset(ship);
        if (ship->mLandTimer > 0) {
            half = !half;
            if (!half) ship->mLandTimer--;
        }
    }
    void reset(daShip_c* ship) {
        owner = ship;
        process = ship->mBsPcId;
        half = false;
    }
};
inline ShipWaterTimer shipWaterTimer{};

// A chase changes speed before the move. Keep the native clamped change
// in original-frame units. Only a matching second sample spends its rest.
struct Step {
    const daShip_c* ship;
    u32 id, tick;
    int mode;
    s16 tillerTarget, tiller, tillerEnd, yaw0, yaw, yawEnd;
    f32 target, limit, minimum, turnSpeed, start, speed, end;
    bool first, shifted, chase, launched;
    s16 pitch;
    f32 x0, z0, x, z, pitchMove;
    bool moved, airborne, paired;
};

// One player ship. Keep both samples off the guest actor.
inline Step history[2];

inline bool active() { return t60::dt() == .5f && t60::steps() == 2 && fork60::mode() == 1; }

inline s16 windSector(s16 yaw) { return (s16)((0x5000 - yaw) & ~0x1FFF); }

inline Step* sample(const daShip_c* a, unsigned ago = 0) {
    if (!active()) return nullptr;
    const unsigned tick = t60_step_counter() - ago;
    auto& s = history[tick & 1];
    return s.ship == a && s.id == a->mBsPcId && s.mode == a->mCurMode && s.tick == tick ? &s : nullptr;
}

inline const Step* previous(const Step& s) {
    const Step* prev = s.first ? nullptr : sample(s.ship, 1);
    return prev && prev->first ? prev : nullptr;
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
    // Spend the first post-impact interval from the checked landing pose.
    // Keep that cadence past expiry while the same helm runs continuously.
    const Step* prev = sample(a, 1);
    s.shifted = a->mLandTimer > 0 && shipWaterTimer.matches(a) ?
        shipWaterTimer.half != t60::first_step() : prev && prev->shifted;
    s.first = t60::first_step() != s.shifted;
    s.yaw0 = s.yaw = s.yawEnd = a->shape_angle.y;
    s.turnSpeed = s.start = s.speed = s.end = a->speedF;
    return &s;
}

inline void tiller(daShip_c* a, Step& s, s16 target) {
    const Step* prev = previous(s);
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
    const Step* prev = previous(*s);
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
    const Step* prev = previous(s);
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
inline f32 pitchTravel(daShip_c* a, Step& s, s16 pitch, f32 fromY) {
    const Step* prev = previous(s);
    if (!s.moved) return a->speed.y;
    if (prev && prev->moved && !prev->airborne && prev->speed == s.start && prev->end == s.speed) {
        if (t60::tick30()) return a->speed.y;
        s.pitchMove = a->speed.y - prev->pitchMove;
    } else {
        s.pitchMove = -(.125f * s.start + .375f * s.end) * cM_ssin(pitch);
    }
    // Buoyancy still sums the two moves in the global frame.
    const Step* opening = t60::tick30() ? sample(a, 1) : nullptr;
    if (opening && opening->moved && !opening->airborne) return opening->pitchMove + s.pitchMove;
    // An airborne opening had no water moveBegin. Its closing move must
    // apply just this half from contact, before the first spring sample.
    if (s.shifted && s.first) a->current.pos.y = fromY + s.pitchMove;
    return 2.f * s.pitchMove;
}

// In each component the discrete velocity-first path at t=1/2 moves
// v0/8 + 3*v1/8. A new command starts a new half at the live pose.
// Combine uninterrupted halves before rounding at large sea coordinates.
inline void travel(daShip_c* a, Step& s, f32 x, f32 z, s16 pitch, bool airborne) {
    if (s.speed != a->speedF || s.yaw != a->current.angle.y ||
        a->mStts.m_cc_move.x != 0.f || a->mStts.m_cc_move.z != 0.f) return;
    const Step* prev = previous(s);
    s.paired = prev && prev->moved && prev->airborne == airborne &&
        prev->x == x && prev->z == z && prev->speed == s.start && prev->yaw == s.yaw0 &&
        prev->end == s.speed && prev->yawEnd == s.yaw;
    s.x0 = s.paired ? prev->x0 : x;
    s.z0 = s.paired ? prev->z0 : z;
    s.airborne = airborne;
    s.pitch = pitch;
    s.moved = true;
    if (s.paired) {
        s.x = s.x0 + (f32)a->speed.x;
        s.z = s.z0 + (f32)a->speed.z;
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
