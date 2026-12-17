// Only the three Mflft rope cylinders have a midpoint damage reader.
#pragma once
#include "d/fork_hybrid.h"

namespace fork60::rope {
inline bool paired() { return mode() == 1 && t60::steps() == 2; }
inline void mark(unsigned actor, unsigned process, unsigned mask) {
    wwhd_t60_latch_set(actor + 0x479, t60_step_counter());
    wwhd_t60_latch_set(actor + 0x47a, process);
    for (unsigned i=0; i<3; ++i)
        if (mask & (1u<<i)) wwhd_t60_latch_set(actor + 0x47b + i, t60_step_counter());
}
inline bool registered(unsigned actor, unsigned process) {
    return paired() &&
        wwhd_t60_latch_pending(actor + 0x479, t60_step_counter() - unsigned(t60::tick30())) &&
        wwhd_t60_latch_pending(actor + 0x47a, process);
}
inline bool submitted(unsigned actor, unsigned process, unsigned offset) {
    const unsigned rel = offset - 0x478;
    return rel < 3*0x130 && !(rel % 0x130) && registered(actor,process) &&
        wwhd_t60_latch_pending(actor + 0x47b + rel/0x130, t60_step_counter() - unsigned(t60::tick30()));
}
} // namespace fork60::rope
