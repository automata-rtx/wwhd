// FORK: the collision mesh, rider yaw and actor pose share one physical sample.
#pragma once
#include "d/actor/fork_surface.h"

namespace fork60::deck {
inline bool active() {
    return mode() == 1 && t60::steps() == 2 && t60::dt() == .5f;
}

inline s16 turn(s16 from, s16 to) {
    return s16(from + s16(to - from) / 2);
}

// A capped chase is linear. Otherwise split the remaining error geometrically.
inline float ease(float from, float to, float rate, float cap) {
    const float delta = to - from;
    if (delta * rate >= cap) return from + .5f * cap;
    if (delta * rate <= -cap) return from - .5f * cap;
    return from + delta * t60_ratio(rate, .5f);
}

struct Pose {
    float x, y, z, speed;
    s16 pitch, yaw, roll, heading;
    template<class A> static Pose read(A* a) {
        return {a->current.pos.x, a->current.pos.y, a->current.pos.z, a->speedF,
                a->shape_angle.x, a->shape_angle.y, a->shape_angle.z, a->current.angle.y};
    }
    template<class A> void resume(A* a, const Pose& half) const {
        auto& p = a->current.pos;
        // A placement or impulse between the samples takes precedence.
        if (p.x == half.x && p.y == half.y && p.z == half.z) {
            p.set(x, y, z);
            a->old.pos.set(x, y, z); // wake and sound use the entire interval
        }
        if (a->speedF == half.speed) a->speedF = speed;
        if (a->current.angle.y == half.heading) {
            a->current.angle.y = heading;
            a->old.angle.y = heading;
        }
        if (a->shape_angle.y == half.yaw) a->shape_angle.y = yaw;
        if (a->shape_angle.x == half.pitch) a->shape_angle.x = pitch;
        if (a->shape_angle.z == half.roll) a->shape_angle.z = roll;
    }
};

struct Interval {
    u32 actor, id, stamp;
    Pose start, half;
};

template<class A> struct Step {
    surface::Step physical;
    Step(A* a, bool ready) : physical(a, ready && a->mpBgW &&
            gabi::load<u32>(gabi::ea(a->mpBgW.get())) < 256) {}

    // Keep the midpoint available to later actors. Only the original motion
    // calculation needs its start back. Never rewind the mesh or rider state.
    template<class Sample> bool advance(A* a, Sample sample) {
        static Interval history[256]{};
        if (mode() != 1 || (!t60::tick30() && (!physical.split || physical.held)))
            return physical.midpoint();
        const u32 actor = gabi::ea(a), id = a->mBsPcId;
        const u32 now = t60_step_counter();
        if (physical.midpoint()) {
            // A registration slot can be reused during this pass. Do not
            // overwrite another actor's start, even if its mesh is gone.
            for (auto& entry : history) {
                if (entry.actor && entry.stamp == now) {
                    if (entry.actor == actor && entry.id == id)
                        break;
                    continue;
                }
                const Pose start = Pose::read(a);
                sample();
                entry = {actor, id, now, start, Pose::read(a)};
                break;
            }
            return true;
        }
        // Demo, hold, release and mixed riders can all change eligibility
        // between halves. The start belongs to the actor, even after a BG
        // release. Find it without dereferencing the old mesh.
        for (auto& entry : history) {
            if (entry.actor == actor && entry.id == id && now - entry.stamp == 1) {
                entry.start.resume(a, entry.half);
                entry.actor = 0;
                break;
            }
        }
        return false;
    }
};

// A terminal fuse may report support more than once. It is one event
// even if Acch runs twice or the rider leaves and returns while expiring.
template<class A, class Bomb> bool firstBomb(A* a, Bomb* b, int rest) {
    if (mode() != 1 || t60::steps() != 2)
        return rest <= 1;
    struct Hit { u32 deck, id, bomb, process, stamp; };
    static Hit hits[256]{};
    if (!a->mpBgW) return false;
    const u32 mesh = gabi::ea(a->mpBgW.get());
    if (!mesh || gabi::load<u32>(mesh) >= 256)
        return false;
    const u32 now = t60_step_counter();
    Hit* oldest = hits;
    for (auto& hit : hits) {
        if (hit.deck == gabi::ea(a) && hit.id == a->mBsPcId &&
            hit.bomb == gabi::ea(b) && hit.process == b->mBsPcId) {
            if (rest > 1) hit = {};
            else hit.stamp = now;
            return false;
        }
        if (!hit.deck || (oldest->deck && now - hit.stamp > now - oldest->stamp))
            oldest = &hit;
    }
    if (rest > 1) return false;
    *oldest = {gabi::ea(a), a->mBsPcId, gabi::ea(b), b->mBsPcId, now};
    return true;
}
} // namespace fork60::deck
