// Collision Move runs in another unit. Only a split damage sphere can
// trade the whole sweep for two segments. Never promote a whole profile.
#pragma once
#include "d/fork_hybrid.h"

namespace fork60::keese {
// The attack and execute units are localized separately. A closing
// re-aim still needs ki_pos_move, so this is independent of registered().
inline void defer(unsigned actor, unsigned process) {
    wwhd_t60_latch_set(actor + 0x98f, t60_step_counter());
    wwhd_t60_latch_set(actor + 0x990, process);
}
inline bool deferred(unsigned actor, unsigned process) {
    return mode() == 1 && t60::steps() == 2 && t60::tick30() &&
           wwhd_t60_latch_pending(actor + 0x98f, t60_step_counter()) &&
           wwhd_t60_latch_pending(actor + 0x990, process);
}
inline void mark(unsigned actor, unsigned process) {
    wwhd_t60_latch_set(actor + 0x98d, t60_step_counter());
    wwhd_t60_latch_set(actor + 0x98e, process);
}
inline bool registered(unsigned actor, unsigned process) {
    return mode() == 1 && t60::steps() == 2 &&
           wwhd_t60_latch_pending(actor + 0x98d, t60_step_counter()) &&
           wwhd_t60_latch_pending(actor + 0x98e, process);
}
} // namespace fork60::keese
