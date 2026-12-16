// FORK: body separation only. Never register another attack, target or Co hit.
#pragma once
#include "d/fork_hybrid.h"

namespace fork60::contact {
enum Kind : unsigned { Link, Moblin, Bokoblin, Chu };
struct XZ { float x, z; };
inline bool active() { return t60::steps() == 2 && mode() == 1; }
inline bool midpoint() { return t60::dt() == .5f && t60::first_step() && active(); }

// The fast build localizes hidden symbols per unit. The collision server
// owns one host record. Check both process IDs again before delivering a pair.
#if defined(GABI_GAME_BUILD) && GABI_T60
extern "C" __attribute__((visibility("default"))) void wwhd_fork_body(
    unsigned kind, unsigned cyl, unsigned status, float x, float y, float z);
extern "C" __attribute__((visibility("default"))) void wwhd_fork_contact(
    unsigned status, unsigned id, XZ* part);
extern "C" __attribute__((visibility("default"))) void wwhd_fork_contact_clip(
    unsigned status, float dx, float dz);
#endif
template<class C, class S, class V>
inline void body(Kind kind, C* cyl, S* status, V* center) {
#if defined(GABI_GAME_BUILD) && GABI_T60
    wwhd_fork_body(kind, gabi::ea(cyl), gabi::ea(status), center->x, center->y, center->z);
#endif
}
// First step records the outstanding half of the old push. On tick30
// return only additional travel, in world units (no further dt scaling).
inline XZ extra(unsigned status, float x, float z) {
#if defined(GABI_GAME_BUILD) && GABI_T60
    if (t60::dt() == .5f && active()) {
        XZ part{x, z};
        wwhd_fork_contact(status, gabi::load<unsigned>(status + 0x10), &part); // m_apid
        if (t60::tick30()) return part;
    }
#endif
    return {};
}
} // namespace fork60::contact
