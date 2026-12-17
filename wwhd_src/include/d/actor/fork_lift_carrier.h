// FORK: share only the observed scheduling of these three lift types across
// isolated game units. Key the unaligned end of MoveBG's mpBgW by process ID.
#pragma once
#include "d/fork_hybrid.h"

#if defined(GABI_GAME_BUILD) && GABI_T60
// Optional profile admission for f_pc_executor (returns -1 while inactive).
extern "C" __attribute__((visibility("default"))) int wwhd_fork_hlift_profile();
#endif

namespace fork60::lift {
// Same eligibility for Link's landing and the passenger matrix history.
inline bool physicalProfile(int p) {
    return p == 0x39 || p == 0x44 || p == 0x5b || p == 0x5c || p == 0x5d ||
           p == 0x6f || p == 0x78 || p == 0x7b;
}
inline u32 stepKey(u32 actor) { return actor + 0x3AF; }
inline bool supported(u32 actor) {
    const u32 vtable = gabi::load<u32>(actor + 0xB4);
    return vtable == 0x1002A048 || vtable == 0x1002A7C4 || vtable == 0x100114F0;
}
inline bool stepping(u32 actor) {
    if (!actor || !enabled() || !supported(actor))
        return false;
    const u32 id = gabi::load<u32>(actor + 4);
    return !t60_held(id) && wwhd_t60_latch_pending(stepKey(actor), id);
}
} // namespace fork60::lift
