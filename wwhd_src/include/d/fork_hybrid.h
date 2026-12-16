// FORK: the same loaded actors can switch between stock and fixed gameplay.
#pragma once
#include "true60.h"
#if defined(GABI_GAME_BUILD) && GABI_T60
extern "C" __attribute__((visibility("default"))) unsigned wwhd_fork_hybrid();
#endif
namespace fork60 {
inline unsigned mode() {
#if defined(GABI_GAME_BUILD) && GABI_T60
    return wwhd_fork_hybrid();
#else
    return 0;
#endif
}
inline bool enabled() { return mode() != 0; }
// 0 = legacy, 1 = gameplay, 2 = render only
inline bool step() { return mode() != 2; }
}
