// FORK: the resting flower has six rigid backgrounds. Falling, bouncing,
// forced demo placement and a hidden floor still require the native move.
#pragma once
#include "d/fork_hit_clock.h"

namespace fork60::flower {
template<class Flower>
inline bool supported(Flower* a) {
    if (mode() != 1 || t60::steps() != 2 || a->mMode != 3 || a->mDemoMode ||
        (a->mSubMode != 3 && a->mSubMode != 4) || a->mBgOffTimer ||
        a->mPetalAngle > 0 || a->mPetalAngle < -0x4000 ||
        a->speedF != 0 || a->gravity > 0 || a->current.pos.y != a->mGroundY ||
        (a->speed.y != 0 && a->speed.y != a->gravity))
        return false;
    for (auto& bg : a->pm_bgw)
        if (!bg || !bg->ChkUsed()) return false;
    return true;
}

// The ground clamp in damage() is strict (<). At equality, speed.y
// alternates between zero and gravity. Both leave the support at ground.
// The divisor-16 tilt ease leaves a signed remainder below 16 forever.
inline short tilt(short start) {
    int step = short(-int(start)) / 16;
    return short(start + (step > 512 ? 512 : step < -512 ? -512 : step) / 2);
}

// damage() uses a divisor of one with a capped angle change. Sample the
// same hinge, including the last short stroke, before the animation advances.
inline short hinge(short start, int cap) {
    int left = int(start) + 0x4000;
    return cap > 0 ? short(start - (left < cap ? left : cap) / 2) : start;
}

// A rider can touch several petals in one step. One Link pull per step,
// and only the remaining half budget if the same catch continues at close.
struct Pull {
    unsigned flower, rider, step;
    bool valid, first;
    float spend(unsigned owner, unsigned player, bool middle, bool caught) {
        const unsigned now = hit_clock::stamp();
        bool same = valid && flower == owner && rider == player;
        if (same && step == now) return 0;
        bool paired = same && first && caught && now - step == 1;
        *this = {owner, player, now, true, middle};
        return middle || paired ? .5f : 1.f;
    }
};
static Pull pull{};

struct Stroke {
    unsigned owner, step;
    short start, angle, pitch, roll;
    bool valid;
    template<class Flower>
    void stop(Flower* a, bool enabled) {
        if (valid && enabled && owner == a->mBsPcId && hit_clock::stamp() - step == 1 &&
            a->mMode == 3 && a->mSubMode == 4 && a->mFlowerState == 3 &&
            a->mRideCaught && a->mPetalAngle == start) {
            a->mPetalAngle = angle;
            a->shape_angle.x = pitch;
            a->shape_angle.z = roll;
        }
        valid = false;
    }
};
static Stroke stroke{};

// The callback and execute can be localized separately. Keep the closing
// date and process ID independent so a reused timer address cannot alias
// an older contact. A mismatch consumes a runtime latch.
inline unsigned hideKey(unsigned timer) { return timer ^ 0xB4D00000u; }
inline void hide(unsigned timer, unsigned owner, bool middle) {
    const unsigned k = hideKey(timer), now = hit_clock::stamp();
    wwhd_t60_latch_set(k, now + middle);
    wwhd_t60_latch_set(k+1, owner);
    wwhd_t60_latch_set(k+2, now);
}
} // namespace fork60::flower
