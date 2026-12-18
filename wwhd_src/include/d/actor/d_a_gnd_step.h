// FORK: physical half steps in the tower. Actor code is split across
// guest units. Keep each continuation with the function that produces it.
#pragma once
#include "d/fork_hit_clock.h"
#include "d/t60_whole.h"
#include <optional>

namespace kingStep {
// Only the real execute can open this scope. The dt=1 create callback
// and a closing pass with no preceding command must run a complete tick.
// Port latch, since pos_move / gnd_move / execute are private fast units.
constexpr unsigned commandKey = 0xFA60F6C0u;
inline bool physical() {
    return t60::steps() == 2 && fork60::mode() == 1 && t60::dt() == .5f;
}
inline bool pair() {
#if defined(GABI_GAME_BUILD) && GABI_T60
    return physical() || (fork60::mode() == 1 && t60::steps() == 2 &&
        wwhd_t60_latch_pending(commandKey, t60_step_counter()));
#else
    return false;
#endif
}
inline bool begin() { return pair() && !t60::tick30(); }
inline bool end() { return pair() && t60::tick30(); }

// Scope the original cLib command / decision, never an animation or CrrPos.
struct Command {
    float dt;
    Command() : dt(t60_set_dt(1.f)) {
#if defined(GABI_GAME_BUILD) && GABI_T60
        wwhd_t60_latch_set(commandKey, t60_step_counter());
#endif
    }
    ~Command() {
#if defined(GABI_GAME_BUILD) && GABI_T60
        wwhd_t60_latch_pending(commandKey, t60_step_counter() - 1);
#endif
        t60_set_dt(dt);
    }
};

struct Owner {
    unsigned actor, id, step, raw;
    void start(fopAc_ac_c* a) {
        actor = gabi::ea(a);
        id = a->mBsPcId;
        step = fork60::hit_clock::stamp();
        raw = t60_step_counter();
    }
    bool adjacent(fopAc_ac_c* a) const {
        // A stopped pair advances the raw counter but spends no motion.
        // A reset or a genuinely skipped actor turn invalidates the pair.
        return follows(a) && t60_step_counter() > raw;
    }
    bool follows(fopAc_ac_c* a) const {
        return actor == gabi::ea(a) && id == a->mBsPcId &&
               fork60::hit_clock::stamp() - step == 1;
    }
};

// A fresh reaction owns the phase at which it was read. A write from a
// different source (or actor reuse) invalidates the previous phase.
struct Timer {
    Owner owner{};
    int value = 0;
    bool closing = true;
    template<class T> void write(fopAc_ac_c* a, T& field) {
        owner.start(a);
        value = field;
        closing = t60::tick30();
    }
    template<class T> void count(fopAc_ac_c* a, T& field) {
        if (!owner.follows(a) || field != value) closing = true;
        if (field != 0 && closing == bool(t60::tick30())) field = field - 1;
        owner.start(a);
        value = field;
    }
};

inline short halfTurn(short from, short to) {
    return short(from + short(to - from) / 2);
}

// Two position additions precede one acceleration in Ganondorf's pos_move.
// At t=1/2, 2*v*t + g*t*(t-1) = v - g/4. Continue from the
// corrected midpoint if terrain or an impulse interrupts the arc.
struct Arc {
    float y, v, g, mid, speed;
    void start(float height, float velocity, float gravity) {
        y = height; v = velocity; g = gravity;
        mid = height + (velocity - gravity * .25f);
        speed = velocity + gravity * .5f;
    }
    float finish(float height, float velocity) const {
        if (height == mid && velocity == speed) return (y + v) + v;
        return height + (velocity - g * .25f);
    }
    float finalSpeed(float velocity) const {
        return velocity == speed ? v + g : velocity + g * .5f;
    }
};

// Integrate a per-frame, decelerating displacement (move, then chase
// toward zero). Reaching zero clamps the native decay for this interval.
struct Slide {
    Owner owner{};
    float last, half, rest;
    short yaw;
    float advance(fopAc_ac_c* a, float current, short angle, float loss, float& next) {
        if (owner.follows(a) && current == half && angle == yaw) {
            owner = {};
            next = last;
            return rest;
        }
        owner.start(a);
        yaw = angle;
        last = current > loss ? current - loss : 0.f;
        half = next = (current + last) * .5f;
        float first = current * .5f + (current - last) * .125f;
        rest = current - first;
        return first;
    }
};
} // namespace kingStep
