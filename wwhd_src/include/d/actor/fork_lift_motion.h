// FORK: host-only state for predictable, single-background lifts.
#pragma once

namespace fork60::lift {
struct Pose {
    float x, y, z, vibration;
};

inline float sample(float start, float end, float fraction) {
    return fraction >= 1.f ? end : start + (end - start) * fraction;
}

struct Interval {
    unsigned actor, process, bg, frame;
    Pose start, end;

    bool matches(unsigned a, unsigned id, unsigned mesh, unsigned tag) const {
        return actor == a && process == id && bg == mesh && frame == tag;
    }
    Pose at(float t) const {
        return {sample(start.x, end.x, t), sample(start.y, end.y, t),
                sample(start.z, end.z, t), sample(start.vibration, end.vibration, t)};
    }
};

inline float floorEnd(float y, float home, float offset, bool up) {
    const float target = up ? home + 750.f : home;
    const float next = up ? y + offset : y - offset;
    return (up ? next < target : next > target) ? next : target;
}

// The original chases run at dt 1, speed first, then displacement by that new speed.
inline float chase(float x, float target, float amount) {
    const float next = x > target ? x - amount : x + amount;
    return (x > target ? next > target : next < target) ? next : target;
}
inline float liftEnd(float y, float home, float distance, float speed, bool up, float t = 1.f) {
    const float initial = speed;
    const float height = y - home;
    if (height < 50.f)
        speed = up ? chase(speed, 10.f, .3f) : chase(speed, 2.f, 1.2f);
    else if (height < distance - 50.f)
        speed = 10.f;
    else
        speed = up ? chase(speed, 2.f, 1.2f) : chase(speed, 10.f, .3f);
    // The ramps chase speed before position. The middle section sets a
    // constant speed immediately. Clip the travelled distance at the stop
    // *after* sampling, so arriving early leaves the platform at rest.
    const bool ramp = height < 50.f || height >= distance - 50.f;
    const float travel = t == 1.f ? speed : !ramp ? speed * t :
        initial * t + (speed - initial) * (t * (t + 1.f) * .5f);
    return chase(y, up ? home + distance : home, travel);
}

inline bool normalPath(int type, int smooth, int sw, int path) {
    return type == 0 && !smooth && sw == 255 && path != 255;
}
} // namespace fork60::lift
