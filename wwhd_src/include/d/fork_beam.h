// FORK: one read-only Mirror Shield sample. Actor, server and switch can
// live in separate units. Use distinct stamps so a later Link execute
// cannot overwrite the closing registration before a switch consumes it.
#pragma once
#include "d/fork_hybrid.h"

namespace fork60::beam {
constexpr unsigned capsule = 0x8128; // daPy_lk_c::mFanLightCps
constexpr unsigned harp = 0xbdc, mirror = 0xc60;
inline bool split() { return mode() == 1 && t60::steps() == 2; }
// Collision Move owns the final light poses, after moving backgrounds.
#if defined(GABI_GAME_BUILD) && GABI_T60
extern "C" __attribute__((visibility("default"))) void wwhd_fork_held_light();
extern "C" __attribute__((visibility("default"))) void wwhd_fork_link_light(unsigned, float*);
extern "C" __attribute__((visibility("default"))) void wwhd_fork_harp_light(unsigned, float*);
extern "C" __attribute__((visibility("default"))) void wwhd_fork_room_light(unsigned);
#endif
inline void receiver() {
#if defined(GABI_GAME_BUILD) && GABI_T60
    if (split() && !t60::tick30()) wwhd_fork_held_light();
#endif
}
inline void mark(unsigned key, unsigned id) {
    wwhd_t60_latch_set(key, t60_step_counter());
    wwhd_t60_latch_set(key+1, id);
}
inline bool stamped(unsigned key, unsigned id, unsigned age = 0) {
    return wwhd_t60_latch_pending(key, t60_step_counter()-age) &&
           wwhd_t60_latch_pending(key+1, id);
}
// A whole-step receiver still needs its other hits and shared damage.
// Set appends to mpObj unconditionally. Omit it from AT, TG and Co lists.
template<class Cylinder, class Submit>
inline void probe(Cylinder& c, unsigned, Submit submit) {
    const unsigned at = c.mObjAt.mSPrm, tg = c.mObjTg.mSPrm, co = c.mObjCo.mSPrm;
    c.mObjAt.mSPrm = at & ~1u;
    c.mObjTg.mSPrm = tg & ~1u;
    c.mObjCo.mSPrm = co & ~1u;
    submit(&c);
    c.mObjAt.mSPrm = at;
    c.mObjTg.mSPrm = tg;
    c.mObjCo.mSPrm = co;
}
// The collision server reports the body and the reflecting face separately.
// An old native target pointer can survive a stopped or unregistered actor.
template<class Cylinder>
inline bool incoming(Cylinder& c, unsigned id) {
    return stamped(gabi::ea(&c)+1,id,1);
}
template<class Cylinder>
inline bool reflecting(Cylinder& c, unsigned id) {
    return stamped(gabi::ea(&c)+9,id,1);
}
inline void publish(unsigned actor, unsigned id) {
    const unsigned key = actor + capsule + (t60::tick30() ? 5 : 1);
    mark(key, id);
}
inline bool published(unsigned actor, unsigned id, bool closing) {
    const unsigned key = actor + capsule + (closing ? 5 : 1);
    return stamped(key,id,unsigned(closing));
}
inline bool feedback(unsigned ray, unsigned id, bool whole) {
    // Only the closing registration can own native hit feedback. A held
    // source reads it two steps later, a stepped source on the next half.
    return !split() || stamped(ray+5,id,whole ? 2 : 1);
}
inline void illuminate(unsigned lamp, unsigned id) {
    wwhd_t60_latch_set(lamp+0x4bd, t60_step_counter()); // mTri[0]
    wwhd_t60_latch_set(lamp+0x4be, id);
}
inline bool lit(unsigned lamp, unsigned id) {
    return wwhd_t60_latch_pending(lamp+0x4bd, t60_step_counter()-1) &&
           wwhd_t60_latch_pending(lamp+0x4be, id);
}
} // namespace fork60::beam
