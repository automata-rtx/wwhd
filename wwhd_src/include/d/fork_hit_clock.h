// FORK: the actor timer and the scene run in separate fast-build units.
#pragma once
#include "d/fork_hybrid.h"

#if defined(GABI_GAME_BUILD) && GABI_T60
extern "C" {
__attribute__((visibility("default"))) extern uint32_t wwhd_fork_hit_stop_steps;
}
#endif

namespace fork60::hit_clock {
inline void finishStep(bool stopped) {
#if defined(GABI_GAME_BUILD) && GABI_T60
    if (stopped && mode() == 1) ++wwhd_fork_hit_stop_steps;
#else
    (void)stopped;
#endif
}

// Only continuity uses this stamp. Durations still count in original ticks.
inline uint32_t stamp() {
#if defined(GABI_GAME_BUILD) && GABI_T60
    return t60_step_counter() - wwhd_fork_hit_stop_steps;
#else
    return t60_step_counter();
#endif
}
} // namespace fork60::hit_clock
