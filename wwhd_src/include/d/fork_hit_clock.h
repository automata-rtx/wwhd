// FORK: the actor timer and the scene run in separate fast-build units.
#pragma once
#include "d/fork_hybrid.h"

#if defined(GABI_GAME_BUILD) && GABI_T60
extern "C" {
__attribute__((visibility("default"))) extern uint32_t wwhd_fork_hit_stop_steps;
}
#endif

namespace fork60::hit_clock {
// The same global menu/overlay gates apply to normal actors. Observe their
// actual verdict without asking native menu services a second time.
constexpr unsigned kPausedActor = 0xFA60544Fu;
inline void noteActorPause() {
#if defined(GABI_GAME_BUILD) && GABI_T60
    if (mode() == 1) wwhd_t60_latch_set(kPausedActor, t60_step_counter());
#endif
}
inline void finishStep(bool stopped) {
#if defined(GABI_GAME_BUILD) && GABI_T60
    if (mode() == 1 && (stopped || wwhd_t60_latch_pending(kPausedActor, t60_step_counter())))
        ++wwhd_fork_hit_stop_steps;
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
