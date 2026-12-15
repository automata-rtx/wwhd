/* FORK: With scene-first scheduling the UI has already run when a later read
 * detects a press. Queue that edge for the next scene, outside the normal
 * per-step edges and tick30 union. Input is sampled before pass_begin, so
 * t60::steps() at read time cannot identify a single-step fallback.
 * InputState.cpp owns the table even in fast builds that localize hidden symbols. */
#pragma once
#include "f_pc/f_pc_t60.h"

#if defined(GABI_GAME_BUILD) && GABI_T60
extern "C" __attribute__((visibility("default"))) void wwhd_t60_input_after_scene();
#else
static inline void wwhd_t60_input_after_scene() {}
#endif

#ifdef WWHD_FORK_INPUT_IMPL
#include <cstdlib>

namespace sead_t60 {
struct LatePress {
    u32 ea;
    u32 pending;  // actual presses after the scene ran
    u32 carried;  // UI-only bits added to the first read
    u32 stamp;    // only write back to states sampled on this step
};
static LatePress s_late[16];

static inline bool latePressNegctrl() {
#if defined(GABI_GAME_BUILD) && GABI_T60
    static const bool nc = [] { const char* e = getenv("WWHD_T60_LATEPRESS_NEGCTRL"); return e && e[0] == '1'; }();
    return nc;
#else
    return false;
#endif
}
static inline void latePressReset(u32 ea) {
    for (LatePress& r : s_late)
        if (r.ea == ea) r = {};
}

static inline u32 latePressFirst(u32 ea, u32 press) {
    for (LatePress& r : s_late) {
        if (r.ea != ea) continue;
        // A real re-press on this step belongs to gameplay too.
        const u32 carry = r.pending & ~press;
        r = {carry ? ea : 0u, 0, carry, t60_step_counter()};
        return carry;
    }
    return 0;
}

static inline u32 latePressLater(u32 ea, u32 press) {
    if (!t60_scene_first() || latePressNegctrl()) return 0;
    LatePress* free = nullptr;
    for (LatePress& r : s_late) {
        if (r.ea == ea) {
            // Also remove a carry if the scene was skipped this frame.
            const u32 carried = r.carried;
            r.carried = 0;
            r.pending |= press;
            return carried;
        }
        if (!r.ea && !free) free = &r;
    }
    if (free && press) *free = {ea, press, 0, 0};
    return 0;
}
} // namespace sead_t60

#if defined(GABI_GAME_BUILD) && GABI_T60
// FORK: A 4 -> 1 transition has no later read to strip the UI-only bits
// before dt=1 actors run. Leave current presses and any UI edits intact.
extern "C" __attribute__((visibility("default"))) void wwhd_t60_input_after_scene() {
    for (sead_t60::LatePress& r : sead_t60::s_late) {
        if (!r.carried) continue;
        if (r.stamp == t60_step_counter()) {
            be<u32>& word = *gabi::at<be<u32>>(r.ea); // InputState.mRelease at +0
            word = (u32)word & ~r.carried;
        }
        r = {};
    }
}
#endif
#endif // WWHD_FORK_INPUT_IMPL
