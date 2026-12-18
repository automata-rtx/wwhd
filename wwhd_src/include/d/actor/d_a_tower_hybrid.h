// Hybrid physics shared only by the two tower fights. Units are native frames.
#pragma once
#include "d/fork_hit_clock.h"
#include "d/actor/fork_boss_attack.h"

namespace fork60::tower {
// Cross-unit rendezvous uses runtime latches. These are host namespace
// keys ("BST" + parity), never dereferenced or stored in guest memory.
inline unsigned fightKey(unsigned step) { return 0x42535400u | (step&1); }
inline void headActive() {
    unsigned now=fork60::hit_clock::stamp();
    wwhd_t60_latch_set(fightKey(now),now);
}
inline bool inFight() {
    unsigned now=fork60::hit_clock::stamp();
    return wwhd_t60_latch_pending(fightKey(now),now) ||
           wwhd_t60_latch_pending(fightKey(now-1),now-1);
}
struct Native {
    float dt;
    Native() : dt(t60_set_dt(1.f)) {}
    ~Native() { t60_set_dt(dt); }
};

// Only uninterrupted, adjacent samples of this actor may share a command.
struct Sample {
    unsigned address, id, step;
    template<class A> void mark(A* a) {
        address = gabi::ea(a);
        id = a->mBsPcId;
        step = fork60::hit_clock::stamp();
    }
    template<class A> bool follows(A* a) const {
        return address == gabi::ea(a) && id == unsigned(a->mBsPcId) &&
               step + 1 == fork60::hit_clock::stamp();
    }
};
struct Point {
    float x,y,z;
    template<class V> void get(const V& v) { x=v.x; y=v.y; z=v.z; }
    template<class V> bool same(const V& v) const { return v.x==x && v.y==y && v.z==z; }
    template<class V> void put(V& v) const { v.x=x; v.y=y; v.z=z; }
};

// Keep the original launch vector for damage. The second probe starts at
// the checked point, even when a wall is close to the end of the interval.
struct Flight : Sample {
    Point start, mid, speed;
    template<class A, class V> bool advance(A* a, V& p, const V& v, bool first) {
        if (first) {
            mark(a);
            start.get(p);
            speed.get(v);
            p.x = start.x + speed.x*.5f;
            p.y = start.y + speed.y*.5f;
            p.z = start.z + speed.z*.5f;
            mid.get(p);
            return true;
        }
        if (!follows(a)) return false;
        address = 0;
        if (mid.same(p) && speed.same(v)) {
            p.x = start.x + speed.x;
            p.y = start.y + speed.y;
            p.z = start.z + speed.z;
        } else {
            p.x += v.x*.5f;
            p.y += v.y*.5f;
            p.z += v.z*.5f;
        }
        return true;
    }
};

// Only the owning translation unit reads or writes each array.
// An interval started on the intermediate sample must expire on that
// phase too. An action writing its own timer takes back the native clock.
struct Cooldown : Sample {
    int expected;
    template<class A, class T> bool tick(A* a,T& timer,bool first) {
        if (!boss::paired() || !follows(a) || !expected || expected!=timer) {
            address=0;
            return false;
        }
        if (first) timer=--expected;
        mark(a);
        return true;
    }
    template<class A> void start(A* a,int value) {
        mark(a);
        expected=value;
    }
};
struct Played : Sample {
    unsigned anm;
    float frame;
    Cooldown immune,sound,shake;
    bool caught;
};
[[maybe_unused]] static Played bstPlayed[3]{};
[[maybe_unused]] static Flight beamPaths[10]{}, gustPaths[10]{};
[[maybe_unused]] static Sample maskSteps[4]{}, featherSteps[40]{};

inline float travel(float v, float g, float dt, bool gravityFirst=false) {
    return dt*v + g*dt*(dt + (gravityFirst ? 1.f : -1.f))*.5f;
}
inline short angleHalf(short start, short end) {
    return short(start + short(end-start)/2);
}
// Evaluate one native steering increment, spend its first half, and
// re-evaluate against the live target on close. Keep checked old.pos for
// the next line test. Never rebase a component corrected by the world.
struct Axis {
    float start, middle, velocity, halfSpeed;
    bool changed;
    void begin(float p, float v) { start=p; velocity=v; }
    template<class F> void split(F& p, F& v, float bend) {
        halfSpeed = velocity + (float(v)-velocity)*.5f;
        middle = start + (float(p)-start)*.5f + bend;
        p=middle;
        v=halfSpeed;
    }
    template<class F> void resume(F& p, F& v) {
        changed = p!=middle || v!=halfSpeed;
        if (!changed) { p=start; v=velocity; }
        else { start=p; velocity=v; }
    }
    template<class F> void finish(F& p,F& v) {
        if (changed) split(p,v,0.f);
    }
};
struct Angles {
    short x,y,z;
    template<class V> void get(V& a) { x=a.x; y=a.y; z=a.z; }
    template<class V> void half(V& a) const {
        a.x=angleHalf(x,a.x); a.y=angleHalf(y,a.y); a.z=angleHalf(z,a.z);
    }
    template<class V> void put(V& a) const { a.x=x; a.y=y; a.z=z; }
};
struct Motion : Sample {
    Axis x,y,z;
    Angles turn,shape;
    float speed, ramp;
    int action, state;
    template<class A> void begin(A* a, int act, int sub, float rate) {
        mark(a);
        action=act; state=sub;
        auto& p=a->current.pos;
        x.begin(p.x,a->speed.x); y.begin(p.y,a->speed.y); z.begin(p.z,a->speed.z);
        turn.get(a->current.angle); shape.get(a->shape_angle);
        speed=a->speedF; ramp=rate;
    }
    template<class A, class F> void half(A* a,F& rate,float bend=0.f,float drag=0.f) {
        auto& p=a->current.pos;
        x.split(p.x,a->speed.x,drag*x.velocity);
        y.split(p.y,a->speed.y,bend);
        z.split(p.z,a->speed.z,drag*z.velocity);
        turn.half(a->current.angle); shape.half(a->shape_angle);
        a->speedF=speed+(float(a->speedF)-speed)*.5f;
        rate=ramp+(float(rate)-ramp)*.5f;
    }
    template<class A, class F> bool resume(A* a,int act,int sub,F& rate) {
        if (!follows(a) || action!=act || state!=sub) return false;
        address=0;
        auto& p=a->current.pos;
        x.resume(p.x,a->speed.x); y.resume(p.y,a->speed.y); z.resume(p.z,a->speed.z);
        turn.put(a->current.angle); shape.put(a->shape_angle);
        a->speedF=speed; rate=ramp;
        return true;
    }
    template<class A> void finish(A* a) {
        auto& p=a->current.pos;
        x.finish(p.x,a->speed.x); y.finish(p.y,a->speed.y); z.finish(p.z,a->speed.z);
    }
};

template<class S> bool pending(S& s) {
    return (unsigned(s.mObjTg.mRPrm) & 1) != 0 ||
           (unsigned(s.mObjAt.mRPrm) & 1) != 0 ||
           (unsigned(s.mObjCo.mRPrm) & 1) != 0;
}
} // namespace fork60::tower
