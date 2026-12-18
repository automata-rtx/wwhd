// Hybrid physical turns for the two encounters. The native action still
// runs once. Save only the operands of continuous, once-per-tick filters.
// Never restore a collider, hit, holder, terrain result or action.
#pragma once
#include "d/fork_hit_clock.h"
#include "d/fork_hybrid.h"
#include <unordered_map>
#include <cstring>

namespace sandStep {
inline bool pair() { return fork60::mode()==1 && t60::steps()==2 && t60::dt()==.5f; }
inline bool middle() { return pair() && !t60::tick30(); }
inline int phase(int tick,int rate) { return tick*rate+(middle() ? rate/2 : 0); }

// A hookshot outside these rooms can still meet a whole-rate target.
// Publish via the runtime latch, not a TU-local flag (fast builds).
constexpr unsigned encounterKey=0xbadad300u;
inline void encounter() {
    if (pair() && t60::tick30()) wwhd_t60_latch_set(encounterKey,fork60::hit_clock::stamp());
}
inline bool hookPair(unsigned actor) {
    if (!pair()) return false;
    const unsigned key=actor+0xd637; // inside this hook's sight capsule
    if (middle()) {
        if (!wwhd_t60_latch_pending(encounterKey,fork60::hit_clock::stamp()-1)) return false;
        wwhd_t60_latch_set(key,fork60::hit_clock::stamp()+1);
    }
    return middle() || wwhd_t60_latch_pending(key,fork60::hit_clock::stamp());
}

template<class Shape> inline bool pending(const Shape& s) {
    return (s.mObjAt.mRPrm | s.mObjTg.mRPrm) & 1;
}
template<class Shape, class Set> inline void submit(Shape& s, Set set) {
    if (!pending(s)) set(&s);
}

// A response can start on either half. Keep the integer duration in the
// guest, ticking at the phase of that response, even through actor pause.
// A native replacement (e.g. hook protection) owns its original phase.
struct Timer {
    unsigned id;
    int expected;
    static auto& table() {
        static std::unordered_map<const void*,Timer> t;
        return t;
    }
    template<class T> static void started(unsigned id,T& value) {
        if (middle() && value>0) table()[&value]={id,int(value)};
    }
    template<class T> static void tick(unsigned id,T& value,bool opening) {
        auto& t=table();
        auto it=t.find(&value);
        if (it!=t.end()) {
            const bool split=fork60::mode()==1 && t60::steps()==2;
            if (split && it->second.id==id && it->second.expected==value) {
                if (opening) {
                    --value;
                    if (--it->second.expected==0) t.erase(it);
                }
                return;
            }
            t.erase(it);
        }
        if (!opening && value) --value;
    }
};

// Read an accepted target once before reusing the native slot. A veto or
// an ineligible phase leaves the slot alone until its regular reader.
template<class Shape,class Read> inline bool receive(Shape& shape,bool enabled,Read read) {
    if (!enabled || !(shape.mObjTg.mRPrm&1) || !shape.ChkTgHit()) return false;
    read();
    shape.ClrTgHit();
    return true;
}

// Actor memory is guest-endian. Keep host snapshots out of the ABI.
// Re-evaluate a filter from the original operand only if no outside
// writer changed its result. E.g. a new hook placement wins.
template<class T> struct Operand {
    unsigned char initial[sizeof(T)], mid[sizeof(T)];
    void begin(const T& v) { std::memcpy(initial,&v,sizeof v); }
    void end(const T& v) { std::memcpy(mid,&v,sizeof v); }
    bool same(const T& v) const { return !std::memcmp(mid,&v,sizeof v); }
    bool resume(T& v) const {
        if (!same(v)) return false;
        std::memcpy(&v,initial,sizeof v);
        return true;
    }
};

// Keep frame tests, isStop and checkPass on the decision clock while
// actually playing and calculating the skeleton every half. A new clip
// selected at close takes its own initial native step.
struct Clip {
    unsigned addr=0, anim=0;
    unsigned char start[16], half[16];
    void open(unsigned m) {
        addr=m;
        anim=gabi::load<unsigned>(m+0x94);
        std::memcpy(start,gabi::at<unsigned char>(m+0x98),16);
    }
    void decision(unsigned m) {
        if (!addr || addr!=m || gabi::load<unsigned>(m+0x94)!=anim) { addr=0; return; }
        auto* ctrl=gabi::at<unsigned char>(m+0x98);
        std::memcpy(half,ctrl,16);
        std::memcpy(ctrl,start,16);
    }
    template<class Play> void play(unsigned m, Play run) {
        if (addr && addr==m && gabi::load<unsigned>(m+0x94)==anim &&
            !std::memcmp(gabi::at<unsigned char>(m+0x98),start,16)) {
            std::memcpy(gabi::at<unsigned char>(m+0x98),half,16);
            const float dt=t60_set_dt(.5f);
            run();
            t60_set_dt(dt);
        } else run();
    }
};

// At t=.5 the sums of the original discrete displacements have gravity
// coefficients 3/8 (gravity first) and -1/8 (move first).
inline float rise(float vy, float g, bool first=true) {
    return .5f*vy + (first ? .375f : -.125f)*g;
}
inline short halfTurn(short start, short end) {
    return short(start + short(end-start)/2);
}
struct Pair {
    unsigned id=0, stamp=0;
    Clip clip;
    template<class State, class Actor> static State* take(Actor* actor) {
        static std::unordered_map<unsigned,State> states;
        const unsigned key=gabi::ea(actor);
        if (middle()) {
            auto& s=states[key];
            s=State{};
            s.id=actor->mBsPcId;
            s.stamp=fork60::hit_clock::stamp();
            return &s;
        }
        auto it=states.find(key);
        if (it==states.end()) return nullptr;
        auto& s=it->second;
        if (!t60::tick30() || s.id!=actor->mBsPcId || s.stamp+1!=fork60::hit_clock::stamp()) {
            states.erase(it);
            return nullptr;
        }
        s.stamp=~0u;
        return &s;
    }
};

// Move on the actual half arc and correct terrain there. On a clean
// interval the action sees the original operands for native acceleration,
// steering and range checks. CrrPos must start its next sweep at the
// checked midpoint. A blocked axis retains the correction and consumes
// only the remaining travel.
struct Motion : Pair {
    Operand<cXyz> pos, speed;
    Operand<csXyz> angles, shape;
    float dx=0, dy=0, dz=0, mx=0, my=0, mz=0, x0=0, y0=0, z0=0;
    bool moved=false, contact=false, residual=false;
    template<class Actor> void begin(Actor& a) {
        x0=a.current.pos.x; y0=a.current.pos.y; z0=a.current.pos.z;
        pos.begin(a.current.pos);
        speed.begin(a.speed);
        angles.begin(a.current.angle);
        shape.begin(a.shape_angle);
    }
    template<class Actor> void move(Actor& a,float vx,float vz) {
        float vy=a.speed.y, g=a.gravity;
        dx=vx*.5f;
        dz=vz*.5f;
        dy=vy+g<=-100.f ? -50.f : rise(vy,g);
        a.speed.set(vx,vy+g<=-100.f ? -100.f : vy+.5f*g,vz);
        a.current.pos.x+=dx;
        a.current.pos.y+=dy;
        a.current.pos.z+=dz;
        moved=true;
    }
    template<class Actor> void end(Actor& a) {
        mx=a.current.pos.x; my=a.current.pos.y; mz=a.current.pos.z;
        pos.end(a.current.pos);
        speed.end(a.speed);
        angles.end(a.current.angle);
        shape.end(a.shape_angle);
    }
    template<class Actor> void resume(Actor& a) {
        angles.resume(a.current.angle);
        shape.resume(a.shape_angle);
        if (!moved) return;
        if (!pos.same(a.current.pos)) contact=true;
        if (!speed.resume(a.speed)) {
            // Collision/holder supplied a new midpoint velocity. The native
            // tail adds a whole g, of which only half remains.
            a.speed.y-=.5f*a.gravity;
            contact=true;
        }
        if (!contact) pos.resume(a.current.pos);
        else residual=true;
    }
    template<class Actor, class Move> static void finish(Motion* s,Actor& a,Move run) {
        if (!s || !s->moved) { run(); return; }
        const float x=a.speed.x,y=a.speed.y,z=a.speed.z;
        if (s->residual) {
            a.speed.set(x*.5f,y<=-100.f ? -50.f : .5f*y+.125f*a.gravity,z*.5f);
        } else {
            // Decision may set an absolute height (hover) or launch.
            // Spend the remainder from the live first leg. Do not sweep
            // the opening half again or discard a collision correction.
            const float ex=a.current.pos.x+x, ey=a.current.pos.y+y, ez=a.current.pos.z+z;
            a.current.pos.set(s->mx,s->my,s->mz);
            a.speed.set(ex-s->mx,ey-s->my,ez-s->mz);
        }
        run();
        a.speed.set(x,y,z);
    }
};
} // namespace sandStep
