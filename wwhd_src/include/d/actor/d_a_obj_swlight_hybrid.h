// FORK: elapsed exposure and power of one moon/sun switch.
#pragma once
#include "d/actor/fork_puzzle.h"
#include "d/fork_beam.h"

namespace hybridPuzzle {
struct Light {
    bool halfLit;
    bool halfPower, rising;
    float start, midway;

    // The twentieth lit tick already includes the first chase. Count
    // 19 ticks without power, then charge on both halves of tick 20.
    bool expose(daObjSwlight::Act_c* a, bool lit) {
        if (!lit) {
            halfLit = false;
            a->mLightTimer = 20;
            return false;
        }
        int remaining = a->mLightTimer;
        if (remaining > 0) {
            halfLit = !halfLit;
            if (!halfLit) a->mLightTimer = remaining - 1;
        }
        return remaining <= 1;
    }

    // Re-evaluate a complete uninterrupted addition from its start.
    // 60 float additions of 1/60 would leave the switch short of 1.
    bool chase(daObjSwlight::Act_c* a, bool up) {
        constexpr float rate = 0.033333335f;
        float value = a->mPower;
        const bool finish = halfPower && rising == up && value == midway;
        if (!finish) {
            start = value;
            rising = up;
        }
        const float next = start + (up ? rate : -rate) * (finish ? 1.f : .5f);
        const bool arrived = up ? next >= 1.f : next <= 0.f;
        halfPower = !finish && !arrived;
        midway = arrived ? (up ? 1.f : 0.f) : next;
        a->mPower = midway;
        return arrived;
    }

    bool triangles(daObjSwlight::Act_c* a) {
        // A closing hit pays for one sample only. Each source now
        // publishes an independent, clipped midpoint or leaves it dark.
        bool hit = fork60::beam::lit(gabi::ea(a), a->mBsPcId);
        for (auto& tri : a->mTri) {
            if (!tri.ChkTgHit()) continue;
            tri.ClrTgHit();
        }
        return hit;
    }
};
static inline Light* lightClock(daObjSwlight::Act_c* a) {
    return pair() ? history<Light>(a) : nullptr;
}
} // namespace hybridPuzzle
