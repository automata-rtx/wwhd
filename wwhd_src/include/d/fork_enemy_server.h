// FORK: cCcSState::ChkAtTg only. One ordinary strike can register two
// spheres, and a single contact can span both Moves of a Hybrid pair.
#pragma once
#include "d/fork_hybrid.h"

namespace fork60::combat {
struct Owner {
    unsigned actor, id;
    bool same(Owner b) const { return actor == b.actor && id == b.id; }
};
inline Owner owner(cCcD_Obj* obj) {
    auto* st = obj->mStts.get();
    return st ? Owner{gabi::ea(st->mp_actor.get()), unsigned(st->m_apid)} : Owner{};
}
struct Contacts {
    unsigned interval, count;
    struct Pair { Owner source, link; } hit[0x300];
};
static Contacts contacts{};

struct Attack {
    cCcD_Obj* at;
    bool tagged = false, middle = false, body = false;
    Owner source{}, target{};
    explicit Attack(cCcD_Obj* obj) : at(obj) {
        if (t60::steps() != 2 || mode() != 1) return;
        unsigned step = t60_step_counter();
        if (!wwhd_t60_latch_pending(gabi::ea(obj) + 5, step)) return;
        tagged = true;
        middle = !t60::tick30();
        source = owner(at);
        const unsigned interval = middle ? step : step - 1;
        if (contacts.interval != interval) {
            contacts.interval = interval;
            contacts.count = 0;
        }
    }
    bool allow(cCcD_Obj* tg) {
        if (!tagged) return true;
        target = owner(tg);
        // daPy_lk_c::mCyl. Wind/light cylinders do not feed changeDamageProc.
        body = target.actor && gabi::ea(tg) == target.actor + 0x765c &&
               gabi::load<short>(target.actor + 0xe) == 0xa8;
        if (!body) return !middle;
        if (!source.actor || gabi::load<unsigned>(source.actor + 4) != source.id ||
            gabi::load<unsigned>(target.actor + 4) != target.id ||
            (middle && t60_held(target.id))) return false;
        for (unsigned i = 0; i < contacts.count; ++i)
            if (contacts.hit[i].source.same(source) && contacts.hit[i].link.same(target))
                return false;
        return true;
    }
    void accepted(cCcD_Obj* tg) const {
        if (body && (unsigned(tg->mObjTg.mRPrm) & 1) && tg->mObjTg.mHitObj.get() == at &&
            contacts.count < 0x300)
            contacts.hit[contacts.count++] = {source, target};
    }
};
} // namespace fork60::combat
