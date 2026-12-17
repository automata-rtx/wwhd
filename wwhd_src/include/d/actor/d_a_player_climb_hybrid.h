// FORK: the wall body runs before posMove. Probe a checked wall after
// both the passenger correction and the animation root have moved Link.
#pragma once
#include "SSystem/SComponent/c_m3d_g_pla.h"
#include "d/actor/d_a_player_carry_t60.h"
#include "d/actor/d_a_player_hybrid.h"
#include "d/actor/d_a_player_posadd_t60.h"
#include "d/actor/d_a_player_t60.h"
#include "d/fork_passengers.h"

namespace hybridClimb {
inline unsigned id(daPy_lk_c* p) { return gabi::load<u32>(gabi::ea(p) + 4); }
inline bool enabled(daPy_lk_c* p) {
    return fork60::mode() == 1 && t60::steps() == 2 && !p->mDemo.mDemoType;
}

// Same step and process as t60_draw::note_execute. Held actors can qualify
// for the next pair too. A missing, stale or unsupported surface keeps the hold.
inline unsigned key(daPy_lk_c* p) { return 0xC11B6000u ^ id(p); }
inline void qualify(daPy_lk_c* p, bool safe) {
    wwhd_t60_latch_set(key(p), safe ? t60_step_counter() : ~t60_step_counter());
}
inline bool checked(daPy_lk_c* p) {
    return enabled(p) && wwhd_t60_latch_pending(key(p), t60_step_counter());
}

// main_04 and main_06 have different private player views. Use the guest
// saved polygon as the stable key, never a reusable line/ground query.
enum Operation : unsigned { Query, Seed, Consume, Initial, Forget };
inline unsigned passenger(daPy_lk_c* p, Operation op, unsigned poly = 0) {
    return fork60::passengers::climb(poly ? poly : gabi::ea(p->mPolyInfo), gabi::ea(&p->current.pos), op);
}
inline bool wall(int action) { return action >= 0x3d && action <= 0x40; }
inline bool starting(int action) { return action == 0x3d || action == 0x3e; }
struct Attachment {
    daPy_lk_c* player;
    unsigned process, mesh, stamp;
    bool lip, lost;
    bool owns(daPy_lk_c* p) const { return player == p && process == id(p); }
};
inline Attachment ride{};
inline void release(daPy_lk_c* p) {
    if (ride.owns(p)) passenger(p, Forget);
    ride = {};
}
inline bool seed(daPy_lk_c* p, bool lip) {
    const unsigned mesh = passenger(p, Seed);
    if (!mesh) return false;
    ride = {p, id(p), mesh, t60_step_counter(), lip, false};
    return true;
}
struct Pull {
    daPy_lk_c* player;
    unsigned process, stamp;
};
inline Pull pull{};
// changeAutoJumpProc can enter the descent between beforeCarry and
// dispatch. Its placement already used this step's wall transform.
inline Pull offWall{};
inline bool arriving(daPy_lk_c* p) {
    return offWall.player == p && offWall.process == id(p) && offWall.stamp == t60_step_counter();
}

// Closing posAdd normally subtracts the midpoint XZ root, then mode 5
// restores a full stroke. A release has no mode 5, and a turn has already
// transformed that midpoint into a different world direction.
inline void interruptRoot(daPy_lk_c* p) {
    if (hybridLink::split() && !t60::first_step() && enabled(p))
        g_lkT60Root.valid = false;
}

// Runs before execute's ordinary floor correction, even if the procedure
// body is held. A supported wall or lip owns this step's only carry.
inline bool beforeCarry(daPy_lk_c* p) {
    if (!fork60::step()) return false;
    const bool active = enabled(p);
    const bool climbing = active && wall(p->mCurProc);
    if (active && !climbing) offWall = {p, id(p), t60_step_counter()};
    if (!active || p->mCurProc != 0x30 || pull.player != p || pull.process != id(p))
        pull = {};
    if (ride.player && (!ride.owns(p) || (ride.lip ? !pull.player : !climbing)))
        release(p);
    if (!ride.player && !climbing) return false;
    const unsigned stamp = t60_step_counter();
    if (ride.player && ride.stamp == stamp) return true;
    if (!ride.player && !passenger(p, Query)) return false;
    const auto& pos = p->current.pos;
    const float x = pos.x, y = pos.y, z = pos.z;
    const s16 yaw = p->shape_angle.y;
    lkT60Carry::mark(pos, p->shape_angle.y);
    if (ride.player) {
        // No stock fallback after a lost sample, released slot or transfer.
        // Let the procedure make the fall transition in its normal window.
        ride.stamp = stamp;
        if (ride.lost || passenger(p, Consume) != ride.mesh) {
            ride.lost = true;
            return true;
        }
    } else {
        // Already climbing on entry to Hybrid. The first ordinary delta
        // and the initial matrix are committed together by the BG server.
        const unsigned mesh = passenger(p, Initial);
        if (!mesh) return false;
        ride = {p, id(p), mesh, stamp, false, false};
    }
    lkT60Carry::report(gabi::ea(p), pos, p->shape_angle.y, true);
    if (yaw != p->shape_angle.y) interruptRoot(p);
    // Keep the old pose in the carried frame. Mode 11 must compensate
    // only the local placement at the lip, never the platform's travel.
    p->old.pos.x = p->old.pos.x + (pos.x - x);
    p->old.pos.y = p->old.pos.y + (pos.y - y);
    p->old.pos.z = p->old.pos.z + (pos.z - z);
    return true;
}

struct Probe {
    void (*run)(daPy_lk_c*);
    daPy_lk_c* player;
    unsigned process, stamp;
    int action;
    float startY;
};
inline Probe pending{};
inline bool probing;
inline bool defer(daPy_lk_c* p, float startY) {
    if (!checked(p)) return false;
    pending = {[](daPy_lk_c* link) { link->checkBgClimbMove(); },
               p, id(p), t60_step_counter(), p->mCurProc, startY};
    return true;
}
inline void runProbe(daPy_lk_c* p) {
    const auto run = pending.run;
    if (!run) return;
    pending.run = nullptr;
    if (pending.player != p || pending.process != id(p) || pending.stamp != t60_step_counter() ||
        pending.action != p->mCurProc || !checked(p) || (p->mItemTrigger & 1)) return;
    probing = true;
    run(p);
    probing = false;
}

// Up starts are placed in dispatch, before their first waist ray. The
// descending root starts above the edge and cannot use that ray until
// playback stops. Both entry paths saved the actual wall triangle.
inline bool savedStart(daPy_lk_c* p) {
    auto* poly = reinterpret_cast<cBgS_PolyInfo*>(p->mPolyInfo);
    auto* bg = dComIfG_Bgsp();
    if (!p->mProcVar6 || (p->noResetFlg1() & 0x02000000u) ||
        !gabi::call<BOOL>(0x02008254, bg, poly)) return false; // ChkPolySafe
    auto* tri = bg->GetTriPla(poly->mBgIndex, poly->mPolyIndex);
    if (!tri || !(std::fabs(tri->mNormal.y) <= .05f)) return false;
    return ride.owns(p) ? !ride.lost && ride.mesh == poly->mpBgW :
                          !gabi::call<BOOL>(0x024EEABC, bg, poly); // ChkMoveBG
}
inline void afterMove(daPy_lk_c* p) {
    if (!fork60::step()) return;
    runProbe(p);
    if (!enabled(p)) return;
    if (p->mCurProc != 0x30) pull = {};
    if (ride.owns(p) && (ride.lip ? p->mCurProc != 0x30 : !wall(p->mCurProc))) {
        if (hybridLink::split() && t60::first_step()) g_lkT60Root.valid = false;
        qualify(p, false);
        release(p);
    }
    // A new grab has already been placed against the current mesh. Seed
    // now so a later-running carrier cannot lose its first displacement.
    if (!ride.player && wall(p->mCurProc))
        seed(p, false);
    if (starting(p->mCurProc) && (arriving(p) || lkT60_anmSetPending(gabi::ea(&p->mFrameCtrlUnder[0])) ||
        (p->mCurProc == 0x3e && p->mFrameCtrlUnder[0].getRate() > .01f)))
        qualify(p, savedStart(p));
    if (ride.owns(p) && checked(p) && passenger(p, Query) != ride.mesh)
        qualify(p, false);
}

// On a stroke change keep the new animation's stock start time, but let
// the second half validate the wall and respond to a release. Otherwise
// the held body misses that input and re-requests a whole tick per stroke.
inline void restart(daPy_lk_c* p) {
    if (hybridLink::split() && checked(p) && lkT60_procEnteredThisFrame(gabi::ea(&p->mCurProc)))
        wwhd_t60_latch_set(lkT60_procEnterKey(gabi::ea(&p->mCurProc)), ~lkT60_frameTag());
}
inline bool waiting(daPy_lk_c* p) {
    return hybridLink::split() && checked(p) && lkT60_anmSetPending(gabi::ea(&p->mFrameCtrlUnder[0]));
}

// Only a wall-initiated pull has a continuation. New animations normally
// wait for the next pair. Contact at the midpoint instead starts a new
// clock there, with no inherited climb rate or held root mode on step two.
inline void accepted(daPy_lk_c* p) {
    pull = {p, id(p), t60_step_counter()};
    if (!hybridLink::split() || !t60::first_step()) return;
    // Closing posAdd would otherwise subtract the old stroke's XZ
    // displacement from the new absolute landing, with no root to repay it.
    g_lkT60Root.valid = false;
    const unsigned clear = ~lkT60_frameTag();
    wwhd_t60_latch_set(lkT60_procEnterKey(gabi::ea(&p->mCurProc)), clear);
    wwhd_t60_latch_set(gabi::ea(&p->mFrameCtrlUnder[0]), clear);
    wwhd_t60_latch_set(gabi::ea(&p->mFrameCtrlUpper[0]), clear);
    s_lkT60RateHold[0].valid = s_lkT60RateHold[2].valid = false;
}
inline bool continuing(daPy_lk_c* p) {
    if (pull.player != p || pull.process != id(p) || !enabled(p)) return false;
    const auto age = t60_step_counter() - pull.stamp;
    if (age != 1 && !(age == 2 && t60::dt() == 1.f && t60::tick30())) return false;
    pull.stamp = t60_step_counter();
    qualify(p, true); // afterMove also checks the carrier's current schedule
    return true;
}
} // namespace hybridClimb
