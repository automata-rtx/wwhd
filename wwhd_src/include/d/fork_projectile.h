// Only the flying attack publishes. In particular the boomerang sight
// reuses its capsule for lock acquisition without joining this protocol.
#pragma once
#include "d/fork_hybrid.h"

namespace fork60::projectile {
enum Segment : unsigned { First = 9, Continue, Stopped };
inline void mark(unsigned capsule, Segment part) {
    // Private fast-build units share only the runtime latch. Keep these
    // tags separate from Link's blade (+1..3) and enemy attacks (+5).
    wwhd_t60_latch_set(capsule + part, t60_step_counter());
}
} // namespace fork60::projectile
