// FORK: private to d_cc_s.cpp. The actor executes precede Move, and
// fapGm_Execute advances the physical counter after Move.
#pragma once
#include "d/fork_contact.h"

namespace fork60::contact {
struct Body {
    unsigned kind, cyl, status, id;
    float x, y, z;
    XZ owed, add;
    bool moved, taken, blocked;
    unsigned hits, other, peer;
    XZ clip;
};

// Measured separation vectors already include the rank split. A midpoint
// overlap also includes the *unspent* half of the last Move. Remove that
// component once for the pair, before distributing any new displacement.
// A different direction of push (crowd / corner) stays on the original path.
inline bool separate(Body& a, Body& b, XZ da, XZ db) {
    const float x = db.x - da.x, z = db.z - da.z;
    const float d2 = x*x + z*z;
    if (!(d2 > 1.e-10f && __builtin_isfinite(d2))) return false;
    const float pa = -a.owed.x*x - a.owed.z*z, pb = b.owed.x*x + b.owed.z*z;
    if (!(pa >= 0 && pb >= 0 && pa + pb < d2)) return false;
    // Do not treat an unrelated one-sided or transverse push as part of
    // this contact. Keep the old delivery unchanged in that case.
    if ((pa == 0) != (pb == 0) ||
        __builtin_fabsf(a.owed.x*z - a.owed.z*x) > pa ||
        __builtin_fabsf(b.owed.x*z - b.owed.z*x) > pb) return false;
    const float fraction = 1.f - (pa + pb) / d2;
    a.peer = b.status;
    b.peer = a.status;
    a.add = {da.x * fraction, da.z * fraction};
    b.add = {db.x * fraction, db.z * fraction};
    return true;
}

struct Server {
    unsigned step, count;
    bool overflow, ready;
    Body entries[64];
    Body* find(unsigned status) {
        for (unsigned i = 0; i < count; ++i)
            if (entries[i].status == status) return entries + i;
        return nullptr;
    }
    Body* note(unsigned now, unsigned status) {
        if (now != step) {
            step = now;
            count = 0;
            overflow = ready = false;
        }
        if (auto* b = find(status)) return b;
        if (count == 64) {
            overflow = true;
            return nullptr;
        }
        Body& b = entries[count++];
        b = {};
        b.status = status;
        return &b;
    }
    XZ take(unsigned now, unsigned status, unsigned id) {
        if (!ready || now - step != 1) return {};
        Body* b = find(status);
        if (!b || b->taken || b->id != id) return {};
        Body* peer = find(b->peer);
        if (!peer || peer->peer != status ||
            gabi::load<unsigned>(peer->status + 0x10) != peer->id) return {};
        const unsigned actor = gabi::load<unsigned>(peer->status + 0x0c);
        if (actor && gabi::load<unsigned>(actor + 4) != peer->id) return {};
        b->taken = true;
        return b->add;
    }
};

static Server server;
extern "C" __attribute__((visibility("default"))) void wwhd_fork_body(
    unsigned kind, unsigned cyl, unsigned status, float x, float y, float z) {
    if (Body* b = server.note(t60_step_counter(), status)) {
        if (b->cyl) b->blocked = true;
        b->kind = kind;
        b->cyl = cyl;
        b->x = x;
        b->y = y;
        b->z = z;
    }
}
extern "C" __attribute__((visibility("default"))) void wwhd_fork_contact(
    unsigned status, unsigned id, XZ* part) {
    if (t60::tick30()) {
        *part = server.take(t60_step_counter(), status, id);
    } else if (Body* b = server.note(t60_step_counter(), status)) {
        if (b->moved) b->blocked = true;
        b->moved = true;
        b->id = id;
        b->owed = *part;
    }
}

extern "C" __attribute__((visibility("default"))) void wwhd_fork_contact_clip(
        unsigned status, float dx, float dz) {
    if (!server.ready || t60_step_counter() - server.step != 1) return;
    Body* b = server.find(status);
    if (b && b->taken && b->kind == Chu) b->clip = {dx,dz};
}
inline void hit(dCcD_GObjInf* obj, dCcD_GObjInf* other) {
    if (Body* b = server.find(gabi::ea(obj->mStts.get()))) {
        ++b->hits;
        if (b->cyl != gabi::ea(obj)) b->blocked = true;
        b->other = gabi::ea(other);
    }
}
inline bool eligible(Body& b, dCcD_Cyl* c) {
    return b.moved && !b.blocked && b.hits <= 1 && gabi::ea(c->mStts.get()) == b.status &&
           c->mStts->m_apid == b.id && !(c->mObjCo.mSPrm & 0x300) &&
           !(c->mObjAt.mSPrm & 1) && !(c->mGObjCo.mSPrm & 1) &&
           c->mStts->m_weight > 0 && c->mStts->m_weight < 255;
}
inline void solve(dCcS* s, const unsigned char ranks[11][11]) {
    if (server.step != t60_step_counter() || server.overflow || server.ready) return;
    Body* link = nullptr;
    for (unsigned i = 0; i < server.count; ++i) {
        auto& b = server.entries[i];
        if (b.cyl && b.kind == Link) link = &b;
    }
    if (server.count < 2) return;
    // Reject active attacks and actors struck during this Move, including
    // hits on a separate head/guard collider sharing the same status.
    for (int i = 0; i < s->mObjCount; ++i) {
        auto* obj = s->mpObj[i].get();
        if (obj && ((obj->mObjAt.mSPrm & 1) || (obj->mObjTg.mRPrm & 1)))
            if (auto* b = server.find(gabi::ea(obj->mStts.get()))) b->blocked = true;
    }
    // Moblin already registers at both endpoints. Require mutual unique
    // hits so the raw move is entirely from these bodies (no guard shove).
    // This also covers two patrolling Moblins without Link present.
    for (unsigned i = 0; i < server.count; ++i) {
        Body& m = server.entries[i];
        if (m.kind != Moblin || !m.other) continue;
        auto* b = gabi::at<dCcD_Cyl>(m.cyl);
        if (!eligible(m, b)) continue;
        for (unsigned j = 0; j < server.count; ++j) {
            Body& peer = server.entries[j];
            if (peer.cyl != m.other || peer.other != m.cyl || peer.id == m.id ||
                !(peer.kind == Link || (peer.kind == Moblin && j > i))) continue;
            auto* a = gabi::at<dCcD_Cyl>(peer.cyl);
            if (!eligible(peer, a)) continue;
            auto& u = a->mStts->m_cc_move;
            auto& v = b->mStts->m_cc_move;
            if (separate(peer, m, {u.x,u.z}, {v.x,v.z})) server.ready = true;
        }
    }
    if (!link || link->hits) return;
    auto* a = gabi::at<dCcD_Cyl>(link->cyl);
    if (!eligible(*link, a) || !(a->mObjCo.mSPrm & 1)) return;
    bool registered = false;
    for (int i = 0; i < s->mObjCoCount; ++i)
        if (s->mpObjCo[i].get() == a) registered = true;
    if (!registered) return;
    Body* candidate = nullptr;
    XZ da{}, db{};
    for (unsigned i = 0; i < server.count; ++i) {
        Body& enemy = server.entries[i];
        if (!enemy.cyl || enemy.kind == Link || enemy.kind == Moblin || !enemy.moved) continue;
        auto* b = gabi::at<dCcD_Cyl>(enemy.cyl);
        if (!eligible(enemy, b) || enemy.id == link->id) continue;
        // Bokoblin and ChuChu Co are deliberately absent on this step.
        // Probe their body cylinders without changing hit flags, callbacks,
        // divide bits, target shapes, centers or mass registrations.
        if (enemy.hits) continue;
        // The slime's boundary cylinder still represents its frame start.
        // Do not mix an outstanding correction with that stale center.
        if (enemy.kind == Chu && (enemy.owed.x || enemy.owed.z || link->owed.x || link->owed.z)) continue;
        const unsigned p = a->mObjCo.mSPrm, q = b->mObjCo.mSPrm;
        if ((enemy.kind != Chu && !(q & 1)) || (p & q & 0x80) ||
            !(p & (q >> 3) & 14) || !(q & (p >> 3) & 14)) continue;
        auto& c = a->mCyl;
        if (!(enemy.y < c.mCenter.y + c.mHeight && c.mCenter.y < enemy.y + b->mCyl.mHeight)) continue;
        const float x = enemy.x - c.mCenter.x, z = enemy.z - c.mCenter.z;
        const float distance = __builtin_sqrtf(x*x + z*z);
        const float depth = c.mRadius + b->mCyl.mRadius - distance;
        if (!(distance > .00001f && depth > .00001f)) continue;
        if (candidate) return; // no isolated pair
        candidate = &enemy;
        const int r = s->GetRank(a->mStts->m_weight), t = s->GetRank(b->mStts->m_weight);
        const unsigned share = gabi::load<unsigned char>(gabi::ea(ranks) + r*11 + t);
        const float u = -.01f * share * depth / distance, v = .01f * (100 - share) * depth / distance;
        da = {x*u,z*u};
        db = {x*v,z*v};
    }
    if (candidate && separate(*link, *candidate, da, db)) server.ready = true;
}

// ChuChu's tick30 Co uses the original pre-move center, unlike Link's.
// Credit only its added displacement in this pair's separation. The two
// attack/target shapes, the hit and its callbacks retain the original test.
inline float credit(dCcD_GObjInf* a, cXyz* p, dCcD_GObjInf* b, cXyz* q, float depth) {
    if (!server.ready || t60_step_counter() - server.step != 1) return depth;
    Body* u = server.find(gabi::ea(a->mStts.get()));
    Body* v = server.find(gabi::ea(b->mStts.get()));
    if (!u || !v || u->cyl != gabi::ea(a) || v->cyl != gabi::ea(b) ||
        u->id != a->mStts->m_apid || v->id != b->mStts->m_apid) return depth;
    if (u->kind == Chu && v->kind == Link) return credit(b, q, a, p, depth);
    if (u->kind != Link || v->kind != Chu || !v->taken || !(v->add.x || v->add.z)) return depth;
    const float x = q->x - p->x, z = q->z - p->z;
    const float d = __builtin_sqrtf(x*x + z*z);
    if (!(d > .00001f)) return depth;
    // Only credit travel that survived terrain correction, never a wall's
    // own push away from Link.
    const float clipped = x*v->clip.x + z*v->clip.z;
    const float paid = (x*v->add.x + z*v->add.z + (clipped < 0 ? clipped : 0)) / d;
    return paid <= 0.f ? depth : paid >= depth ? 0.f : depth - paid;
}
} // namespace fork60::contact
