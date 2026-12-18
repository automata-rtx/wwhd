// FORK: body separation only. Never register another attack, target or Co hit.
#pragma once
#include "d/fork_hybrid.h"

namespace fork60::contact {
enum Kind : unsigned { Link, Moblin, Bokoblin, Chu, Companion, Keese, Skeleton, Darknut };
struct XZ { float x, z; };
inline bool active() { return t60::steps() == 2 && mode() == 1; }
inline bool midpoint() { return t60::dt() == .5f && t60::first_step() && active(); }

// The fast build localizes hidden symbols per unit. The collision server
// owns one host record. Check both process IDs again before delivering a pair.
#if defined(GABI_GAME_BUILD) && GABI_T60
extern "C" __attribute__((visibility("default"))) void wwhd_fork_body(
    unsigned kind, unsigned cyl, unsigned status, float x, float y, float z, bool eligible = true);
extern "C" __attribute__((visibility("default"))) void wwhd_fork_sphere(
    unsigned kind, unsigned shape, unsigned status, float x, float y, float z, float radius);
extern "C" __attribute__((visibility("default"))) void wwhd_fork_contact(
    unsigned status, unsigned id, XZ* part, float* whole);
extern "C" __attribute__((visibility("default"))) void wwhd_fork_contact_clip(
    unsigned status, float dx, float dz);
extern "C" __attribute__((visibility("default"))) bool wwhd_fork_plant(
    unsigned status, unsigned cyl, unsigned plant, XZ* push);
#endif
// Publish identity even when an action forbids new midpoint probes.
// A stale closing cylinder can still omit an already consumed installment.
template<class C, class S, class V>
inline void body(Kind kind, C* cyl, S* status, V* center, bool eligible = true) {
#if defined(GABI_GAME_BUILD) && GABI_T60
    wwhd_fork_body(kind, gabi::ea(cyl), gabi::ea(status), center->x, center->y, center->z, eligible);
#endif
}
// Only publish checked positions. Attack and damage registration remain separate.
template<class C, class S, class V>
inline void sphere(Kind kind, C* shape, S* status, V* center, float radius) {
#if defined(GABI_GAME_BUILD) && GABI_T60
    if (active() && !t60::tick30() && radius > 0.f)
        wwhd_fork_sphere(kind, gabi::ea(shape), gabi::ea(status), center->x, center->y, center->z, radius);
#endif
}
// The native closing push is already split by the actor. Midpoint pushes
// span the next two executes, so either phase can receive extra travel.
// DR reconstructs a whole frame on tick30 and needs both contributions.
inline XZ extra(unsigned status, float x, float z, float* whole = nullptr) {
#if defined(GABI_GAME_BUILD) && GABI_T60
    if (t60::dt() == .5f && active()) {
        XZ part{x, z};
        wwhd_fork_contact(status, gabi::load<unsigned>(status + 0x10), &part, whole); // m_apid
        return part;
    }
#endif
    return {};
}
} // namespace fork60::contact
