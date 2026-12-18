// FORK: a blade trap can cross Link before he reads the previous Move.
#pragma once
#include "d/fork_hybrid.h"

namespace fork60::trap {
constexpr unsigned cylinder = 0x468; // daObjTrap_c::mCyl

// One Link body, one current Tg hit. The collision and player units can
// have private statics in the fast build. Retire with the native hit,
// including across a hold, rather than expiring on a wall-clock step.
struct Contact {
    unsigned target, linkId, source, sourceId;
    float delta[3];
};
extern "C" {
__attribute__((visibility("default"))) inline Contact wwhd_fork_trap_contact{};
}
inline void clear(unsigned target) {
    if (wwhd_fork_trap_contact.target == target) wwhd_fork_trap_contact = {};
}
inline void remember(unsigned target, unsigned link, unsigned linkId,
                     unsigned source, unsigned sourceId) {
    auto& hit = wwhd_fork_trap_contact;
    hit = {target, linkId, source, sourceId, {}};
    // getDamageVec uses actor origins, not the lowered cylinder center
    // or the hitmark. Capture both current.pos values in collision order.
    for (unsigned i = 0; i < 3; ++i) {
        const unsigned offset = 0x314 + 4*i;
        hit.delta[i] = gabi::load<float>(link + offset) - gabi::load<float>(source + offset);
    }
}
template<class Hit, class Vec>
inline bool direction(Hit* obj, unsigned linkId, unsigned actor, Vec& delta) {
    const auto& hit = wwhd_fork_trap_contact;
    if (!hit.target || hit.target != gabi::ea(obj) || hit.linkId != linkId ||
        !actor || actor != hit.source || mode() != 1 ||
        !(obj->mObjTg.mRPrm & 1) || obj->mObjTg.mHitObj != actor + cylinder ||
        obj->mGObjTg.mApid != hit.sourceId || gabi::load<unsigned>(actor + 4) != hit.sourceId)
        return false;
    delta.set(hit.delta[0], hit.delta[1], hit.delta[2]);
    return true;
}
} // namespace fork60::trap
