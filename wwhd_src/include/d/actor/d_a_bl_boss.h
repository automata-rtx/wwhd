// FORK: Jalhalla commands existing Bubble skulls across fast game units.
#pragma once
#include "d/fork_hybrid.h"
#include "d/fork_hit_clock.h"
#include <unordered_map>

namespace fork60::skull {
inline void arena() {
    if (mode()==1 && t60::steps()==2 && t60::tick30())
        wwhd_t60_latch_set(0xb1d36000u, hit_clock::stamp());
}
struct Travel {
    unsigned id, stamp;
    float x, y, z, halfV, endV;
    bool next(unsigned who, unsigned now) const { return who==id && now-stamp==1; }
    void launch(float v, float g) {
        endV = v+g < -55.f ? -55.f : v+g;
        halfV = (v+endV)*.5f;
    }
    // fopAcM_posMove scales the supplied velocity by dt. The extra
    // quarter of the half-step change restores velocity-first gravity.
    float velocity(float current, float g) const {
        if (current==halfV) return endV;
        const float end = current+g < -55.f ? -55.f : current+g;
        return (current+end)*.5f;
    }
    float offset(float v, float after) const { return (after-v)*.25f; }
};
// Only the Bubble execute owns this table. Keep previous midpoints to
// reproduce the collider's one-native-step lag on the actual path.
static std::unordered_map<unsigned,Travel> paths;
template<class A> inline Travel* open(A* a) {
    if (mode()!=1 || t60::steps()!=2 || t60::dt()!=.5f || t60::tick30() ||
        a->action!=10 || (a->actionStep!=100 && a->actionStep!=102) ||
        (a->actor_status&0x2000) || a->iceState.freezeTimer || a->iceState.thawTimer ||
        !wwhd_t60_latch_pending(0xb1d36000u, hit_clock::stamp()-1)) return nullptr;
    return &paths[gabi::ea(a)];
}
template<class A> inline Travel* close(A* a) {
    if (mode()!=1 || t60::steps()!=2 || t60::dt()!=.5f || !t60::tick30()) return nullptr;
    auto it=paths.find(gabi::ea(a));
    return it!=paths.end() && it->second.next(a->mBsPcId,hit_clock::stamp()) ? &it->second : nullptr;
}
} // namespace fork60::skull
