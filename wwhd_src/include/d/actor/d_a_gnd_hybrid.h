// FORK: Ganondorf makes one defence decision at close, inside the dt=1
// action command. The process stamp still distinguishes earlier shots
// from shots whose only update so far was the physical midpoint.
#pragma once
#include "d/actor/d_a_gnd.h"
#include "d/fork_hybrid.h"
#include "f_pc/f_pc_t60_frame_start.h"
#include <cstring>

namespace gndHybrid {
inline bool deciding() {
    return fork60::mode() == 1 && t60::steps() == 2 && t60::tick30();
}

// The search and the immediate range check read the same immutable frame
// record. No guest actor writes, saved pointers or cross-unit static state.
struct Shot {
    u8 pos[12];
    f32 speed;
    s16 yaw;
    bool previous;

    explicit Shot(fopAc_ac_c* actor) {
        const u32 ea = gabi::ea(actor);
        u8 id[4], angle[2], bytes[4];
        // Reusing a guest address must not give the replacement any of
        // its predecessor's state. Compare the raw big-endian process IDs.
        previous = deciding() && t60_fs_read(ea, t60fs::kProcessId, id) &&
                   std::memcmp(id, &actor->mBsPcId, sizeof(id)) == 0 &&
                   t60_fs_read(ea, t60fs::kCurrentYaw, angle) &&
                   t60_fs_read(ea, 5, bytes) && t60_fs_read(ea, 1, pos);
        if (previous) {
            speed = gabi::f32_from_bits((u32(bytes[0]) << 24) | (u32(bytes[1]) << 16) |
                                        (u32(bytes[2]) << 8) | bytes[3]);
            yaw = s16((u16(angle[0]) << 8) | angle[1]);
        } else {
            speed = actor->speedF;
            yaw = actor->current.angle.y;
        }
    }

    const cXyz* position(fopAc_ac_c* actor, cXyz* scratch) const {
        if (!previous) return &actor->current.pos;
        std::memcpy(static_cast<void*>(scratch), pos, sizeof(pos));
        return scratch;
    }
};
} // namespace gndHybrid
