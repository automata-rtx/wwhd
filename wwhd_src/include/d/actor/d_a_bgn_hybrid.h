// FORK: each solver owns its own prior inputs. Never share a private
// static across bgn_exec, bgn_move, bgn_action and bgn in the fast build.
#pragma once
#include "d/actor/d_a_phantom_hybrid.h"

namespace bgn60 {
struct Constraint : phantom60::Span {
    phantom60::Point position;
    short action;
    bool detached;
};
// These constrained chains have a per-tick drop, no independent velocity.
// Evaluate each link from its last free position and the CURRENT parent.
// Never undo a cut, hit, floor clamp or change in attachment.
template<class A, class P>
static inline float source(A* a, P& p, bool cut, phantom60::Point& from) {
    static std::unordered_map<const void*,Constraint> inputs;
    from.read(p);
    if (!phantom60::pair()) return 1.f;
    auto& old = inputs[&p];
    if (phantom60::middle()) {
        old.begin(a);
        old.position=from;
        old.action=a->mAction;
        old.detached=cut;
    } else if (old.follows(a) && old.detached==cut && old.action==a->mAction) {
        from=old.position;
        return 1.f;
    }
    return .5f;
}

// HD computes the travel limit before accelerating it. Both x and z
// consume that limit even though the speed itself advances every half.
struct Command : phantom60::Span {
    float speed;
    short action;
};
template<class A> static inline float limit(A* a) {
    static std::unordered_map<const void*, Command> commands;
    if (!phantom60::pair()) return a->mMoveSpeed;
    auto& c = commands[a];
    if (phantom60::middle()) {
        c.begin(a);
        c.action = a->mAction;
        c.speed = a->mMoveSpeed;
    }
    return c.follows(a) && c.action == a->mAction ? c.speed : float(a->mMoveSpeed);
}

struct Chest : phantom60::Span {
    phantom60::Point full, previousHalf;
    bool valid;
};
inline std::unordered_map<const void*,Chest> chest;
// HD computes the chest from the root BEFORE action_main. Preserve that
// delay with the actual two previous physical samples, including rebounds.
template<class A> static inline void body(A* a) {
    if (!phantom60::pair()) return;
    auto& f=chest[a];
    if (phantom60::middle()) {
        f.full.read(a->mBodyPos);
        if (f.valid && f.id==a->mBsPcId && f.step+2==fork60::hit_clock::stamp())
            f.previousHalf.put(a->mBodyPos);
        f.begin(a);
    } else if (f.follows(a)) {
        f.previousHalf.read(a->mBodyPos);
        f.valid=true;
        f.full.put(a->mBodyPos);
    }
}
} // namespace bgn60
