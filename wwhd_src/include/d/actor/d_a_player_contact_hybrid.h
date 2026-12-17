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

template<class L> static inline bool straightCrawl(L* link) {
    // AUTO_MOVE after the junction choice. Turns chase the centre by
    // writing XZ themselves. A stop or timeout can replace the procedure.
    using B = dBgS_Acch;
    return link->mCurProc == 0x11 && !link->mDemo.mDemoType && link->mProcVar0 == -1 &&
           link->m35A0 == 0 && link->mProcVar3 > 1 &&
           (link->mAcch.m_flags & (obstruction | B::GROUND_HIT | B::GRND_NONE | B::WALL_NONE |
                                   B::LINE_CHECK_NONE)) == B::GROUND_HIT;
}

template<class L> static inline bool physicalKnockback(L* link) {
    // After launch, including the first wall or floor response. 0x02 is the scripted
    // jail throw with wall and line checks explicitly disabled.
    return link->mCurProc == 0x68 && link->mProcVar0 == 0 && !link->mDemo.mDemoType &&
           (link->mProcVar3 & 3) == 1 &&
           !(link->mAcch.m_flags & (dBgS_Acch::LINE_CHECK_NONE | dBgS_Acch::WALL_NONE |
                                    dBgS_Acch::GRND_NONE | dBgS_Acch::WATER_IN));
}

// main_04 owns the pair, main_06 runs the body. The linker can localize
// inline state, so use the runtime latch (tagged procCrawlMove address).
constexpr uint32_t crawlStepKey = 0x8242C80Cu;
constexpr uint32_t crawlHoldKey = 0x8242C80Du;
// changeFrontWallTypeProc runs in main_04b. Only a fresh terrain
// decision from main_04 may bypass its ground timer gate.
constexpr uint32_t wallStepKey = 0x82418E00u;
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
