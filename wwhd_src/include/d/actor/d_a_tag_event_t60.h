/* d_a_tag_event_t60.h (WWHD, true 60 build, 2026-11-22): d_a_tag_event.cpp on a general step length
 * (dt = 1/N). Decomp build only. Separate file:
 *the actor's source keeps thin calls.
 *
 * the shared-world-state rule, whole-execute form: the event tag's frame (its event / switch / message checks, timers and
 * state changes) runs only on the tick30 step at the line place; no model (empty draw), no callback, no picture
 * step: behaviourally the unconverted 30 Hz actor (class of andsw2 / alldie / coming2).
 * dt 1: the original. */
#pragma once
#include "d/t60conv.h"
#include "d/actor/fork_puzzle.h"

namespace hybridPuzzle {
// Static event cylinders use an open side and closed top/bottom. First
// clip to the height slab, then minimize horizontal distance there. Do
// this in double so a grazing segment doesn't lose its closest point.
inline bool crosses(double x, double y, double z, double x1, double y1, double z1,
                    double radius2, double height) {
    if (!(height >= 0 && radius2 > 0) || !__builtin_isfinite(y) || !__builtin_isfinite(y1)) return false;
    double lo = 0, hi = 1;
    const double dy = y1 - y;
    if (dy == 0) {
        if (y < -height || y > height) return false;
    } else {
        const double first = ((dy > 0 ? -height : height) - y) / dy;
        const double last = ((dy > 0 ? height : -height) - y) / dy;
        if (first > lo) lo = first;
        if (last < hi) hi = last;
        if (lo > hi) return false;
    }
    const double dx = x1 - x, dz = z1 - z, len2 = dx*dx + dz*dz;
    double t = len2 ? -(x*dx + z*dz) / len2 : lo;
    t = t < lo ? lo : t > hi ? hi : t;
    x += t*dx;
    z += t*dz;
    return x*x + z*z < radius2;
}

struct Hunt {
    unsigned player, id, step;
    int room;
    float x, y, z;
    bool ordered;
};

// An inactive arrival counter, switch cancellation, room transition or
// replaced player breaks the segment. Never project backwards from the
// first eligible point or join endpoints across a reset of old.pos.
template<class Tag, class Link> static bool entry(Tag* tag, Link* link, unsigned player,
                                                 bool inside, float radius2, float height) {
    Hunt* h = history<Hunt>(tag);
    if (!h) return inside;
    const unsigned now = t60_step_counter(), id = link->mBsPcId;
    const auto& a = link->old.pos;
    const auto& b = link->current.pos;
    const auto& c = tag->current.pos;
    if (!inside && h->player == player && h->id == id && h->step + 1 == now &&
        h->room == link->current.roomNo && h->room == link->old.roomNo &&
        h->x == a.x && h->y == a.y && h->z == a.z) {
        inside = crosses(double(a.x)-c.x, double(a.y)-c.y, double(a.z)-c.z,
                         double(b.x)-c.x, double(b.y)-c.y, double(b.z)-c.z, radius2, height);
    }
    *h = {player, id, now, link->current.roomNo, b.x, b.y, b.z, false};
    return inside;
}

template<class Tag> static bool midpoint(Tag* tag) {
    return tag->mAction == Tag::ACTION_HUNT || tag->mAction == Tag::ACTION_MJ_HUNT ||
           tag->mAction == Tag::ACTION_SPE_HUNT;
}

// A request queued at the midpoint is still in this frame's eight-slot
// queue. Allow acceptance/cancellation, but don't spend a second slot.
template<class Tag> static bool awaitingOrder(Tag* tag) {
    if (tag->mAction != Tag::ACTION_READY && tag->mAction != Tag::ACTION_MJ_READY &&
        tag->mAction != Tag::ACTION_SPE_READY) return false;
    auto* h = history<Hunt>(tag);
    return h && h->ordered && h->step + 1 == t60_step_counter() &&
           !tag->eventInfo.checkCommandDemoAccrpt();
}
}
