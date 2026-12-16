// FORK: elapsed time is local to the stick. Game timers and gyro retain the
// simulation step, including any dt=1 camera re-entry during a transition.
#pragma once
#include "true60.h"
#include "d/d_camera_key_t60.h"

#if defined(GABI_GAME_BUILD) && GABI_T60
extern "C" __attribute__((visibility("default"))) float wwhd_fork_camera_delta();
#endif

namespace camera_delta_t60 {
inline float elapsed() {
#if defined(GABI_GAME_BUILD) && GABI_T60
    if (t60::dt() != 1.0f && t60::steps() > 1)
        return wwhd_fork_camera_delta();
#endif
    return 0.0f;
}

// Choose the camera's restore policy once per frame. A release must never
// turn rollback back on halfway through a live turn. Keep gyro-only frames
// on their original path. CalcSubjectAngle still checks the game stick itself.
inline camera_key_t60::PerCam<bool> liveAim;
inline void beginFrame() {
#if defined(GABI_GAME_BUILD) && GABI_T60
    const float x = wwhd_t60_pad.stick[2], y = wwhd_t60_pad.stick[3];
    liveAim() = elapsed() > 0 && x*x + y*y > 0.1f*0.1f;
#endif
}

inline float rateStep(bool stick) {
    const float dt = stick ? elapsed() : 0;
    return dt > 0 ? dt : t60::dt();
}

// The player's turn is accumulated. The camera's own yaw is an absolute
// offset from his facing. Only the former has units of degrees per frame.
inline float yawShare(float share, float dt, bool cameraCall) {
    return cameraCall || dt == 1.0f ? share : share * dt;
}

// Preserve sub-angle travel, including across changes in step count. Never
// carry a whole revolution at the signed wrap, or carry across a discontinuity.
struct Remainder {
    uint32_t stamp = 0;
    float degrees = 0;
    int16_t expected = 0;

    float take(uint32_t now, int16_t base) const {
        return stamp + 1 == now && base == expected ? degrees : 0.0f;
    }
    void save(uint32_t now, float requested, int16_t stored, int16_t next) {
        stamp = now;
        expected = next;
        const float unit = 360.0f / 65536.0f;
        const float error = requested - stored * unit;
        degrees = error - 360.0f * __builtin_roundf(error / 360.0f);
        if (!(__builtin_fabsf(degrees) <= unit)) degrees = 0.0f;
    }
};
inline camera_key_t60::PerCamArr<Remainder, 2> orbit;
inline camera_key_t60::PerCam<Remainder> aim;

// The player calls the camera outside camera_execute. Use the owner's
// generation-checked slot without changing the caller's current camera.
inline Remainder* aimFor(int slot) {
    if (slot < 0) return nullptr;
    const int saved = camera_key_t60::g_cur;
    camera_key_t60::g_cur = slot;
    Remainder* result = &aim();
    camera_key_t60::g_cur = saved;
    return result;
}
} // namespace camera_delta_t60
