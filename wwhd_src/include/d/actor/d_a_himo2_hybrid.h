// FORK: HIMO2 is split even during the tail demo. DR2 and KUI consume
// commands on the original clock. Keep the peg separate from body attacks.
#pragma once
#include "d/fork_hybrid.h"

namespace fork60::tail {
inline bool split() {
    return mode() == 1 && t60::steps() == 2 && t60::dt() == .5f;
}

struct Aim {
    u32 rope, peg, address, stamp;
    float x, y, z, px, py, pz;
    s16 pitch, yaw, bias;

    bool lost(himo2_class* a, fopAc_ac_c* t) const {
        return t && rope == a->mBsPcId && address == gabi::ea(t) &&
               t60_step_counter() - stamp == 1;
    }

    // Re-evaluate range from the live hook, without turning and applying
    // distance-dependent pitch a second time on an uninterrupted throw.
    bool resume(himo2_class* a, fopAc_ac_c* t, s16& angle) const {
        if (t60::first_step() || t60_step_counter() - stamp != 1 ||
            rope != a->mBsPcId || peg != t->mBsPcId ||
            px != t->current.pos.x || py != t->current.pos.y || pz != t->current.pos.z ||
            x != a->current.pos.x || y != a->current.pos.y || z != a->current.pos.z ||
            pitch != a->current.angle.x || yaw != a->current.angle.y) return false;
        angle = bias;
        return true;
    }
    void remember(himo2_class* a, fopAc_ac_c* t, s16 angle) {
        rope = a->mBsPcId;
        peg = t->mBsPcId;
        address = gabi::ea(t);
        stamp = t60_step_counter();
        px = t->current.pos.x; py = t->current.pos.y; pz = t->current.pos.z;
        x = a->current.pos.x; y = a->current.pos.y; z = a->current.pos.z;
        pitch = a->current.angle.x; yaw = a->current.angle.y;
        bias = angle;
    }
};

struct Jump {
    u32 rope, player, dragon, stamp;
    bool landed, started;

    // A first-half release starts the timeout at the closing boundary.
    // A first-half landing survives Link clearing his reset flags. A new
    // release invalidates the previous jump even on the same peg.
    bool pending(himo2_class* a, fopAc_ac_c* link, himo2_dr_c* dr) const {
        return split() && dr && t60::tick30() && t60_step_counter() - stamp == 1 &&
               rope == a->mBsPcId && player == link->mBsPcId && dragon == dr->mBsPcId;
    }
    void sample(himo2_class* a, fopAc_ac_c* link, himo2_dr_c* dr, bool start, bool land) {
        rope = a->mBsPcId;
        player = link->mBsPcId;
        dragon = dr->mBsPcId;
        stamp = t60_step_counter();
        landed = land;
        started = start;
    }
};
} // namespace fork60::tail
