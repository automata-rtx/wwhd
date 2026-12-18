// FORK: cooperate with combat::Attack. Only Link's live body may consume
// an intermediate attack. Keep other receivers on their native check.
#pragma once
#include "d/fork_hybrid.h"

namespace fork60::boss {
inline bool paired() { return mode() == 1 && t60::steps() == 2; }
inline bool middle() { return paired() && !t60::tick30() && t60::dt() == .5f; }
template<class Sphere>
inline void tag(Sphere& sphere) {
    if (paired()) wwhd_t60_latch_set(gabi::ea(&sphere) + 5, t60_step_counter());
}
} // namespace fork60::boss
