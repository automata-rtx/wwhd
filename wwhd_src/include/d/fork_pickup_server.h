// FORK: c_cc_s.cpp only. Adding an intermediate claim must not also
// deliver an extra push, hook, boomerang or enemy hit to a slow reader.
#pragma once
#include "d/fork_pickup.h"
#include "d/fork_blade_server.h"

namespace fork60::pickup {
inline bool cylinder(blade::Id id, cCcD_Obj* obj) {
    return id.actor && gabi::ea(obj) == id.actor + 0x614 &&
           gabi::load<short>(id.actor + 0xe) == 0xff;
}
inline bool live(blade::Id id) {
    return id.actor && gabi::load<unsigned>(id.actor + 4) == id.process;
}
inline bool boom(cCcD_Obj* at, blade::Id source) {
    return source.actor && gabi::ea(at) == source.actor + 0x262c8 &&
           gabi::load<short>(source.actor + 0xe) == 0x1b0 &&
           (unsigned(at->mObjAt.mType) & 0x40) && live(source);
}
inline bool boomTarget(unsigned base, blade::Id target) {
    if (!target.actor || gabi::load<short>(target.actor + 0xe) != 0xff ||
        !live(target) || !registered(target.actor, target.process)) return false;
    auto* at = gabi::at<cCcD_Obj>(base);
    return boom(at, blade::owner(at));
}
inline bool allowCo(cCcD_Obj* a, cCcD_Obj* b) {
    if (!active()) return true;
    auto item = blade::owner(a), other = blade::owner(b);
    if (!cylinder(item, a)) {
        if (!cylinder(other, b)) return true;
        other = item;
        item = blade::owner(b);
    }
    if (t60::tick30()) {
        if (!other.actor) return true;
        const short profile = gabi::load<short>(other.actor + 0xe);
        return (profile != 0xa8 && profile != 0xa5) || (live(item) && live(other));
    }
    if (!live(item) || !live(other) ||
        !(registered(item.actor, item.process) || delivering(item.actor, item.process))) return false;
    const short profile = gabi::load<short>(other.actor + 0xe);
    return profile == 0xa8 || profile == 0xa5; // itemGetCallBack checks rider status
}
inline bool allowTg(cCcD_Obj* at, cCcD_Obj* tg, bool midBlade, bool projectile) {
    if (!active()) return true;
    const auto item = blade::owner(tg);
    if (!cylinder(item, tg)) return true;
    if (!live(item) || delivering(item.actor, item.process)) return false;
    if (t60::tick30()) return true;
    return registered(item.actor, item.process) &&
           (midBlade || (projectile && boom(at, blade::owner(at))));
}

// SetAtTgCommonHitInf has passed ChkAtTgHitAfterCross and actually
// written the target. A lock-on sight sets NoTgHitInfSet and never
// reaches this point, even though it reuses the boomerang capsule.
inline void accepted(cCcD_Obj* at, cCcD_Obj* tg) {
    // Also snapshot the final native Move in case Hybrid starts next.
    // The native consumer still reads its own hit slot at unchanged rates.
    if (!active() && !t60::tick30()) return;
    const auto item = blade::owner(tg);
    if (!cylinder(item, tg) || !live(item) || !submitted(item.actor, item.process, t60_step_counter())) return;
    const auto source = blade::owner(at);
    if (!live(source)) return;
    if ((unsigned(at->mObjAt.mType) & 2) && gabi::load<short>(source.actor + 0xe) == 0xa8)
        record(item.actor, Sword, source.actor, source.process);
    else if (boom(at, source))
        record(item.actor, Boomerang, source.actor, source.process);
}
} // namespace fork60::pickup
