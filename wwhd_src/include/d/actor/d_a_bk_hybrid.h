// FORK: shared Bokoblin, Moblin and Darknut visual and combat opportunities.
#pragma once
#include "d/fork_hit_clock.h"
#include <unordered_map>

namespace fork60::enemy {
inline bool pair() {
    return t60::dt() == .5f && t60::steps() == 2 && mode() == 1;
}
inline bool midpoint() {
    return pair() && t60::first_step() && !t60::tick30();
}

// The Bokoblin reads the weapon in fight and counts in exec. These
// units cannot share private statics. Carry the late phase for exactly
// five counts using the port latch, without changing the guest timer.
template<class Timer>
inline void attackWait(Timer& wait, unsigned id) {
    wait = 5;
    if (pair()) {
        // Keep the actor and the live step separate. A recycled slot can
        // otherwise match a stale XOR of the two after a pause.
        const unsigned key = gabi::ea(&wait);
        wwhd_t60_latch_set(key, id);
        const unsigned now = hit_clock::stamp();
        wwhd_t60_latch_set(key + 1, t60::tick30() ? now : ~now);
    }
}
template<class Timer>
inline void countAttackWait(Timer& wait, unsigned id, bool first) {
    if (!wait) return;
    bool due = first;
    const unsigned key = gabi::ea(&wait);
    if (pair() && wwhd_t60_latch_pending(key, id) &&
        wwhd_t60_latch_pending(key + 1, hit_clock::stamp() - 1)) {
        due = t60::tick30();
        if (!due || wait > 1)
            wwhd_t60_latch_set(key + 1, hit_clock::stamp());
    }
    if (due) wait = wait - 1;
}

// Execute and movement can be separate units. The whole timer counts at the
// start of the pair, but a final tick of cooldown still covers its midpoint.
template<class Timer>
inline void beforeCount(Timer& timer, bool blocked = false) {
    if ((timer == 1 || blocked) && midpoint())
        wwhd_t60_latch_set(gabi::ea(&timer), t60_step_counter());
}
template<class Timer>
inline bool ready(Timer& timer) {
    return timer == 0 && !wwhd_t60_latch_pending(gabi::ea(&timer), t60_step_counter());
}

// FORK: a midpoint Move is consumed on the closing execute. Starting a
// four-tick protection window there and counting on the next first step
// would remove 1/60 s. Only timers actually written by that damage read
// move to the closing phase. Discard stale or externally reset timers.
struct HitClock {
    unsigned id, stamp;
    int expected;
};
inline std::unordered_map<const void*, HitClock> lateHits;
template<class Timer>
static void countHit(unsigned id, Timer& field, bool first) {
    const int value = field;
    bool due = first;
    if (!lateHits.empty()) {
        auto it = lateHits.find(&field);
        if (it != lateHits.end()) {
            auto& clock = it->second;
            const unsigned now = hit_clock::stamp();
            // The first live step after hit stop can cover an entire
            // tick. Count it once and keep the closing phase on return.
            const bool full = mode() == 1 && t60::steps() == 1 && t60::dt() == 1.f;
            if ((pair() || full) && clock.id == id && value == clock.expected &&
                now - clock.stamp <= 1) {
                if (now == clock.stamp) return;
                due = t60::tick30();
                clock.stamp = now;
                if (due && --clock.expected == 0) lateHits.erase(it);
            } else lateHits.erase(it);
        }
    }
    if (value != 0 && due) field = static_cast<short>(value-1);
}

template<class Timer>
struct HitWindow {
    unsigned id;
    Timer *a, *b, *c;
    int first, second, third;
    HitWindow(unsigned process, Timer& x, Timer& y, Timer& z)
        : id(process), a(&x), b(&y), c(&z), first(x), second(y), third(z) {}
    void observe(Timer* t, int before) const {
        const int after = *t;
        if (after == before) return;
        if (after > 0 && pair() && t60::tick30())
            lateHits[t] = {id, hit_clock::stamp(), after};
        else
            lateHits.erase(t);
    }
    void finish() const {
        if (!pair()) return;
        observe(a,first);
        observe(b,second);
        observe(c,third);
    }
};

enum class Check { Patrol, Stand, Attack };
struct Sample {
    unsigned step, actorId, targetId;
    const void* target;
    int action, mode;
    Check check;
};

// Both halves of each decision run in the same unit. Keep only qualifying
// samples and consume once, only on the immediately following simulation
// step. A held/cancelled dispatch cannot donate evidence to a later one.
template<class A, class R, class T>
static bool earlier(A* actor, R& reaction, T* target, Check check, bool eligible) {
    if (!pair() || !target) return false;
    static std::unordered_map<const void*, Sample> samples;
    const unsigned step = t60_step_counter();
    if (midpoint()) {
        if (eligible)
            samples[actor] = {step, actor->mBsPcId, target->mBsPcId, target,
                              reaction.mAction, reaction.mMode, check};
        else
            samples.erase(actor);
        return false;
    }
    if (!t60::tick30()) return false;
    auto it = samples.find(actor);
    if (it == samples.end()) return false;
    const Sample s = it->second;
    samples.erase(it);
    return step - s.step == 1 && s.check == check && s.actorId == actor->mBsPcId &&
           s.target == target && s.targetId == target->mBsPcId &&
           s.action == reaction.mAction && s.mode == reaction.mMode;
}

inline bool inBand(float distance, float range) {
    return distance < range + 62.5f && distance > range - 62.5f;
}

// The real view tests also write mPlayerInView, an input to the next
// background check. A past sighting can alert the enemy, but must not
// assert current visibility through a wall. Sound remains a separate event.
template<class A, class R, class View>
static bool notice(A* actor, R& reaction, Check check, bool end, View visible) {
    if (!pair()) return end && visible();
    auto* target = static_cast<fopAc_ac_c*>(reaction.mpLookTarget);
    const unsigned char saved = reaction.mPlayerInView;
    const bool seen = target && visible();
    if (!end) reaction.mPlayerInView = saved;
    const bool prior = earlier(actor, reaction, target, check, seen);
    return end && (seen || prior);
}
} // namespace fork60::enemy
