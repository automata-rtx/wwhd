// FORK: walking NPCs. The whole guard still owns decisions, animation,
// collider registration and the picture. Only move + terrain run twice.
#pragma once
#include "d/fork_hybrid.h"

namespace hybridNpc {
static inline bool pair() {
    return t60::steps() == 2 && fork60::mode() == 1;
}
static inline bool midpoint() {
    return pair() && t60::dt() == 0.5f && t60::first_step() && !t60::tick30();
}

struct Point {
    float x, y, z;
    template<class V> void read(const V& v) { x = v.x; y = v.y; z = v.z; }
    template<class V> void write(V& v) const { v.x = x; v.y = y; v.z = z; }
    template<class V> bool matches(const V& v) const { return x == v.x && y == v.y && z == v.z; }
};

// Keep the pending leg keyed by actor, process lifetime and step.
enum class Phase { Midpoint, Decision, Correction, Done };
struct Walk {
    const void* actor;
    unsigned id, step, flags;
    Point start, velocity, intended, middle, midSpeed, push;
    float forward, midForward, target;
    short yaw, midYaw;
    bool direct, redirected;
    mutable Phase phase;
};
template<class A> inline Walk walks[64];
inline const void* previewActor;
// Kk1's execute and walk_1 are separate fast-build units. Their inline
// variables can be private. Share the preview only during the synchronous
// call, using the process identity, and retire it before real decisions.
constexpr unsigned routeKey = 0x822700e0u;
inline bool routePreview(unsigned id) {
    return pair() && !t60::tick30() && wwhd_t60_latch_pending(routeKey, id);
}

template<class A> static inline Walk* pending(A* a, Phase phase) {
    if (!pair() || !t60::tick30() || t60::first_step()) return nullptr;
    for (auto& w : walks<A>)
        if (w.actor == a && w.id == a->mBsPcId && w.step + 1 == t60_step_counter() &&
            w.phase == phase) return &w;
    return nullptr;
}

template<class A> static inline bool ordinary(A* a) {
    if (a->demoActorID || a->eventInfo.mCommand || !a->mObjAcch.ChkGroundHit() ||
        a->speed.y != 0.0f) return false;
    // daBg registers its static room mesh with an actor ID. Validate the
    // polygon (including mesh identity) before asking about movement. Never
    // assume that an absent carrier or an untracked ride means static ground.
    auto* gnd = static_cast<cBgS_PolyInfo*>(&a->mObjAcch.m_gnd);
    if (!gnd->mpBgW) return false;
    auto* bg = dComIfG_Bgsp();
    return gabi::call<BOOL>(0x02008254, bg, gnd) &&  // cBgS::ChkPolySafe
           !gabi::call<BOOL>(0x024EEABC, bg, gnd);   // dBgS::ChkMoveBG
}

// Preview only the steering calculation, never an action, timer, random
// choice or path commit. A chase adds acceleration before the stock move.
// At t=.5 the displacement is .5*v + .375*dv and stored speed v + .5*dv.
// A directly assigned speed (Btsw2) instead applies for the whole interval.
template<class A, class Steer> static inline void steer(A* a, Steer command,
                                                       bool chase = true, float goalZ = 0.0f) {
    if (!midpoint() || !ordinary(a)) return;
    const unsigned step = t60_step_counter();
    Walk* slot = nullptr;
    for (auto& w : walks<A>) {
        if (!w.actor || w.step != step) {
            if (!slot) slot = &w;
        } else if (w.actor == a) return;
    }
    if (!slot) return;
    Walk& w = *slot;
    w.forward = a->speedF;
    w.yaw = a->current.angle.y;
    const float dt = t60_set_dt(1.0f);
    const auto* previous = previewActor;
    previewActor = a;
    command();
    previewActor = previous;
    t60_set_dt(dt);
    const float target = a->speedF;
    if (!goalZ && !target && !w.forward) {
        a->current.angle.y = w.yaw;
        return;
    }
    w.target = target;
    const float dv = chase ? target - w.forward : 0.0f;
    w.midForward = target - 0.5f * dv;
    w.midYaw = a->current.angle.y;
    w.flags = a->mObjAcch.m_flags;
    w.phase = Phase::Midpoint;
    w.actor = a;
    w.id = a->mBsPcId;
    w.step = step;
    w.direct = goalZ != 0.0f;
    w.start.read(a->current.pos);
    w.velocity.read(a->speed);
    w.push.read(a->mStts.m_cc_move);
    if (w.direct) {
        // Use addCalc2's half-time decay and rate limit. The action still
        // computes the full command once at dt 1 for its arrival test.
        cLib_addCalc2(&a->current.pos.x, 0.0f, 0.1f, 4.0f);
        cLib_addCalc2(&a->current.pos.z, goalZ, 0.1f, 4.0f);
    }
    // Use the mover's own yaw table and keep the push separate. Walking
    // chases are nonnegative, so the projected scalar is nonzero in motion.
    const float travel = w.midForward + 0.25f * dv;
    a->speedF = travel;
    fopAcM_posMoveF(a, &a->mStts.m_cc_move);
    if (travel != w.midForward) {
        const float scale = travel ? w.midForward / travel : 0.0f;
        a->speed.x = (float)a->speed.x * scale;
        a->speed.z = (float)a->speed.z * scale;
        a->speedF = w.midForward;
    }
    w.intended.read(a->current.pos);
    a->mObjAcch.CrrPos(dComIfG_Bgsp());
    w.middle.read(a->current.pos);
    w.midSpeed.read(a->speed);
}

template<class A> static inline void advance(A* a, float goalZ = 0.0f) {
    if (goalZ || a->speedF != 0.0f) steer(a, [] {}, false, goalZ);
}

template<class A> static inline void accelerate(A* a, float target, float step) {
    steer(a, [=] { cLib_chaseF(&a->speedF, target, step); });
}

// Only for walk_1 implementations with an explicit return before animation,
// state changes and event orders. Keep the waypoint and its end flag private.
template<class A, class Flag> static inline void previewRoute(A* a, Flag& flag) {
    steer(a, [&] {
        gabi::Local<decltype(a->mPathRun)> path;
        *path.get() = a->mPathRun;
        const unsigned saved = flag;
        wwhd_t60_latch_set(routeKey, a->mBsPcId);
        a->walk_1();
        wwhd_t60_latch_set(routeKey, ~0u);
        a->mPathRun = *path.get();
        flag = saved;
    });
}

// Kf1/Pf1 pass the waypoint before steering, Gp1 after. Work on a
// private guest cursor so the actual action alone commits any transition.
template<class A> static inline void follow(A* a, float speed, float accel, int scale, int limit,
                                          bool passFirst, bool stop) {
    steer(a, [=] {
        gabi::Local<decltype(a->mPathRun)> route;
        *route.get() = a->mPathRun;
        if (passFirst && route->chkPointPass(&a->current.pos, route->mbDir != 0))
            route->nextIdxAuto();
        gabi::Local<decltype(a->current.pos)> point;
        route->getPoint(point.get(), route->mIdx);
        cLib_addCalcAngleS(&a->current.angle.y, cLib_targetAngleY(&a->current.pos, point.get()),
                           scale, limit, passFirst ? 0x80 : 0);
        cLib_chaseF(&a->speedF, stop ? 0.0f : speed, accel);
        // Kf1/Pf1 setStt clears a sub-unit speed on this tick. Gp1's
        // walk_1 does that check before gp_nMove.
        if (passFirst && stop && !gabi::ftoi(a->speedF)) a->speedF = 0.0f;
    });
}

// fopAc_Execute copied the midpoint into old. Give the once-per-frame
// action its original origin (including P2's distance and path thresholds).
// Never rewind a placement, new process or a missed/aborted pair.
template<class A> static inline Walk* decide(A* a) {
    Walk* w = pending(a, Phase::Midpoint);
    if (!w) return nullptr;
    w->phase = Phase::Done;
    if (!w->middle.matches(a->current.pos)) return nullptr;
    w->phase = Phase::Decision;
    // Preserve new commands independently. A vertical impulse or new push
    // does not authorize a second acceleration or turn from midpoint speed.
    w->redirected = a->speedF != w->midForward || a->current.angle.y != w->midYaw;
    w->start.write(a->old.pos);
    w->start.write(a->current.pos);
    if (a->speed.x == w->midSpeed.x) a->speed.x = w->velocity.x;
    if (a->speed.y == w->midSpeed.y) a->speed.y = w->velocity.y;
    if (a->speed.z == w->midSpeed.z) a->speed.z = w->velocity.z;
    if (a->speedF == w->midForward) a->speedF = w->forward;
    if (a->current.angle.y == w->midYaw) a->current.angle.y = w->yaw;
    a->old.angle.y = w->yaw;
    return w;
}

// Some NPCs play animation, check distance, or order events between the
// mover and setMtx's terrain pass. Preserve that ordering and the full dt
// for everything except the actual move and collision.
template<class A> static inline void prepare(A* a, const Walk* w) {
    auto& pos = a->current.pos;
    auto& push = a->mStts.m_cc_move;
    // A newly accepted talk command or attention stop cancels the
    // remaining leg. A demo placement still owns the whole position.
    const bool stopped = w && !w->direct && w->target != 0.0f && a->speedF == 0.0f &&
                         a->eventInfo.mCommand <= 1;
    if (!w || (a->eventInfo.mCommand && !stopped) || a->demoActorID ||
        !w->start.matches(a->old.pos) || (!w->direct && !w->start.matches(pos)) ||
        pos.y != w->start.y) {
        fopAcM_posMoveF(a, &push);
        return;
    }

    const float x = pos.x, z = pos.z;
    const bool clipped = w->intended.x != w->middle.x || w->intended.z != w->middle.z;
    // A changed player height or facing can cancel Niko's approach.
    // No new direct move means stop at the checked midpoint. His subsequent
    // lookBack can rotate the body without redirecting the direct XZ move.
    const bool response = w->direct ? w->start.matches(pos) :
        stopped || (clipped && (a->speedF != w->target || a->current.angle.y != w->midYaw));
    w->middle.write(pos);
    if (a->speed.y == w->velocity.y) a->speed.y = w->midSpeed.y;
    const float dt = t60_set_dt(0.5f);
    fopAcM_posMoveF(a, &push);
    t60_set_dt(dt);
    // Round the stock sum once at sea coordinates. Subtract only actual
    // first-leg travel from a full-frame command. An intervening impulse
    // instead owns just the remaining half, starting at the resolved point.
    if (!w->redirected && !response) {
        auto finish = [](float start, float speed, float before, float after,
                         float intended, float middle) {
            float end = (start + speed) + before;
            if (before != after) end += 0.5f * (after - before);
            return intended == middle ? end : middle + (end - intended);
        };
        pos.x = finish(x, a->speed.x, w->push.x, push.x, w->intended.x, w->middle.x);
        pos.z = finish(z, a->speed.z, w->push.z, push.z, w->intended.z, w->middle.z);
    }
    w->phase = Phase::Correction;
}

// Bm1 corrects inside setMtx in a separate game unit. Pass the sweep
// origin through old.pos and scope the marker to that synchronous call.
// Other model work must retain the original dt.
constexpr unsigned modelKey = 0x822700e1u;
template<class A, class Model> static inline void modelCorrection(A* a, const Walk* w, Model call) {
    if (!w || w->phase != Phase::Correction || a->mHD_A08 || a->mbInDemo) {
        call();
        return;
    }
    w->phase = Phase::Done;
    w->middle.write(a->old.pos);
    wwhd_t60_latch_set(modelKey, a->mBsPcId);
    call();
    wwhd_t60_latch_set(modelKey, ~0u);
    w->start.write(a->old.pos);
}
template<class A> static inline void modelGround(A* a) {
    const bool half = pair() && t60::tick30() && wwhd_t60_latch_pending(modelKey, a->mBsPcId);
    const float dt = half ? t60_set_dt(0.5f) : 1.f;
    a->mObjAcch.CrrPos(dComIfG_Bgsp());
    if (half) t60_set_dt(dt);
}

template<class A> static inline void correct(A* a) {
    auto* w = pending(a, Phase::Correction);
    if (!w) {
        a->mObjAcch.CrrPos(dComIfG_Bgsp());
        return;
    }
    w->phase = Phase::Done;
    w->middle.write(a->old.pos);
    const float dt = t60_set_dt(0.5f);
    a->mObjAcch.CrrPos(dComIfG_Bgsp());
    t60_set_dt(dt);
    w->start.write(a->old.pos);
}

template<class A, class Play> static inline void move(A* a, const Walk* w, Play play) {
    prepare(a, w);
    play();
    correct(a);
}
template<class A> static inline void move(A* a, const Walk* w) {
    move(a, w, [] {});
}
} // namespace hybridNpc
