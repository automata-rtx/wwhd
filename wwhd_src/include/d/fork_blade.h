// FORK: Link's actual sword poses. Only validated two-step receivers join
// the first Move. Other receivers keep the full sweep at the second Move.
#pragma once
#include "d/fork_hybrid.h"

namespace fork60::blade {
inline bool active() { return mode() == 1 && t60::steps() == 2; }

// Fast decomp units have private statics. Share just the registration tag
// through the port latch, keyed by reserved bytes inside the attack object.
// Bottle catches and other reuses of the same capsules never publish here.
inline void mark(unsigned base, bool start, bool extra) {
    const unsigned step = t60_step_counter();
    wwhd_t60_latch_set(base + 1, step);
    if (start) wwhd_t60_latch_set(base + 2, step);
    if (extra) wwhd_t60_latch_set(base + 3, step);
}
} // namespace fork60::blade
