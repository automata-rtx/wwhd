// FORK: the carrier and each rider can live in different localized units.
// An earlier rider sees the last physical publication, a later rider the
// current one. A picture pass cannot renew or consume eligibility.
#pragma once
#include "d/fork_hybrid.h"

namespace fork60::surface_rate {
// These carriers use an explicit publication. Merely being listed as
// converted does not guarantee a physical step for this instance.
inline bool managed(int profile) {
    return profile == 0x59 || profile == 0x66 || profile == 0x87 ||
           profile == 0xEF || profile == 0x1AB ||
           // Gohma boards, replaceable floor, Kalle's flower and Molgera sand.
           profile == 0x64 || profile == 0xdf || profile == 0xeb || profile == 0xdb;
}
inline unsigned key(unsigned actor) { return actor ^ 0xD5600000u; }
inline void publish(unsigned actor, bool active) {
#if defined(GABI_GAME_BUILD) && GABI_T60
    if (!actor || mode() != 1) return;
    const unsigned k = key(actor), now = t60_step_counter();
    if (!active || t60::steps() != 2) {
        // Deliberately reverse the parity so neither slot can match.
        wwhd_t60_latch_set(k + 1, 1);
        wwhd_t60_latch_set(k + 2, 0);
        return;
    }
    wwhd_t60_latch_set(k, gabi::load<unsigned>(actor + 4));
    // A mismatching latch query erases its value. Keep a separate stamp
    // for each permitted read rather than trying two dates on one key.
    wwhd_t60_latch_set(k + 1 + (now & 1), now);
    wwhd_t60_latch_set(k + 1 + ((now + 1) & 1), now + 1);
#else
    (void)actor;
    (void)active;
#endif
}
inline bool physical(unsigned actor) {
#if defined(GABI_GAME_BUILD) && GABI_T60
    if (!actor || mode() != 1 || t60::steps() != 2) return false;
    const unsigned k = key(actor), now = t60_step_counter();
    if (!wwhd_t60_latch_pending(k + 1 + (now & 1), now)) return false;
    const unsigned id = gabi::load<unsigned>(actor + 4);
    return !t60_held(id) && wwhd_t60_latch_pending(k, id);
#else
    (void)actor;
    return false;
#endif
}
} // namespace fork60::surface_rate
