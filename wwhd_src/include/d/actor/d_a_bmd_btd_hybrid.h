// FORK: physical intervals for Gohma and Kalle Demos only.
#pragma once
#include "d/fork_hit_clock.h"
#include "d/t60_whole.h"
#include <vector>

namespace fork60::forest {
inline bool paired() {
    return mode() == 1 && t60::steps() == 2 && t60::dt() == .5f;
}
inline bool middle() { return paired() && !t60::tick30(); }

// The first half never enters the whole-actor guard. Keep its closing
// reset-flag view and original units for decisions without creating a
// 30 Hz carrier marker or restoring a picture over physical motion.
struct Decision {
    bool split;
    explicit Decision(bool active = true) : split(active && paired() && t60::tick30()) {
        if (split) {
            t60_set_dt(1.f);
            t60py_swap_begin();
        }
    }
    ~Decision() {
        if (split) {
            t60py_swap_end();
            t60_set_dt(.5f);
        }
    }
};

// The legacy scratch area stops saving the blend source at 128 joints.
// Keep the same protection on larger skeletons without a global size cap.
template<class M> inline void calc(M* m) {
    const unsigned t=m->mpTransformInfo, q=m->mpQuat;
    const unsigned n=t && q && m->getModel() ? m->getModel()->getModelData()->getJointNum() : 0;
    if (n<=128) {
        t60w::morfPictureCalc(m);
        return;
    }
    std::vector<unsigned char> copy(n*0x30);
    auto* transforms=gabi::at<unsigned char>(t);
    auto* rotations=gabi::at<unsigned char>(q);
    memcpy(copy.data(),transforms,n*0x20);
    memcpy(copy.data()+n*0x20,rotations,n*0x10);
    const float dt=t60_set_dt(1.f);
    m->calc();
    t60_set_dt(dt);
    memcpy(transforms,copy.data(),n*0x20);
    memcpy(rotations,copy.data()+n*0x20,n*0x10);
}

// The physical matrices and callback outputs stay live through collision.
// Keep the native controller and blend origin for the decision pass. Its
// frame predicates are evaluated BEFORE play, including stop and loop edges.
template<class M, class V>
inline void pose(M* m, V* eye, bool play = true) {
    unsigned char clock[sizeof(m->mFrameCtrl)];
    memcpy(clock, &m->mFrameCtrl, sizeof clock);
    const float cur = m->mCurMorf, prev = m->mPrevMorf;
    if (play) m->play(eye, 0, 0);
    calc(m);
    memcpy(&m->mFrameCtrl, clock, sizeof clock);
    m->mCurMorf = cur;
    m->mPrevMorf = prev;
}

inline float ease(float value, float goal, float gain, float limit) {
    const float d = (goal - value) * gain;
    return value + .5f * (d > limit ? limit : d < -limit ? -limit : d);
}
inline short turn(short value, short goal, int divisor, int limit) {
    const int d = short(goal - value) / divisor;
    return short(value + (d > limit ? limit : d < -limit ? -limit : d) / 2);
}

// Native vertical integration in 30 Hz units, evaluated at t=1/2.
inline float halfY(float y, float v, float g, bool velocityFirst) {
    return (y + .5f * v) + (velocityFirst ? .375f : -.125f) * g;
}

// Host storage must never contain guest big-endian fields.
struct Point {
    float x,y,z;
    template<class V> void read(const V& p) { x=p.x; y=p.y; z=p.z; }
    template<class V> void write(V& p) const { p.x=x; p.y=y; p.z=z; }
};
struct Flight {
    Point start, half;
    float vy;
    template<class P, class V>
    void advance(P& p, V& v, float gravity, bool first) {
        start.read(p);
        vy = v.y;
        p.x = start.x + .5f * v.x;
        p.z = start.z + .5f * v.z;
        p.y = halfY(start.y, vy, gravity, first);
        v.y = vy + .5f * gravity;
        half.read(p);
    }
    template<class P, class V>
    void finish(P& p, V& v, float gravity, bool first) {
        // Accumulate from the native origin, retaining any displacement
        // and impulse applied at the intermediate contact.
        float impulse = v.y - (vy + .5f * gravity);
        p.x = start.x + v.x + (p.x - half.x);
        p.z = start.z + v.z + (p.z - half.z);
        p.y = start.y + (first ? vy + gravity : vy) + (p.y - half.y) + .5f * impulse;
        v.y = vy + gravity + impulse;
    }
};
struct Pair {
    unsigned owner, stamp;
    bool valid;
    void begin(unsigned id) {
        owner = id;
        stamp = hit_clock::stamp();
        valid = true;
    }
    bool finish(unsigned id) {
        const bool match = valid && owner == id && hit_clock::stamp() - stamp == 1;
        valid = false;
        return match;
    }
};

// The producer and reader can live in separate fast-build DLLs. Use
// latches keyed by the guest target and validate BOTH process lifetimes.
// Requests expire after the corresponding closing step. Acknowledgement
// lets DR2 finish its own landing even when the hit reader ran first.
namespace rock {
inline unsigned bits(float value) {
    unsigned word;
    memcpy(&word, &value, sizeof word);
    return word;
}
inline unsigned key(unsigned target) { return target ^ 0xD2060000u; }
template<class D>
inline void publish(unsigned target, unsigned id, D* dragon) {
    const unsigned k = key(target);
    wwhd_t60_latch_set(k, hit_clock::stamp());
    wwhd_t60_latch_set(k+1, id);
    wwhd_t60_latch_set(k+2, gabi::ea(dragon));
    wwhd_t60_latch_set(k+3, dragon->mBsPcId);
    wwhd_t60_latch_set(k+4, bits(dragon->mRockPos.y));
    wwhd_t60_latch_set(k+5, bits(dragon->speed.y));
}
inline bool due(unsigned target, unsigned id, unsigned stamp) {
    const unsigned k = key(target);
    return wwhd_t60_latch_pending(k, stamp) && wwhd_t60_latch_pending(k+1, id);
}
template<class D>
inline bool matches(unsigned target, D* dragon) {
    const unsigned k = key(target);
    return dragon && dragon->mRockState == 1 && // DR2_ROCK_FALL
        wwhd_t60_latch_pending(k+2, gabi::ea(dragon)) &&
        wwhd_t60_latch_pending(k+3, dragon->mBsPcId) &&
        wwhd_t60_latch_pending(k+4, bits(dragon->mRockPos.y)) &&
        wwhd_t60_latch_pending(k+5, bits(dragon->speed.y));
}
} // namespace rock

// A protection interval started by a read on the first half counts on
// following first halves. A normal write at close supersedes that schedule.
struct Protection {
    unsigned id;
    int expected;
    template<class T> void start(unsigned actor, T& timer) {
        id = actor;
        expected = timer;
    }
    template<class T> bool count(unsigned actor, T& timer, bool first) {
        if (actor != id || timer != expected) expected = 0;
        if (!expected) return false;
        if (first) {
            timer = --expected;
        }
        return true;
    }
};
} // namespace fork60::forest
