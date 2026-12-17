// FORK: Link's two gameplay steps per original frame.
#pragma once
#include "d/fork_hybrid.h"

namespace hybridLink {
static inline bool split() {
    return t60::dt() == 0.5f && t60::steps() == 2 && fork60::enabled() && fork60::step();
}

// Without a motion sample the only known boundary is the scheduler's.
static inline bool battleThreshold(bool crossed) {
    return crossed && (t60::first_step() || !split());
}

// The speed predicates look ahead by one or two *whole* gravity adds.
// For example the roll starts at 40 with g=-4. At 9 ticks speed is 4,
// so the strict test still fails. At 9.5 it is 2, but changing gravity
// there would shorten the last -4 interval. Start intervals at the actual
// launch (either half). A new impulse is eligible immediately.
// main_03 writes after movement integration, main_07/08 read before the
// next move. Like the swim rise, these are parts of one Link game unit.
struct BattleMotion {
    const void* actor;
    uint32_t id, stamp;
    int proc;
    float velocity, gravity;
    bool halfway, countDue;

    template<class L> bool previous(const L* p) const {
        return actor == p && t60_step_counter() - stamp == 1 &&
               id == p->mBsPcId && proc == p->mCurProc;
    }
};
inline BattleMotion battle{};

static inline bool battleAir(int proc) {
    // EX_MJ, BT_JUMP, BT_JUMP_CUT, BT_ROLL_CUT, BT_VERTICAL_JUMP and its cut.
    return proc == 0x49 || proc == 0x5d || proc == 0x5e ||
           proc == 0x61 || proc == 0x62 || proc == 0x63;
}

template<class L> static inline bool battleThreshold(const L* p, bool crossed) {
    if (!crossed || !split()) return crossed;
    if (!battle.previous(p)) return battleThreshold(crossed);
    return !battle.halfway || p->speed.y != battle.velocity || p->gravity != battle.gravity;
}

template<class L> static inline bool battleCount(const L* p, bool frameStart) {
    return split() && battle.previous(p) ? battle.countDue : frameStart;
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

    template<class L>
    bool advance(const L* player, float y, float oldSpeed, float g, float cap, bool weighted,
                 float& speed, double& move, float& fallBase) {
        if (!split() || !(g < 0.0f)) {
            actor = nullptr;
            return false;
        }
        bool first = t60::first_step();
        if constexpr (requires { player->mCurProc; player->mBsPcId; }) {
            if (battleAir(player->mCurProc)) {
                // A relaunch starts a new gravity interval but does not
                // reset the elapsed rise timer of the same procedure.
                const bool continuing = battle.previous(player);
                first = !continuing || !battle.halfway ||
                        oldSpeed != battle.velocity || g != battle.gravity;
                battle = {player, player->mBsPcId, t60_step_counter(), player->mCurProc,
                          speed, g, first, continuing && !battle.countDue};
            } else if (battle.actor == player) {
                // Do not carry the battle endpoint into a different action
                // with coincidentally equal speed and gravity.
                actor = nullptr;
                battle.actor = nullptr;
            }
        }
        if (first) {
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
