// FORK: private mechanics for Phantom and Puppet Ganon. No guest layout changes.
#pragma once
#include "d/fork_hit_clock.h"
#include "d/fork_hybrid.h"
#include "d/t60_objw.h"
#include <unordered_map>

namespace phantom60 {
inline bool pair() { return fork60::mode() == 1 && t60::steps() == 2 && t60::dt() == .5f; }
inline bool middle() { return pair() && !t60::tick30(); }

// Preserve the original Guard for creation, stock and legacy. A physical
// half must neither mark a picture step nor run animation at dt=1.
template<class A, class Run>
inline auto execute(A* a, const t60w::Ops<A>& ops, Run run) {
    if (pair()) return run();
    t60w::Guard<A> guard(a, ops);
    if (guard.skip) return decltype(run())(true);
    guard.model = true;
    return run();
}

// A hit read at either phase owns its cooldown. Count on that same
// phase thereafter, including after a pause. Entries belong to live IDs.
struct Clock { unsigned owner; bool late; };
inline std::unordered_map<const void*, Clock> clocks;
template<class T>
inline void started(T& field, unsigned id) {
    if (pair()) clocks[&field] = {id, t60::tick30()};
}
template<class T>
inline bool due(T& field, unsigned id) {
    if (!pair()) return true;
    auto it = clocks.find(&field);
    bool late = it == clocks.end() || it->second.owner != id || it->second.late;
    return late == bool(t60::tick30());
}
template<class T>
inline void count(T& field, unsigned id) {
    if (!field) return;
    if (due(field,id)) field = field - 1;
}

// Position before acceleration. In native units a half advances
// v/2 - g/8, then v becomes v + g/2. Compose twice to obtain y+v.
template<class Y, class V>
inline void fall(Y& y, V& v, float g, float dt) {
    float speed = v;
    y = float(y) + (speed * dt + (.5f * dt * (dt - 1.f)) * g);
    v = speed + dt * g;
}
template<class P, class V>
inline void travel(P& p, const V& v, float dt) {
    p.x = float(p.x) + dt * float(v.x);
    p.y = float(p.y) + dt * float(v.y);
    p.z = float(p.z) + dt * float(v.z);
}

// Native angular commands wrap in 16 bits. Split odd turns without
// losing one unit on every pair.
inline short share(short turn) {
    return !pair() ? turn : short(t60::tick30() ? turn - turn/2 : turn/2);
}
struct Point {
    float x, y, z;
    template<class P> void read(const P& p) { x=p.x; y=p.y; z=p.z; }
    template<class P> bool same(const P& p) const { return p.x==x && p.y==y && p.z==z; }
    template<class P> void put(P& p) const { p.x=x; p.y=y; p.z=z; }
};
struct Span {
    unsigned id, step;
    template<class A> void begin(A* a) { id = a->mBsPcId; step = fork60::hit_clock::stamp(); }
    template<class A> bool follows(A* a) const {
        return pair() && t60::tick30() && id == a->mBsPcId && step+1 == fork60::hit_clock::stamp();
    }
};
// A velocity-first step driven by an acceleration or a turn. Construct
// the integral from the original velocity vector and the native terminal
// command. Reuse neither a command nor its residual after a disturbance.
struct Flight : Span {
    Point start, half, velocity, target;
    float speed, baseSpeed;
    short pitch, yaw;
    template<class A> void open(A* a) {
        begin(a);
        start.read(a->current.pos);
        velocity.read(a->speed);
        baseSpeed = a->speedF;
    }
    template<class A> bool clear(A* a) const {
        return follows(a) && half.same(a->current.pos);
    }
    template<class A> void advance(A* a, bool continuous) {
        auto& p = a->current.pos;
        auto& v = a->speed;
        if (continuous) {
            p.x=start.x+float(v.x);
            p.y=start.y+float(v.y);
            p.z=start.z+float(v.z);
        } else if (middle()) {
            // t*v0 + t*(t+1)/2 * (v1-v0) at t=1/2.
            p.x=start.x+.125f*velocity.x+.375f*float(v.x);
            p.y=start.y+.125f*velocity.y+.375f*float(v.y);
            p.z=start.z+.125f*velocity.z+.375f*float(v.z);
            half.read(p);
            v.x=.5f*(velocity.x+float(v.x));
            v.y=.5f*(velocity.y+float(v.y));
            v.z=.5f*(velocity.z+float(v.z));
        } else {
            travel(p,v,.5f);
        }
    }
};
} // namespace phantom60
