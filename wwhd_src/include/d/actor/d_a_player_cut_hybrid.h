// FORK: ground sword cuts with a buffered checkNextMode(1) exit.
#pragma once
#include "d/actor/d_a_player_hybrid.h"
#include "d/fork_hit_clock.h"

namespace hybridLink::cut {
inline bool fullStep() {
    return t60::steps() == 1 && t60::dt() == 1.f && fork60::mode() == 1;
}

template<class L> inline bool active(const L* p) {
    if (!split() || p->mDemo.mDemoType || p->mEquipItem != 0x103) return false;
    const int proc = p->mCurProc;
    return (proc >= 0x41 && proc <= 0x44) || proc == 0x47 || proc == 0x4a; // A/F/R/L, ExA, Kesa
}

// A procedure change can fall in either half. Count from the cut's last
// timer refresh, including the final zero-to-clear interval in execute.
struct Combo {
    const void* player;
    uint32_t id, stamp;
    bool half;

    template<class L> bool count(const L* p, bool normal) {
        if (!split() || !p->mCutComboCount || p->mDemo.mDemoType) {
            player = nullptr;
            return normal;
        }
        const auto now = fork60::hit_clock::stamp();
        if (active(p)) {
            *this = {p, p->mBsPcId, now, false};
            return false; // the body refreshes it this step
        }
        if (player != p || id != p->mBsPcId || now - stamp != 1) {
            player = nullptr;
            return normal;
        }
        stamp = now;
        half = !half;
        return !half;
    }
};

// The lunge and speed decay are a single original impulse per two
// movement shares, starting on the first play after init, in either phase.
struct Impulse {
    const void* player;
    uint32_t id, stamp;
    int proc;
    float frame, rate;
    bool straddled;

    template<class L> bool matches(const L* p) const {
        return player == p && id == p->mBsPcId && proc == p->mCurProc;
    }

    // A single live update after hit stop can span the second half of
    // one impulse and the first half of the next. Frozen steps don't play.
    template<class L> bool resume(const L* p) const {
        if (!fullStep() || !matches(p) || p->mDemo.mDemoType || p->mEquipItem != 0x103 ||
            fork60::hit_clock::stamp() - stamp != 1) return false;
        const auto& fc = p->mFrameCtrlUnder[0];
        return rate == fc.mRate && frame + rate == fc.mFrame;
    }

    template<class L> bool due(const L* p) {
        const auto now = fork60::hit_clock::stamp();
        const bool full = fullStep();
        if (!full && matches(p) && now - stamp == 1) return false;
        const auto& fc = p->mFrameCtrlUnder[0];
        *this = {p, p->mBsPcId, now, p->mCurProc, fc.mFrame, fc.mRate, full};
        return true;
    }
    template<class L> bool splitMove(const L* p) const {
        return straddled && fullStep() && matches(p) && stamp == fork60::hit_clock::stamp();
    }
};
inline Impulse impulse{};

// J3D adds from the start of each pair. Ten uninterrupted half plays
// from 4 at 1.2 can finish at 9.999999 or 10 depending on entry phase.
// Resolve an exact end only with a matching sequence of actual plays.
struct Window {
    const void* player;
    uint32_t id, stamp;
    int proc, plays;
    float rate, last, base;

    template<class L> bool open(const L* p, float frame, float speed, float end) {
        const auto now = fork60::hit_clock::stamp();
        const bool full = fullStep();
        if (player != p || id != p->mBsPcId || proc != p->mCurProc ||
            speed != rate || now - stamp != 1 ||
            (full ? frame != last + speed :
             (frame != last + speed * .5f && (t60::first_step() || frame != base + speed)))) {
            if (full || frame != 4.f + speed * .5f) {
                player = nullptr;
                return frame < end;
            }
            *this = {p, p->mBsPcId, now, p->mCurProc, 0, speed, 4.f, 4.f};
        }
        base = last;
        last = frame;
        stamp = now;
        plays += full ? 2 : 1;
        return frame < end && 4.f + rate * (.5f * plays) != end;
    }
};
} // namespace hybridLink::cut
