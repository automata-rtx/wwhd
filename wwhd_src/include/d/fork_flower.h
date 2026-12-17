// FORK: private to d_flower.cpp. The guest cut flag owns the reward.
#pragma once
#include "d/d_flower.h"
#include "d/fork_mass_plants.h"

namespace fork60::flowerCut {
inline bool active() { return plants::active(); }

// Keep timing only. Never replay a collider or an animation allocation.
struct Contact {
    plants::Half recovery;
    plants::Timer particle;
    bool preview;
};
static Contact history[200];
static inline Contact& contact(u32 packet, u32 data) {
    const u32 offset = data - packet - offsetof(dFlower_packet_c, mData);
    if (offset < sizeof(dFlower_packet_c::mData) && !(offset % sizeof(dFlower_data_c)))
        return history[offset / sizeof(dFlower_data_c)];
    static Contact detached;
    detached = {};
    return detached;
}

inline bool bends(u32 object) {
    return object && (gabi::at<dCcD_GObjInf>(object)->mAtType &
        (flower::AT_TYPE_WIND | flower::AT_TYPE_NORMAL_ARROW | flower::AT_TYPE_FIRE_ARROW |
         flower::AT_TYPE_ICE_ARROW | flower::AT_TYPE_LIGHT_ARROW | flower::AT_TYPE_HOOKSHOT));
}

inline u32 owner(dCcD_GObjInf* object) {
    return object && object->mStts.get() ? object->mStts->mp_actor.v : 0;
}

// Keep the packet's single sound across adjacent physical samples, even
// when the two cuts belong to different flowers. Never retain a hit.
inline bool resetSound(u32 packet) {
    static u32 previous, step;
    const bool paired = active() && t60::tick30() && previous == packet &&
                        step + 1 == t60_step_counter();
    previous = active() && !t60::tick30() ? packet : 0;
    step = t60_step_counter();
    return !paired;
}
} // namespace fork60::flowerCut
