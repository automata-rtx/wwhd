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

// Both halves are in the same execute unit. Never evict a live midpoint.
struct Walk {
    const void* actor;
    unsigned id, step;
    Point start, velocity, intended, middle, midSpeed, push;
    bool direct;
};
static Walk walks[64];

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

// Niko's two goal actions drive XZ directly with addCalc2(scale .1, limit 4).
// Advance half of that bounded step. The action itself still runs only once.
static inline float goalHalf(float x, float target) {
    float d = (target - x) * 0.05f;
    return x + (d > 2.0f ? 2.0f : d < -2.0f ? -2.0f : d);
}

template<class A> static inline void advance(A* a, float goalZ = 0.0f) {
    if (!midpoint() || (!goalZ && a->speedF == 0.0f) || !ordinary(a)) return;
    const unsigned step = t60_step_counter();
    Walk* slot = nullptr;
    for (auto& w : walks) {
        if (!w.actor || w.step != step) {
            if (!slot) slot = &w;
        } else if (w.actor == a) return;
    }
    if (!slot) return;
    Walk& w = *slot;
    w.actor = a;
    w.id = a->mBsPcId;
    w.step = step;
    w.direct = goalZ != 0.0f;
    w.start.read(a->current.pos);
    w.velocity.read(a->speed);
    w.push.read(a->mStts.m_cc_move);
    if (w.direct) {
        a->current.pos.x = goalHalf(w.start.x, 0.0f);
        a->current.pos.z = goalHalf(w.start.z, goalZ);
    }
    // Guard::skip leaves the process dt at .5 (checked by midpoint).
    fopAcM_posMoveF(a, &a->mStts.m_cc_move);
    w.intended.read(a->current.pos);
    a->mObjAcch.CrrPos(dComIfG_Bgsp());
    w.middle.read(a->current.pos);
    w.midSpeed.read(a->speed);
}

// fopAc_Execute copied the midpoint into old. Give the once-per-frame
// action its original origin (including P2's distance and path thresholds).
// Never rewind a placement, new process or a missed/aborted pair.
template<class A> static inline Walk* decide(A* a) {
    if (!pair() || !t60::tick30() || t60::first_step()) return nullptr;
    for (auto& w : walks) {
        if (w.actor != a || w.step + 1 != t60_step_counter()) continue;
        w.actor = nullptr;
        if (w.id != a->mBsPcId || !w.middle.matches(a->current.pos) ||
            !w.midSpeed.matches(a->speed)) return nullptr;
        w.start.write(a->old.pos);
        w.start.write(a->current.pos);
        w.velocity.write(a->speed);
        return &w;
    }
    return nullptr;
}

template<class A, class Play> static inline void move(A* a, const Walk* w, Play play) {
    auto& pos = a->current.pos;
    auto& push = a->mStts.m_cc_move;
    if (!w || a->eventInfo.mCommand || a->demoActorID || !w->push.matches(push) ||
        !w->start.matches(a->old.pos) || (!w->direct && !w->start.matches(pos)) ||
        pos.y != w->start.y || a->speed.y != w->velocity.y) {
        fopAcM_posMoveF(a, &push);
        play();
        a->mObjAcch.CrrPos(dComIfG_Bgsp());
        return;
    }

    // Turn decisions and direct approach commands specify a full frame.
    // Resume from the corrected midpoint, sweeping only the remaining leg.
    const float x = pos.x, z = pos.z;
    w->middle.write(a->old.pos);
    w->middle.write(pos);
    a->speed.y = w->midSpeed.y;
    // Guard::begin switched the closing step to dt 1 for decisions.
    // 025D6870 reads the live dt in both calcSpeed and posMoveRegister.
    const float dt = t60_set_dt(0.5f);
    fopAcM_posMoveF(a, &push);
    // Round uninterrupted travel once at sea coordinates. Keep wall slides
    // on the axes corrected by CrrPos, never push through a contact.
    if (w->intended.x == w->middle.x) pos.x = (x + (float)a->speed.x) + (float)push.x;
    if (w->intended.z == w->middle.z) pos.z = (z + (float)a->speed.z) + (float)push.z;
    t60_set_dt(dt);
    play();
    t60_set_dt(0.5f);
    a->mObjAcch.CrrPos(dComIfG_Bgsp());
    t60_set_dt(dt);
    w->start.write(a->old.pos);
}
template<class A> static inline void move(A* a, const Walk* w) {
    move(a, w, [] {});
}
} // namespace hybridNpc
