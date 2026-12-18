// FORK: share eligibility between item execute and the collision Move.
// The fast build localizes statics per unit. Keys inside the cylinder
// are runtime tags only. No guest pointers are retained for dereference.
#pragma once
#include "d/fork_hybrid.h"

namespace fork60::pickup {
inline bool active() { return mode() == 1 && t60::steps() == 2; }
inline void mark(unsigned actor, unsigned process) {
    wwhd_t60_latch_set(actor + 0x615, t60_step_counter());
    wwhd_t60_latch_set(actor + 0x616, process);
}
// A mode change can fall between the last Move and the next item execute.
// Keep the registration identity independent of the consumer's new rate.
inline bool submitted(unsigned actor, unsigned process, unsigned step) {
    return wwhd_t60_latch_pending(actor + 0x615, step) &&
           wwhd_t60_latch_pending(actor + 0x616, process);
}
inline bool registered(unsigned actor, unsigned process, unsigned step = t60_step_counter()) {
    return active() && submitted(actor, process, step);
}

// Co runs after At/Tg. Direct collection can finish in that Move. Keep
// both accepted attacks until the next execute, independent of which
// one last wrote mHitObj. A returning item is a body-only delivery.
enum Slot : unsigned { Sword = 0x624, Boomerang = 0x628, Delivery = 0x62c };
constexpr unsigned carriedItem = Boomerang + 3; // PID for a committed catch
inline void record(unsigned item, Slot slot, unsigned actor, unsigned process) {
    const unsigned key = item + slot;
    wwhd_t60_latch_set(key, t60_step_counter());
    wwhd_t60_latch_set(key + 1, actor);
    wwhd_t60_latch_set(key + 2, process);
}
inline bool matches(unsigned item, Slot slot, unsigned actor, unsigned process) {
    const unsigned key = item + slot;
    return wwhd_t60_latch_pending(key + 1, actor) && wwhd_t60_latch_pending(key + 2, process);
}
inline bool pending(unsigned item, Slot slot, unsigned step = t60_step_counter() - 1) {
    return wwhd_t60_latch_pending(item + slot, step);
}
inline bool delivering(unsigned item, unsigned process) {
    return wwhd_t60_latch_pending(item + Delivery, t60_step_counter()) &&
           wwhd_t60_latch_pending(item + Delivery + 2, process);
}
} // namespace fork60::pickup
