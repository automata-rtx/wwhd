// FORK: Link's two gameplay steps per original frame.
#pragma once
#include "d/fork_hybrid.h"

namespace hybridLink {
static inline bool split() {
    return t60::dt() == 0.5f && t60::steps() == 2 && fork60::enabled() && fork60::step();
}

// Like procSmallJump, test the speed left by the previous frame. A half-step
// of gravity must not start the next attack or change gravity mid-frame.
static inline bool battleThreshold(bool crossed) {
    return crossed && (t60::first_step() || !split());
}

// posMoveFromFootPos adds the clamped final speed once at 30 Hz. The two
// arc terms sum to that only for equal changes of speed. At a fall cap the
// changes differ, and even in free flight two float adds can shift the apex.
struct Flight {
    const void* actor;
    uint32_t stamp;
    float startY, midY, midSpeed, gravity, limit, finalSpeed;
    double firstMove;
    bool heavy;

    bool advance(const void* player, float y, float oldSpeed, float g, float cap, bool weighted,
                 float& speed, double& move, float& fallBase) {
        if (!split() || !(g < 0.0f)) {
            actor = nullptr;
            return false;
        }
        if (t60::first_step()) {
            float end = weighted ? (float)((double)g * 2.25 + oldSpeed) : oldSpeed + g;
            const float floorSpeed = weighted ? cap * 1.5f : cap;
            if (end < floorSpeed) end = floorSpeed;
            *this = {player, t60_step_counter(), y, (float)(y + move), speed, g, cap, end, move, weighted};
            return false;
        }
        // Keep contact responses, pushes, launches and changed gravity intact.
        const bool resume = actor == player && t60_step_counter() - stamp == 1 &&
                            y == midY && oldSpeed == midSpeed && g == gravity &&
                            cap == limit && weighted == heavy;
        actor = nullptr;
        if (!resume) return false;
        speed = finalSpeed;
        move = (double)finalSpeed - firstMove;
        fallBase = startY;
        return true;
    }
};
} // namespace hybridLink
