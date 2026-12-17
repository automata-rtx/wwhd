// Scoped to c_cc_s.cpp. Keep the complete capsule for slower receivers
// and terrain/vegetation. Narrow phase for a fast receiver sees only the
// part that actually moved since its previous collision check.
#pragma once
#include "d/fork_projectile.h"
#include "d/fork_blade_server.h"
#include "d/fork_pickup_server.h"
#include "d/actor/fork_arrow_segment.h"

namespace fork60::projectile {
using blade::Id;
struct History {
    Id owner;
    unsigned start[3], count;
    Id hits[0x300]; // cCcSState::mpObjTg
    bool delivered(Id target) const {
        for (unsigned i = 0; i < count; ++i)
            if (hits[i].same(target)) return true;
        return false;
    }
};
static History attacks[0x100]; // cCcSState::mpObjAt
static unsigned step, count;

struct Sweep {
    unsigned base = 0;
    History* prior = nullptr;
    Id target{};
    bool middle = false, fast = false, stopped = false, invalid = false, arrow = false;
    explicit Sweep(cCcD_Obj* at) {
        if (!blade::active()) return;
        const Id source = blade::owner(at);
        if (!source.actor) return;
        const unsigned address = gabi::ea(at);
        const unsigned offset = address - source.actor;
        // daArrow_c::mAtCps, daBoomerang_c::mCps, daBoko_c::mCps.
        if (offset != 0x4b8 && offset != 0x262c8 && offset != 0x82c) return;
        const unsigned now = t60_step_counter();
        middle = !t60::tick30();
        const bool first = wwhd_t60_latch_pending(address + First, now);
        if (!first) {
            if (middle) return;
            stopped = wwhd_t60_latch_pending(address + Stopped, now);
            if (!stopped && !wwhd_t60_latch_pending(address + Continue, now)) return;
        }
        arrow = offset == 0x4b8;
        if (first && !middle && !arrow) return;
        if (gabi::load<unsigned>(source.actor + 4) != source.process) {
            invalid = true;
            return;
        }
        base = address;
        // A reflected arrow starts a new segment even on the closing
        // pass. Check both identities, but don't inherit outbound hits.
        if (!middle && first) return;
        if (middle) {
            if (step != now) { step = now; count = 0; }
            if (count == 0x100) return;
            prior = &attacks[count++];
            prior->owner = source;
            prior->count = 0;
            // The shaft sweeps from the old origin, not the previous tip.
            // fopAc_ac_c::current.pos or daBoko_c::mRootPos after model calc.
            const unsigned point = source.actor + (offset == 0x82c ? 0x458 : 0x314);
            for (unsigned i = 0; i < 3; ++i)
                prior->start[i] = gabi::load<unsigned>(point + i*4);
        } else if (now - step == 1) {
            for (unsigned i = 0; i < count; ++i)
                if (attacks[i].owner.same(source)) { prior = &attacks[i]; break; }
        }
    }
    bool allow(cCcD_Obj* tg) {
        if (!base) return !invalid;
        target = blade::owner(tg);
        if (target.actor && gabi::load<unsigned>(target.actor + 4) != target.process) return false;
        fast = target.actor && (blade::receiver(gabi::load<short>(target.actor + 0xe)) ||
               pickup::boomTarget(base, target)) &&
               !t60_held(target.process);
        if (middle) return fast;
        // A stale owner has no trustworthy second segment. Do not
        // claim a newly eligible drop on a path that predates it.
        if (fast && !prior && pickup::boomTarget(base, target)) return false;
        return !(stopped && fast) && !(prior && prior->delivered(target));
    }
    bool secondArc() const { return !middle && prior && fast; }
    bool reached(const cXyz& point) const {
        // cross() restored the complete shaft for the callback and the
        // actor's next read. Both sides must accept the same contact.
        return !arrow || hybridArrow::onSegment(*gabi::at<cXyz>(base + 0x118),
                                                *gabi::at<cXyz>(base + 0x124), point);
    }
    template<class Cross> unsigned cross(Cross test) const {
        if (!secondArc()) return test();
        unsigned saved[3];
        for (unsigned i = 0; i < 3; ++i) {
            const unsigned p = base + 0x118 + i*4;
            saved[i] = gabi::load<unsigned>(p);
            gabi::store<unsigned>(p, prior->start[i]);
        }
        const unsigned hit = test();
        for (unsigned i = 0; i < 3; ++i)
            gabi::store<unsigned>(base + 0x118 + i*4, saved[i]);
        return hit;
    }
    void accepted() const {
        if (middle && prior && fast && prior->count < 0x300 && !prior->delivered(target))
            prior->hits[prior->count++] = target;
    }
};
} // namespace fork60::projectile
