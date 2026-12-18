// FORK: one Link, one checked midpoint. main_04 produces the sample after
// terrain correction. main_03 consumes the remaining move in the same unit.
#pragma once
#include "d/actor/d_a_player_contact_hybrid.h"
#include "d/actor/d_a_player_posadd_t60.h"
#include "d/actor/d_a_player_swimrise_t60.h"
#include "d/fork_hit_clock.h"

namespace hybridLink {
static inline bool walking(s32 proc) {
    // Wait, move, attention variants and their turns.
    return (proc >= 4 && proc <= 9) || proc == 0x17 || proc == 0x18;
}

template<class L> static inline bool ordinary(L* p) {
    return !p->mDemo.mDemoType && !p->mActorKeepGrab.mActor &&
           !(p->mNoResetFlg0 & 0x80001000u); // hover or hover boots
}

template<class L> static inline bool airborne(L* p) {
    const s32 action = p->mCurProc;
    // Let the battle procedure see real terrain before it chooses a cut.
    // BT_JUMP begins on the ground and launches only when its pose starts.
    if (battleAir(action)) return action != 0x5d || p->mProcVar6 != 0;
    // Side hop, backflip, fall, small jump and auto jump without carried glide.
    return action == 0x0a || action == 0x22 || action == 0x27 || action == 0x29 ||
           (action == 0x24 && p->mProcVar0 <= 0);
}

// A second-half departure from a newly snapped tread is consumed on
// the next pair. Keep the height for exactly one decision in either phase.
struct Departure {
    const void* player;
    u32 id, stamp;
    float height;

    template<class L> void note(L* p, float y) {
        *this = {p, gabi::load<u32>(gabi::ea(p) + 4), t60_step_counter(), y};
    }
    template<class L> float probeY(L* p) const {
        if (player == p && split() && t60_step_counter() - stamp == 1 && ordinary(p) &&
            walking(p->mCurProc) && id == gabi::load<u32>(gabi::ea(p) + 4))
            return height;
        return p->current.pos.y - p->speed.y;
    }
};
inline Departure departure{};

struct Terrain {
    const void* player;
    u32 id, stamp, tag, hits;
    s32 proc;
    bool landing, edge, water, clip, snap;

    template<class L> void checked(L* p, u32 frame, u32 before, float y, bool snapped) {
        player = nullptr;
        if (!ordinary(p)) return;
        const s32 action = p->mCurProc;
        const bool air = airborne(p) || physicalKnockback(p);
        const bool swim = action >= 0x35 && action <= 0x37;
        // A side latch or clip can already have changed the eligibility
        // bits. Only accept a crawl that actually moved this half.
        const bool crawl = (action == 0x10 || action == 0x11) && crawlStep();
        if (!air && !walking(action) && !swim && !crawl) return;
        using B = dBgS_Acch;
        const u32 flags = p->mAcch.m_flags;
        const bool ground = flags & B::GROUND_HIT;
        // setWaterY also handles sea waves without an Acch WATER_HIT.
        const bool deep = !swim && !crawl && action != 0x68 &&
                          (p->mNoResetFlg0 & 0x80) && !(p->mModeFlg & 0x42000) &&
                          p->mWaterY - p->current.pos.y > 90.0f;
        const bool landed = air && ground && !(flags & B::GRND_NONE) && p->mOldSpeed.y <= 0;
        const bool left = walking(action) && (before & B::GROUND_HIT) && !ground &&
                          !(flags & B::GRND_NONE) && p->speed.y <= 0;
        if (left) departure.note(p, y);
        if (!t60::first_step()) return;
        const bool blocked = (flags & (B::WALL_HIT | B::LINE_CHECK_HIT | B::ROOF_HIT)) ||
                             (crawl && !ground);
        // An ended wall contact must lose its polygon and angle with its bit.
        if (!landed && !left && !blocked && !deep && !snapped && !swim &&
            !(before & B::WALL_HIT)) return;
        *this = {p, gabi::load<u32>(gabi::ea(p) + 4), t60_step_counter(), frame, flags,
                 action, landed, left, deep, blocked, snapped};
    }

    template<class L> bool take(L* p, u32 frame) {
        if (!split() || t60::first_step() || player != p) return false;
        player = nullptr;
        constexpr u32 mask = obstruction | dBgS_Acch::GROUND_HIT | dBgS_Acch::GRND_NONE;
        if (frame != tag || t60_step_counter() - stamp != 1 ||
            id != gabi::load<u32>(gabi::ea(p) + 4) || proc != p->mCurProc ||
            !ordinary(p) || ((hits ^ p->mAcch.m_flags) & mask) ||
            (proc == 0x68 && !physicalKnockback(p))) return false;
        if ((hits & dBgS_Acch::WALL_HIT) && (walking(proc) || proc == 0x37))
            wwhd_t60_latch_set(wallStepKey, t60_step_counter());
        return true;
    }
};

// A landing, clip or swim transition ends the old velocity interval. The
// frame-end adder otherwise removes the first correction and charges the
// *new* velocity and root translation for both halves.
struct Remainder {
    const void* player;
    u32 stamp;

    bool active(const void* p) const {
        return player == p && stamp == t60_step_counter() && !t60::first_step() && split();
    }
    void begin(const void* p) {
        *this = {p, t60_step_counter()};
    }
    bool add(const void* p, const float start[3], const double move[3], float out[3]) const {
        if (!active(p)) return false;
        lkT60_posAddReset();
        g_lkT60Root.valid = false;
        g_lkT60BgLast.on = false;
        lkT60_posAdd(start, move, move, out);
        return true;
    }
};
inline Remainder remainder{};

// changeSwimUpProc applies +6 before movement, capped at 9.5. An entry
// between ticks shifts the clamp interval by half a tick. Keep its actual
// first move so the last pair totals exactly 9.5, even if it caps early.
struct Dive {
    const void* player;
    u32 id, next;
    float y, velocity;
    double first;

    template<class L> void enter(L* p) {
        player = nullptr;
        if (split() && !t60::first_step())
            *this = {p, p->mBsPcId, fork60::hit_clock::stamp(), p->current.pos.y, p->speed.y, 0};
    }
    template<class L> void advance(L* p, bool own, float speed, float push, double& dy) {
        if (player != p) return;
        const float expected = velocity + 3 > 9.5f ? 9.5f : velocity + 3;
        // A closing-half entry can span frozen pairs before the cap.
        if (!own || !split() || id != p->mBsPcId || next != fork60::hit_clock::stamp() || p->gravity != 0 ||
            !(p->mModeFlg & 0x40000) || y != p->current.pos.y ||
            speed != expected || push != expected - velocity) {
            player = nullptr;
            return;
        }
        ++next;
        velocity = speed;
        if (speed == 9.5f) {
            lkT60_swimRiseDrop(); // no pending correction on the old pair
            dy = t60::tick30() ? speed * .5 + push * .25 : 9.5 - first;
            if (t60::first_step()) player = nullptr;
        }
        first = dy;
    }
};
static Dive dive{}; // main_03 only
} // namespace hybridLink
