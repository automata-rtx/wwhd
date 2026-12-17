// Physical Deku Leaf samples for the three Klft targets only. Keep the
// ordinary full sweep, effects and registration untouched for other users.
#pragma once
#include "d/fork_hybrid.h"

namespace fork60::liftwind {
struct Gust {
    unsigned step, actor, process, mask;
    short yaw;
    float x, y, z, dx, dy, dz, radius;
    template<class Target, class Point>
    bool touches(Target& target, const Point& center) const {
        const unsigned tg = target.mObjTg.mSPrm;
        if (!(tg & 1) || !(tg & mask & 14) || !(target.mTgType & 0x200000)) return false;
        const float a = center.x - x, b = center.y - y, c = center.z - z;
        const float d2 = dx*dx + dy*dy + dz*dz;
        const float t = d2 > 0 ? (a*dx + b*dy + c*dz)/d2 : 0;
        const float f = t < 0 ? 0 : t > 1 ? 1 : t;
        const float u = a-f*dx, v = b-f*dy, w = c-f*dz;
        const float r = radius + target.mSph.mRadius;
        return u*u + v*v + w*w < r*r;
    }
};
#if defined(GABI_GAME_BUILD) && GABI_T60
extern "C" __attribute__((visibility("default"))) void wwhd_fork_lift_gust(unsigned index, const Gust* g);
#endif
template<class Actor, class Shape, class Point>
inline void send(Actor* a, Shape& at, unsigned index, const Point& start, const Point& end, float r) {
#if defined(GABI_GAME_BUILD) && GABI_T60
    if (mode() != 1 || t60::steps() != 2 || t60::dt() != .5f ||
        !(at.mObjAt.mSPrm & 1) || !(at.mAtType & 0x200000) || !(r > 0)) return;
    const Gust g{t60_step_counter(), gabi::ea(a), a->mBsPcId, at.mObjAt.mSPrm, a->shape_angle.y,
                 start.x, start.y, start.z, end.x-start.x, end.y-start.y, end.z-start.z, r};
    // The third slot records the closing sender's yaw only. The collision
    // server owns eligibility for this sweep.
    wwhd_fork_lift_gust(t60::tick30() ? 2 : index, &g);
#endif
}
// The midpoint response starts on the remaining half of this interval.
// A native Move on the same target covers that sample too. Finish the
// impulse once, even if control changes before the next actor execute.
struct Contact {
    unsigned actor, process, mesh, stamp;
    unsigned hits, paid;
    short yaw;
    bool riding, tail, closed;
    float position, speed, remaining;

    template<class A> bool previous(A* a) const {
        return actor == gabi::ea(a) && process == a->mBsPcId &&
               mesh == gabi::ea(a->mpBgW) && t60_step_counter() - stamp == 1;
    }
    template<class A> void begin(A* a, short direction, bool aboard) {
        const bool resume = previous(a) && closed;
        closed = false;
        const unsigned native = (a->mSph.ChkTgHit() ? 1u : 0u) |
            (a->mWindSph[0].ChkTgHit() ? 2u : 0u) | (a->mWindSph[1].ChkTgHit() ? 4u : 0u);
        hits = native & ~(resume ? paid : 0u);
        tail = resume && paid && !hits;
        actor = gabi::ea(a);
        process = a->mBsPcId;
        mesh = gabi::ea(a->mpBgW);
        stamp = t60_step_counter();
        yaw = direction;
        riding = aboard;
    }
    template<class A, class P>
    unsigned probe(A* a, P* link, const Gust* gusts, float anchorHeight) {
        unsigned found = 0;
        for (unsigned n = 0; n < 2; ++n) {
            const auto& g = gusts[n];
            if (!link || g.actor != gabi::ea(link) || g.process != link->mBsPcId ||
                g.step != stamp) continue;
            unsigned mask = g.touches(a->mSph, a->mCenter) ? 1 : 0;
            for (int i = 0; i < 2; ++i) {
                const auto& p = a->mHimoTop[i];
                struct Point { float x, y, z; } center{p.x, p.y + anchorHeight, p.z};
                if (g.touches(a->mWindSph[i], center)) mask |= 2u << i;
            }
            if (mask && (!(found & 1) || (mask & 1))) yaw = g.yaw;
            found |= mask;
        }
        paid = found;
        closed = true;
        stamp = t60_step_counter();
        return found;
    }
};
} // namespace fork60::liftwind
