// FORK: ordinary airborne motion and field claims. The boss handoff, homing,
// rocking equipment, bottles and HD scripted throw own separate movers.
#pragma once
#include "d/actor/d_a_drop_hybrid.h"
#include "d/fork_pickup.h"
#include "d/fork_hit_clock.h"
#include <unordered_map>

namespace hybridItem {
struct State { bool settled, lava, expireWait; };
using Step = hybridDrop::Step<daItem_c, State>;

// Only the immediate GET cases of itemGetExecute. Keys, spoils, demo
// items and the HD delivery procedures have different owners.
inline bool field(daItem_c* a) {
    const unsigned n = a->m_itemNo;
    return a->mItemStatus <= daItem_c::STATUS_WAIT_MAIN &&
           (n <= dItemNo_ORANGE_RUPEE_e ||
            (n >= dItemNo_SMALL_MAGIC_e && n <= dItemNo_ARROW_30_e) ||
            n == dItemNo_TRIPLE_HEART_e) &&
           a->mAction != daItemAct_BOSS_DISAPPEAR_e && a->mAction != daItemAct_BOSS_e &&
           a->mAction != daItemAct_THROW_TO_PLAYER_e && a->mAction != daItemAct_FOLLOW_SHIP_e;
}
inline unsigned carrier(daItem_c* a) {
    return (a->actor_status & (fopAcStts_CARRY_e | fopAcStts_HOOK_CARRY_e)) |
           (a->mFlag & (daItem_c::FLAG_BOOMERANG | daItem_c::FLAG_HOOK));
}
inline bool eligible(daItem_c* a) {
    return a->mItemStatus <= daItem_c::STATUS_WAIT_MAIN && a->checkPlayerGet() &&
           (a->mSpawnSwitchNo == 0xff || fopAcM_isSwitch(a, a->mSpawnSwitchNo)) &&
           (a->mCollideSwitchNo == 0xff || fopAcM_isSwitch(a, a->mCollideSwitchNo)) &&
           !(dItemDataView::getFlag(a->m_itemNo) & 2);
}
// Only the item knows which turns it missed. Keep the exact registration
// step for the collision server and use elapsed live steps for delivery.
// Never extend Co eligibility or let a later Move inherit an old claim.
struct Registration {
    unsigned id, step, stamp;
    bool hybrid, pausable, posted;
    bool previous(daItem_c* a) const {
        return id == a->mBsPcId && (t60_step_counter() - step == 1 ||
               (pausable && !(a->actor_status & fopAcStts_NOPAUSE_e) &&
                fork60::hit_clock::stamp() - stamp == 1));
    }
};
static inline std::unordered_map<daItem_c*, Registration> registrations;
inline void mark(daItem_c* a) {
    registrations[a] = {a->mBsPcId, t60_step_counter(), fork60::hit_clock::stamp(),
                        fork60::pickup::active(), !(a->actor_status & fopAcStts_NOPAUSE_e), true};
    fork60::pickup::mark(gabi::ea(a), a->mBsPcId);
}
inline void publish(daItem_c* a) {
    if (!eligible(a)) return;
    if (const unsigned owner = carrier(a))
        fork60::pickup::record(gabi::ea(a), fork60::pickup::Delivery, owner, a->mBsPcId);
    else
        mark(a);
    a->mCyl.SetC(&a->current.pos);
    dComIfG_Ccsp_Set(&a->mCyl);
}

inline bool tracked(daItem_c* a) {
    return wwhd_t60_latch_pending(gabi::ea(a) + fork60::pickup::carriedItem, a->mBsPcId);
}
inline fopAc_ac_c* claimedBoomerang(daItem_c* a) {
    using namespace fork60::pickup;
    auto* boom = itemSearchByName(fpcNm_BOOMERANG_e);
    return boom && matches(gabi::ea(a), Boomerang, gabi::ea(boom), boom->mBsPcId) ? boom : nullptr;
}
inline bool body(daItem_c* a) {
    using namespace fork60::pickup;
    if (a->mItemStatus >= daItem_c::STATUS_INIT_NORMAL &&
        a->mItemStatus <= daItem_c::STATUS_MAIN_GET_DEMO) return false;
    const unsigned item = gabi::ea(a);
    if (!field(a)) return t60::tick30() && !registered(item, a->mBsPcId) && !delivering(item, a->mBsPcId);
    if (!eligible(a)) return false;
    const unsigned owner = carrier(a);
    if (!owner) return registered(item, a->mBsPcId);
    if (!delivering(item, a->mBsPcId) || !matches(item, Delivery, owner, a->mBsPcId)) return false;
    return owner != daItem_c::FLAG_BOOMERANG || !tracked(a) || claimedBoomerang(a);
}

// Consume before timeCount or the next Move. Co has already run. When
// sword and boomerang hit together, collect immediately as for body
// contact. An earlier carrier keeps ownership until delivery or release.
inline fopAc_ac_c* readClaims(daItem_c* a) {
    using namespace fork60::pickup;
    const unsigned item = gabi::ea(a);
    auto it = registrations.find(a);
    const bool posted = it != registrations.end() && it->second.posted;
    const bool previous = posted && it->second.previous(a);
    const unsigned step = posted ? it->second.step : 0;
    const bool outgoing = posted && it->second.hybrid;
    if (posted) it->second.posted = false; // reuse the slot until _daItem_delete
    if (!active() && !outgoing) return nullptr;
    if ((outgoing || previous || field(a)) && a->mCyl.ChkTgHit()) a->mCyl.ClrTgHit();
    if (!field(a)) return nullptr;
    if (a->checkFlag(daItem_c::FLAG_BOOMERANG)) {
        // An already carried item can enter Hybrid from another mode.
        // Bind only our own catches to the exact boomerang process.
        if (!tracked(a)) return nullptr;
        if (carrier(a) == daItem_c::FLAG_BOOMERANG && eligible(a)) {
            if (auto* boom = claimedBoomerang(a)) return boom;
        }
        a->clrFlag(daItem_c::FLAG_BOOMERANG);
        return nullptr;
    }
    if (!previous || carrier(a) || !eligible(a)) return nullptr;
    if (pending(item, Sword, step)) {
        auto* link = daPy_getPlayerLinkActorClass();
        if (link && matches(item, Sword, gabi::ea(link), link->mBsPcId)) {
            a->itemGetExecute();
            return nullptr;
        }
    }
    if (pending(item, Boomerang, step)) {
        if (auto* boom = claimedBoomerang(a)) {
            wwhd_t60_latch_set(item + carriedItem, a->mBsPcId);
            a->setFlag(daItem_c::FLAG_BOOMERANG);
            return boom;
        }
    }
    return nullptr;
}

inline bool free(daItem_c* a) {
    return a->mItemStatus <= daItem_c::STATUS_WAIT_MAIN && a->mType != 1 &&
           a->mMode == daItem_c::MODE_WAIT && !carrier(a);
}
inline bool start(daItem_c* a) {
    if (!hybridDrop::enabled() || !t60::first_step() || !free(a) ||
        (a->mSpawnSwitchNo != 0xff && !fopAcM_isSwitch(a, a->mSpawnSwitchNo)) ||
        (a->mAcch.ChkGroundHit() && a->speed.y <= 0.f) || a->mCyl.ChkTgHit() ||
        a->mAction == daItemAct_THROW_TO_PLAYER_e || a->mAction == daItemAct_FOLLOW_SHIP_e)
        return false;
    const auto& push = a->mStts.m_cc_move;
    if (push.x != 0.f || push.y != 0.f || push.z != 0.f) return false;
    switch (a->m_itemNo) {
    case dItemNo_SWORD_e:
    case dItemNo_SHIELD_e:
    case dItemNo_DROPPED_SWORD_e:
    case dItemNo_TINGLE_BOTTLE_e:
    case dItemNo_HD_THROWN_ITEM_e:
        return false;
    default:
        return true;
    }
}

inline void midpoint(daItem_c* a) {
    const int wait = a->mWaitTimer;
    Step::move(a);
    a->mode_wait();
    auto* p = Step::get(a);
    // A no-collect landing or splash cancels the wait. timeCount still
    // owes this interval's wait tick before it may start despawning.
    if (a->mNoCollect && wait > 0 && a->mWaitTimer == 0) {
        p->expireWait = true;
        a->mWaitTimer = wait;
    }
    p->settled = a->mMode != daItem_c::MODE_WAIT ||
                 (a->mAcch.ChkGroundHit() && a->speed.y <= 0.f);
    if (!p->lava) a->set_mtx();
}

inline bool finish(daItem_c* a, Step::Pair* p) {
    if (p->expireWait) a->mWaitTimer = 0;
    if (!p->settled && free(a)) {
        Step::move(a, &a->mStts.m_cc_move);
        a->mode_proc_call();
    } else if (a->checkFlag(daItem_c::FLAG_BOOMERANG | daItem_c::FLAG_HOOK)) {
        a->mode_proc_call();
    }
    return !p->lava;
}

inline bool rotate(daItem_c* a) {
    return !Step::mid(a) || (a->mAcch.ChkGroundHit() && a->speed.y <= 0.f);
}

// mLastSpeedY is the previous nonzero design-frame speed feeding the
// rebound and bound sound. An extra free sample mustn't change either.
inline bool remember(daItem_c* a) {
    return !Step::mid(a) || a->mAcch.ChkGroundLanding();
}
} // namespace hybridItem
