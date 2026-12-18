#pragma once
#include "d/fork_hybrid.h"

#if defined(GABI_GAME_BUILD) && GABI_T60
extern "C" __attribute__((visibility("default"))) unsigned wwhd_fork_take_ship_ride(unsigned shipId, unsigned linkId);
#endif

namespace sailing::RideEvents {
enum : unsigned { Jump = 0x40, Land = 0x80 };

// Only the ship unit owns pending events. Link's unit has its own copy
// of every hidden definition after localization.
inline unsigned take(unsigned shipId, unsigned linkId, unsigned flags) {
#if defined(GABI_GAME_BUILD) && GABI_T60
    if (!fork60::step()) return 0;
    if (fork60::enabled() && t60::steps() == 2)
        return flags & wwhd_fork_take_ship_ride(shipId, linkId);
#else
    (void)shipId;
    (void)linkId;
#endif
    return flags & (Jump | Land);
}
} // namespace sailing::RideEvents
