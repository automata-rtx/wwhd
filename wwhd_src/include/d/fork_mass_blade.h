// FORK: private to d_cc_mass_s.cpp. Use the same Link registration
// tags and measured capsule offsets as fork_blade_server.h. Never
// rewrite the broad phase or the full chord used by slow vegetation.
#pragma once
#include "d/fork_blade.h"
namespace fork60::mass {
inline bool physicalPlant(unsigned flags, unsigned camera) {
    // Grass and flowers, or tree/bush attack-only and closing MOVE queries.
    return blade::active() && ((flags == 11 && (camera == 0 || camera == 2)) ||
                               (camera == 1 && flags == (t60::tick30() ? 19u : 1u)));
}
struct Blade {
    unsigned base, process, step, tip[3], segment[5];
    bool extra;
    void prepare(dCcMassS_MngNative* manager) {
        for (auto& s : segment) s = 0;
        if (!blade::active()) return;
        const unsigned now = t60_step_counter();
        constexpr unsigned cps = 0x7b1c, stride = 0x138;
        for (int i = 0; i < manager->mMassObjCount; ++i) {
            auto* obj = manager->mMassObjs[i].mpObj.get();
            if (!obj || !obj->mStts.get()) continue;
            const unsigned actor = gabi::ea(obj->mStts->mp_actor.get());
            if (!actor || gabi::load<short>(actor+0xe) != 0xa8) continue;
            if (blade::hammer(gabi::load<unsigned short>(actor+0x69b0))) continue;
            const unsigned slot = actor + cps, offset = gabi::ea(obj) - slot;
            if (offset > 2*stride || offset % stride || !wwhd_t60_latch_pending(slot+1, now)) continue;
            const unsigned id = gabi::load<unsigned>(actor+4);
            if (!t60::tick30()) {
                base = slot; process = id; step = now;
                for (unsigned j = 0; j < 3; ++j) tip[j] = gabi::load<unsigned>(slot+0x124+j*4);
            } else if (offset) {
                extra = wwhd_t60_latch_pending(slot+3, now);
                if (base == slot && process == id && now == step+1 && !wwhd_t60_latch_pending(slot+2, now))
                    segment[i] = slot + offset + (offset == stride ? 0x118 : 0x124);
                else if (extra) segment[i] = 1; // missing first sample
            }
        }
    }
    template<class Test> bool cross(unsigned address, Test test) const {
        unsigned saved[3];
        for (unsigned i = 0; i < 3; ++i) {
            saved[i] = gabi::load<unsigned>(address + 4*i);
            gabi::store<unsigned>(address + 4*i, tip[i]);
        }
        const bool hit = test();
        for (unsigned i = 0; i < 3; ++i) gabi::store<unsigned>(address + 4*i, saved[i]);
        return hit;
    }
};
static Blade sweep;
} // namespace fork60::mass
