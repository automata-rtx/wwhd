// FORK: a shutter arrival can place Link on the return exit before
// the event starts, and leave him there while control is handed back.
#pragma once
#include "d/fork_hybrid.h"

namespace hybridLink::arrival {
constexpr unsigned shutter = 207; // dEvent_exception_c::getEventName
constexpr unsigned noExit = 0x3f;

// The initializer and ground reader are separate fast-build units.
// Associate this arrival with a single Link process, including on reload.
template<class Player>
inline void begin(Player* p) {
    if (p->mEventIdx == shutter && ((p->mParameters >> 12) & 15) == 6 && fork60::enabled())
        wwhd_t60_latch_set(gabi::ea(&p->mEventIdx), p->mBsPcId);
}

template<class Player>
inline bool returning(Player* p, int exitId, int room, bool (*overlap)()) {
    if (p->mEventIdx != shutter || ((p->mParameters >> 12) & 15) != 6) return false;
    const unsigned key = gabi::ea(&p->mEventIdx), owner = p->mBsPcId;
    if (!wwhd_t60_latch_pending(key, owner)) return false;
    if (!fork60::enabled()) {
        wwhd_t60_latch_set(key, ~owner);
        return false;
    }
    // The start event is queued before event_runCheck becomes true.
    // Its index remains valid through EXCEPTION_WAIT_START/WAIT_END.
    const bool starting = gabi::load<unsigned>(dComIfGp_ea() + 0x52e8) == shutter;
    const bool floor = (p->mAcch.m_flags & 0x20) != 0;
    const bool ownRoom = room == int(p->mParameters & 0x3f);
    const bool newDoor = p->eventInfo.mCommand == 3; // explicit order, separate from the arrival
    const bool clear = floor && room >= 0 && exitId == noExit &&
        !dComIfGp_event_runCheck() && !p->mDemo.mDemoType && p->mCurProc != 0xc1 && !overlap();
    if (!starting && (newDoor || clear || (floor && room >= 0 && !ownRoom))) {
        wwhd_t60_latch_set(key, ~owner);
        return false;
    }
    // Never suppress a fall, swimming, gliding or the special sea exits.
    return ownRoom && floor && exitId >= 0 && exitId < 0x3b &&
           p->mGroundCode != 5 && !(p->mModeFlg & 0x40000) && p->mCurProc != 0x93;
}
} // namespace hybridLink::arrival
