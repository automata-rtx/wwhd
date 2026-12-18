// FORK: transient actor-local state, never part of a guest actor's layout.
#pragma once
#include "d/fork_hit_clock.h"
#include "d/fork_hybrid.h"
#include <unordered_map>

namespace hybridMini {
inline bool paired() { return fork60::mode() == 1 && t60::steps() == 2; }
inline bool middle() { return paired() && !t60::tick30() && t60::dt() == .5f; }

// Consume at most once, including when an actor is skipped, removed or
// replaced between halves. A new actor on the closing turn owns a full step.
template<class Actor, class State>
inline bool pair(Actor* a, State& state, bool publish = false) {
    struct Entry { unsigned id, stamp; State value; };
    static std::unordered_map<unsigned, Entry> open;
    if (!paired()) return false;
    const unsigned key = gabi::ea(a);
    if (publish) {
        open[key] = {unsigned(a->mBsPcId), fork60::hit_clock::stamp(), state};
        return false;
    }
    auto it = open.find(key);
    if (it == open.end()) return false;
    const bool valid = t60::tick30() && it->second.id == a->mBsPcId &&
                       it->second.stamp + 1 == fork60::hit_clock::stamp();
    if (valid) state = it->second.value;
    open.erase(it);
    return valid;
}

// The original adds gravity before moving. Divide the capped velocity
// change, not the acceleration beyond terminal speed. Between contacts
// y(t) = y0 + v*t + dv*t*(t+1)/2. Carry the actual post-CrrPos speed.
struct Fall {
    float dv;
    float begin(float v, float gravity) {
        float end = v + gravity;
        dv = (end < -100.f ? -100.f : end) - v;
        return advance(v);
    }
    float advance(float v) const { return v + dv * .5f; }
    float correction() const { return dv * .125f; }
};
} // namespace hybridMini
