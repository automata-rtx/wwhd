// FORK: Jalhalla and his split Poes execute in separate fast-build units.
#pragma once
#include "d/actor/d_a_bpw.h"
#include "d/actor/d_a_pw.h"
#include "d/actor/d_a_bpw_hybrid.h"

namespace fork60::jalhalla {
inline bool splitMode() { return mode()==1 && t60::steps()==2; }

inline bool splitOpen(const bpw_class* boss) {
    return !boss->mType && boss->mBodyAction==4 && boss->mActionState==0x6f &&
           !boss->mIsReformed && boss->mSomeCountdownTimers[0]>3;
}

inline bool belongs(const bpw_class* boss, const pw_class* poe) {
    if (poe->mBehaviorType!=3 || poe->mJalhallaID!=boss->actor.mBsPcId) return false;
    for (auto& id : boss->mChildPoeIds)
        if (unsigned(id)==poe->mBsPcId && unsigned(id)!=0xffffffffu) return true;
    return false;
}

inline bool survivor(const pw_class* p) {
    return p->health>0 && !p->mJalhallaHitDone;
}

inline bool canReceive(const pw_class* p) {
    const int mode=p->mMode;
    return survivor(p) &&
           !p->mEnemyIce.mTimer && !p->mEnemyIce.mState &&
           p->mAction<=PW_ACTION_ITAI && mode!=61 && mode!=110 && mode!=111;
}

// An early read releases the slot, but the collision pass still owns
// the registered target's one effect-counter tick at close.
inline void clearPoeHit(pw_class* p) {
    auto& c=p->mCyl;
    const s8 effects=c.mGObjTg.mEffCounter;
    c.ClrTgHit();
    c.mGObjTg.mEffCounter=effects;
}

// Frozen or unregistered cylinders can keep a native hit pointer. Match
// the last submission to both processes, including across a global stop.
inline unsigned poeSlot(pw_class* p) { return gabi::ea(&p->mCyl)+0x63; }
inline void submitPoe(pw_class* p) {
    // Landing can advance mode 111 to 112 before the native fallback.
    // No unread hit from the prior Move belongs to this new registration.
    if (p->mCyl.mObjTg.mRPrm&1) clearPoeHit(p);
    if (!canReceive(p)) return;
    mark(poeSlot(p),p->mBsPcId);
    wwhd_t60_latch_set(poeSlot(p)+2,p->mJalhallaID);
}
inline bool pendingPoe(const pw_class* p) {
    return (p->mCyl.mObjTg.mRPrm&1) && canReceive(p);
}

// The collision pass follows execute. Resolve its slots before the next
// countdown/phase decision, in spawn order even if a child runs first.
// Only the native hit reader runs here. Motion, ice and actions still
// belong to each child's execute. Its resume needs to know about the hit.
inline bool poeRead(pw_class* p) {
    return stamped(poeSlot(p)+3,p->mBsPcId,0);
}
inline bool readPoe(pw_class* p) {
    if (!pendingPoe(p) || !p->mCyl.ChkTgHit()) return false;
    if (!stamped(poeSlot(p),p->mBsPcId,1) ||
        !wwhd_t60_latch_pending(poeSlot(p)+2,p->mJalhallaID)) {
        clearPoeHit(p);
        return false;
    }
    gabi::call<s32>(0x0244E960, p); // PW body_atari_check
    clearPoeHit(p);
    if (p->mAction==PW_ACTION_ITAI && p->mMode==54) {
        p->speedF=p->health<=0 ? -36.f : -24.f;
        if (p->health<=0) {
            p->mCyl.mObjAt.mSPrm &= ~1u;
            p->mCyl.mObjTg.mSPrm &= ~1u;
        }
    }
    mark(poeSlot(p)+3,p->mBsPcId);
    return true;
}

// Health counts survivors. It is not an upper bound on their original
// slots, which also identify the final Poe for the defeat camera.
template<class Lookup, class Visit>
inline void eachSurvivor(bpw_class* boss, Lookup lookup, Visit visit) {
    for (auto& slot : boss->mChildPoeIds) {
        const unsigned id=slot;
        if (id==0xffffffffu) continue;
        const unsigned addr=lookup(id);
        if (!addr || gabi::at<fopAc_ac_c>(addr)->mProcName!=0xd4) continue;
        auto* p=gabi::at<pw_class>(addr);
        if (p->mBsPcId==id && p->mBehaviorType==3 && p->mJalhallaID==boss->actor.mBsPcId &&
            survivor(p))
            visit(p);
    }
}

template<class Lookup> inline void resolvePoes(bpw_class* boss, Lookup lookup) {
    // Resolve rejected hits too. Entry must not admit a pre-split hit,
    // and timeout must harden survivors only after the final rejection.
    if (boss->mType || boss->mBodyAction!=4 ||
        (boss->mActionState!=0x6e && boss->mActionState!=0x6f))
        return;
    eachSurvivor(boss,lookup,readPoe);
}
} // namespace fork60::jalhalla
