// FORK: scoped to c_cc_s.cpp. One interval of Link attack history.
// Slow targets retain the complete sweep. The second test against a fast
// target starts at the actual midpoint, not at the start of the frame.
#pragma once
#include "d/fork_blade.h"
#include "d/fork_pickup.h"
#include "d/actor/fork_keese.h"
#include "d/actor/d_a_st_contact.h"
#include "d/actor/fork_rope_contact.h"

namespace fork60::blade {
struct Id {
    unsigned actor, process;
    bool same(Id b) const { return actor == b.actor && process == b.process; }
};
inline Id owner(cCcD_Obj* obj) {
    const auto* status = obj->mStts.get();
    return status ? Id{gabi::ea(status->mp_actor.get()), unsigned(status->m_apid)} : Id{};
}
inline bool receiver(unsigned profile) {
    // damage_check (Moblin and Bokoblin), body_atari_check (ChuChu),
    // and the Darknut head, guard and body hit readers.
    // Both attack and crystal switches submit and consume on each half.
    return profile == 0xbc || profile == 0xbd || profile == 0xbf || profile == 0xce ||
           profile == 0x136 || profile == 0x1c3;
}
// A whole actor profile is too broad. A Keese has separate attack and
// damage spheres. A Stalfos also has detachable parts and a weapon.
inline bool splitTarget(Id id, unsigned profile, cCcD_Obj* obj, bool sword) {
    const unsigned offset = gabi::ea(obj) - id.actor;
    if (profile == 0x13e && offset == 0xa08) // daNpc_Ji1_c::mGuardCyl
        return sword && lessonSubmitted(gabi::ea(obj), id.process);
    if (profile == 0x5b && gabi::ea(obj->mStts.get()) == id.actor + 0x43c)
        return rope::submitted(id.actor, id.process, offset);
    if (profile == 0xd7 && offset == 0x98c)
        return keese::registered(id.actor, id.process);
    if (profile == 0xbe && stalfos::bone(offset))
        return stalfos::registered(id.actor, id.process) &&
               (sword || (gabi::ea(obj->mStts.get()) == id.actor + stalfos::status &&
                          stalfos::projectile(id.actor, id.process)));
    return false;
}

inline bool extraLessonGuard(cCcD_Obj* obj) {
    if (!active() || t60::tick30()) return false;
    const auto id = owner(obj);
    return id.actor && gabi::ea(obj) == id.actor + 0xa08 &&
           gabi::load<short>(id.actor + 14) == 0x13e && lessonSubmitted(gabi::ea(obj), id.process);
}

struct History {
    Id link;
    unsigned slot, step, count;
    unsigned tip[3];
    float point[3], spinMove[3];
    bool started;
    // The target list holds at most 0x300 entries. A shield, head and
    // body must share the same victim identity across the two Moves.
    Id hit[0x300];
    bool paired(Id source, unsigned base, unsigned now) const {
        return slot == base && link.same(source) && now - step == 1;
    }
    bool delivered(Id target) const {
        for (unsigned i = 0; i < count; ++i)
            if (hit[i].same(target)) return true;
        return false;
    }
};
static History history{};

struct Sweep {
    unsigned base = 0, index = 0;
    bool spin = false;
    // dCcD_GObjInf::mGObjAt.mVec, daPy_py_c::mSwordTopPos and
    // dCcD_Cyl::mCyl. Reach scaling belongs only to collision geometry.
    static constexpr unsigned vec = 0x50 + 0x2c;
    unsigned point = 0;
    bool middle = false, paired = false, extra = false;
    Id target{};
    bool fast = false;
    explicit Sweep(cCcD_Obj* obj) {
        if (!active()) return;
        const Id source = owner(obj);
        if (!source.actor) return;
        const unsigned offset = gabi::ea(obj) - source.actor;
        // WWHD_OFFSET in d_a_player_main.h, WWHD_SIZE in d_cc_d.h.
        constexpr unsigned cyl = 0x78bc, cps = 0x7b1c, stride = 0x138;
        if (offset != cyl && offset != cps && offset != cps + stride && offset != cps + 2*stride) return;
        const unsigned address = source.actor + (offset == cyl ? cyl : cps);
        const unsigned now = t60_step_counter();
        if (!wwhd_t60_latch_pending(address + 1, now)) return;
        if (gabi::load<unsigned>(source.actor + 4) != source.process ||
            gabi::load<short>(source.actor + 0xe) != 0xa8) return;
        base = address;
        spin = offset == cyl;
        point = spin ? base + 0x118 : source.actor + 0x3e4;
        index = offset == cyl ? 0 : (offset - cps) / stride;
        middle = !t60::tick30();
        if (middle && !index) {
            history.link = source;
            history.slot = base;
            history.step = now;
            history.count = 0;
            history.started = wwhd_t60_latch_pending(base + 2, now);
            for (unsigned i = 0; i < 3; ++i) {
                history.point[i] = gabi::load<float>(point + i*4);
                if (spin) history.spinMove[i] = gabi::load<float>(base + vec + i*4);
            }
            if (offset == cps)
                for (unsigned i = 0; i < 3; ++i)
                    history.tip[i] = gabi::load<unsigned>(base + 0x124 + i*4);
        }
        paired = !middle && history.paired(source, base, now) && !wwhd_t60_latch_pending(base + 2, now);
        extra = index && wwhd_t60_latch_pending(base + 3, now);
    }
    bool allow(cCcD_Obj* tg) {
        if (!base) return true;
        target = owner(tg);
        const short profile = target.actor ? gabi::load<short>(target.actor + 0xe) : 0;
        fast = target.actor && gabi::load<unsigned>(target.actor + 4) == target.process &&
               (receiver(profile) || splitTarget(target, profile, tg, true) ||
                (profile == 0xff && pickup::registered(target.actor, target.process))) &&
               !t60_held(target.process);
        // The lift has three independent health pools. Only the same
        // rope can have consumed the first half of this sweep.
        if (profile == 0x5b) target.actor = gabi::ea(tg);
        if (middle) return fast;
        if (extra && !(fast && paired)) return false;
        return !paired || !history.delivered(target);
    }
    bool secondArc() const { return paired && fast && index; }
    // SetAtTgGObjInf copies this vector to the receiver and uses it for
    // the effect angle. Keep its units (travel per original tick). A spin's
    // MoveCAt already advanced the cylinder at the midpoint, so restore
    // the full interval for a slow receiver. StartCAt has zero velocity.
    template<class Deliver> void deliver(Deliver send) const {
        if (!base || (!middle && !paired) || (!fast && !spin)) {
            send();
            return;
        }
        const unsigned at = base + index * 0x138 + vec;
        float saved[3];
        for (unsigned i = 0; i < 3; ++i) {
            saved[i] = gabi::load<float>(at + i*4);
            const float delta = middle ? saved[i] : gabi::load<float>(point + i*4) - history.point[i];
            const float value = fast ? delta * 2.0f :
                                (history.started ? 0.0f : history.spinMove[i] + delta);
            gabi::store<float>(at + i*4, value);
        }
        send();
        for (unsigned i = 0; i < 3; ++i)
            gabi::store<float>(at + i*4, saved[i]);
    }
    template<class Cross> unsigned cross(Cross test) const {
        if (!secondArc()) return test();
        // mAtCps[1].start or mAtCps[2].end. Only the narrow phase
        // sees the replacement. The ordinary bounds describe the long
        // chord, so the caller skips its divide test for this case.
        const unsigned coord = base + index * 0x138 + (index == 1 ? 0x118 : 0x124);
        unsigned saved[3];
        for (unsigned i = 0; i < 3; ++i) {
            saved[i] = gabi::load<unsigned>(coord + i*4);
            gabi::store<unsigned>(coord + i*4, history.tip[i]);
        }
        const unsigned hit = test();
        for (unsigned i = 0; i < 3; ++i)
            gabi::store<unsigned>(coord + i*4, saved[i]);
        return hit;
    }
    void accepted() const {
        if (middle && fast && history.count < 0x300 && !history.delivered(target))
            history.hit[history.count++] = target;
    }
};
} // namespace fork60::blade
