// FORK: two physical steps for thrown bait, Octorok rocks and falling rocks.
#pragma once
#include "d/fork_hybrid.h"
#include "d/t60conv.h"

namespace hybridProjectile {
constexpr int baitWallSite = 37;

static inline bool split() {
    return t60::dt() == 0.5f && t60::steps() == 2 && fork60::mode() == 1;
}

static inline float held(const void* actor, int site, float value) {
    const s32 bits = t60c::heldInt(__builtin_bit_cast(s32, value), site, actor);
    return __builtin_bit_cast(float, bits);
}

// Ground contact raises the bait by 3. Keep that physical midpoint, but
// don't count the lift as upward travel in the second half. The endpoint
// gets its own surface test (the bait may have crossed an edge). Only that
// test feeds next frame's bounce, friction, splash and random draws.
template<class A>
static inline void baitHeight(A* a, float y, float vy) {
    const float start = held(a, 34, y);
    const float launch = held(a, 35, vy);
    if (t60::tick30() && y == held(a, 36, __builtin_nanf("")) && vy == launch - 1.5f) {
        a->current.pos.y = start + launch;
        a->speed.y = launch - 3.f;
    }
}

template<class A>
static inline void baitContact(A* a) {
    if (t60::first_step())
        held(a, 36, a->current.pos.y);
}

// Falling rocks spawn with zero forward speed. Leave externally driven
// moves on the whole-frame path. A late spawn needs one complete move.
template<class A>
static inline bool falling(A* a) {
    if (!split()) return false;
    const auto& push = a->mStts.m_cc_move;
    const bool free = t60::first_step() && a->speedF == 0.f &&
                      push.x == 0.f && push.y == 0.f && push.z == 0.f;
    return t60c::held(free, 40, a);
}

// posMoveF uses semi-implicit Euler. Two half arcs round differently
// at large heights and when the second gravity step hits maxFallSpeed.
// Reconcile only when neither BG nor another actor changed the arc.
template<class A>
static inline void clampedHeight(A* a, float y, float vy, float limit, bool free) {
    const float start = held(a, 41, y);
    const float launch = held(a, 42, vy);
    const float g = held(a, 43, a->gravity);
    const float cap = held(a, 44, limit);
    const float midSpeed = held(a, 45, a->speed.y);
    const float midY = held(a, 46, a->current.pos.y);
    const bool paired = t60c::held(t60::first_step() && free, 47, a);
    if (t60::tick30() && paired && free && y == midY && vy == midSpeed &&
        g == a->gravity && cap == limit) {
        const float end = launch + g < cap ? cap : launch + g;
        a->speed.y = end;
        a->current.pos.y = start + end;
    }
}

template<class A>
static inline void dropHeight(A* a, float y, float vy) {
    clampedHeight(a, y, vy, a->maxFallSpeed, a->mStts.m_cc_move.y == 0.f);
}

// At sea coordinates, adding half a float speed twice can lose an ulp
// every frame. Keep the midpoint for contact, then round the original
// full move once, only if both halves were uninterrupted.
static inline float axis(const void* actor, int site, float before, float speed, float after) {
    const float half = speed * 0.5f;
    const bool first = t60::first_step();
    const bool clean = after == before + half;
    // Missing first step (including a spawn), push, or changed velocity
    // leaves the actor's normal per-step result untouched.
    const float start = first && clean ? before : __builtin_nanf("");
    const float origin = held(actor, site, start);
    const s32 velocity = __builtin_bit_cast(s32, speed);
    const s32 initial = t60c::heldInt(velocity, site + 1, actor);
    if (!first && clean && initial == velocity && before == origin + half)
        return origin + speed;
    return after;
}

template<class Vec>
static inline void finish(const void* actor, float x, float z, Vec& pos, const Vec& speed) {
    if (!split()) return;
    pos.x = axis(actor, 30, x, speed.x, pos.x);
    pos.z = axis(actor, 32, z, speed.z, pos.z);
}
} // namespace hybridProjectile
