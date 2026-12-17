// FORK: the carry flag remains set through free flight. The procedure
// identifies the mover. A carrier release still owns its initial full move.
#pragma once
#include "d/actor/d_a_drop_hybrid.h"
#include "d/fork_projectile.h"

namespace hybridBoko {
struct State {
    bool settled, stopped, wet, spun, root;
    float rootX, rootY, rootZ;
    u32 surface;
};
using Step = hybridDrop::Step<daBoko_c, State>;

inline bool start(daBoko_c* a) {
    if (!hybridDrop::enabled() || !t60::first_step() || a->mSpawnDelay || !a->mProcSlot)
        return false;
    return (a->mNowMode == daBoko_c::Mode_THROW_e && a->mCurrentProc == 0x020C2978) ||
           (a->mNowMode == daBoko_c::Mode_MOVE_e && a->mCurrentProc == 0x020C2C90 &&
            (!a->mAcch.ChkGroundHit() || a->speed.y > 0.f));
}

inline void midpoint(daBoko_c* a) {
    auto* p = Step::get(a);
    if (a->mNowMode == daBoko_c::Mode_THROW_e) {
        p->rootX = a->mRootPos.x;
        p->rootY = a->mRootPos.y;
        p->rootZ = a->mRootPos.z;
        a->procThrow();
        p->settled = a->mNowMode == daBoko_c::Mode_WAIT_e;
    } else {
        a->procMove();
        p->settled = a->mNowMode == daBoko_c::Mode_WAIT_e;
    }
    bokoModelCalculate(a->mpModel.get());
    a->setTopRootPos(0);
    if (a->mFlameTimer > 0) {
        gabi::Local<be<f32>> h;
        p->wet = bokoWaterHeight(&a->mTopPos, h.get()) && float(*h.get()) >= float(a->mTopPos.y);
    }
}

// Contact can persist while the centre is still airborne. Don't spend
// another snap or damp twice for the same end resting on the same floor.
// The other end or a new step in the floor can still produce an impact.
inline u32 surface(dBgS_GndChk* g) {
    return (u32(u16(g->mBgIndex)) << 16) | u16(g->mPolyIndex);
}
inline bool newContact(Step::Pair* p, bool root, u32 poly) {
    if (p->spun && p->root == root && p->surface == poly) return false;
    p->root = root;
    p->surface = poly;
    return true;
}

// Rotation, roll easing and the snap counter are design-frame changes.
// Advance rotation on the impact sample or otherwise at the frame end.
inline bool spin(daBoko_c* a, bool bounced) {
    auto* p = Step::get(a);
    if (!p) return true;
    if (p->spun || (Step::mid(a) && !bounced)) return false;
    p->spun = true;
    return true;
}
} // namespace hybridBoko
