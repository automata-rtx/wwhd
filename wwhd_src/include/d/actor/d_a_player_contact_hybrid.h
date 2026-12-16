// FORK: physical Link steps in open space. Keep the frame's contact decisions
// separate from its two moves. Called only from the player units.
#pragma once
#include "d/actor/d_a_player_hybrid.h"
#include "d/d_bg_s.h"

namespace hybridLink {
constexpr unsigned obstruction = dBgS_Acch::WALL_HIT | dBgS_Acch::ROOF_HIT |
                                 dBgS_Acch::LINE_CHECK_HIT | dBgS_Acch::WATER_IN;

template<class L> static inline bool openCrawl(L* link) {
    // CRAWL_MOVE only. The side-wall latch and the low roof bit also cover
    // narrow tunnels where the circles alone don't report a contact.
    return link->mCurProc == 0x10 && !link->mDemo.mDemoType && !link->mProcVar6 &&
           !(link->mModeFlg & 0x04000000) &&
           (link->mAcch.m_flags & (obstruction | dBgS_Acch::GROUND_HIT)) == dBgS_Acch::GROUND_HIT;
}

template<class L> static inline bool freeKnockback(L* link) {
    // After the launch, before the first impact. Mask 0x02 is the scripted
    // jail throw with wall and line checks explicitly disabled.
    return !link->mDemo.mDemoType && (link->mProcVar3 & 3) == 1 &&
           !(link->mAcch.m_flags & (obstruction | dBgS_Acch::GROUND_HIT |
                                   dBgS_Acch::LINE_CHECK_NONE | dBgS_Acch::WALL_NONE));
}

// main_04 owns the pair, main_06 runs the body. The linker can localize
// inline state, so use the runtime latch (tagged procCrawlMove address).
constexpr uint32_t crawlStepKey = 0x8242C80Cu;
constexpr uint32_t crawlHoldKey = 0x8242C80Du;
static inline bool crawlStep() {
    return split() && wwhd_t60_latch_pending(crawlStepKey, t60_step_counter());
}

// The normal position adder integrates each half and uses the final XZ
// speed for the full chord. Round an uninterrupted chase just once there.
// An input reversal or external change keeps the actual second half chase.
struct AirControl {
    const void* actor;
    uint32_t stamp;
    float mid, target, step, end;

    float finish(const void* link, float before, float after, float goal, float amount) {
        if (t60::first_step()) {
            float next = before > goal ? before - amount : before + amount;
            if (before > goal ? next < goal : next > goal) next = goal;
            *this = {link, t60_step_counter(), after, goal, amount, next};
        } else {
            const bool resume = actor == link && t60_step_counter() - stamp == 1 &&
                                before == mid && goal == target && amount == step;
            actor = nullptr;
            if (resume) return end;
        }
        return after;
    }
};
} // namespace hybridLink
