// FORK: private to d_cc_s.cpp. Executes precede Move. A correction from
// either Move is spent over the next two physical steps (one stock tick).
#pragma once
#include "d/fork_contact.h"
#include <deque>
#include <unordered_map>
#include <vector>

namespace fork60::contact {
inline XZ operator+(XZ a, XZ b) { return {a.x+b.x, a.z+b.z}; }
inline XZ operator-(XZ a, XZ b) { return {a.x-b.x, a.z-b.z}; }
inline XZ operator*(XZ a, float k) { return {a.x*k, a.z*k}; }
inline bool operator==(XZ a, XZ b) { return a.x == b.x && a.z == b.z; }
inline float dot(XZ a, XZ b) { return a.x*b.x + a.z*b.z; }
inline bool finite(XZ v) { return __builtin_isfinite(v.x) && __builtin_isfinite(v.z); }

struct Body {
    unsigned kind, cyl, status, id, actor;
    XZ center, owed, closingOwed, first, second, closing, clip[2];
    float y, radius;
    bool moved, taken, blocked, registered, eligible, visited, invalid, admitted, resolved;
    unsigned hits, corrections, stop;

    dCcD_GObjInf* shape() const { return gabi::at<dCcD_GObjInf>(cyl); }
    bool round() const { return kind == Keese || kind == Skeleton; }
    // Stalfos has seven independent centers sharing one status. Its native
    // movement never reads the separation accumulator. Only its opponent
    // spends a share, but both local centers move during narrow phase.
    unsigned key() const { return kind == Skeleton ? cyl : status; }
    bool carriesPush() const { return kind != Skeleton; }
    bool identified() const {
        if (invalid || !cyl || !moved || !actor) return false;
        auto* st = gabi::at<dCcD_Stts>(status);
        return shape()->mStts.get() == st && st->m_apid == id &&
               gabi::ea(st->mp_actor.get()) == actor &&
               gabi::load<unsigned>(actor + 4) == id;
    }
    bool live() const {
        if (!identified() || t60_held(id)) return false;
        const unsigned mask = shape()->mObjCo.mSPrm;
        return !(mask & 0x300) && (kind == Chu || (mask & 1));
    }
    bool native() const { return kind == Link || kind == Moblin; }
    bool plantReader() const { return kind == Link || kind == Moblin || kind == Bokoblin || kind == Darknut; }
};

// Relative displacement still due from THIS pair, projected on the new
// normal. Neither a guard shove nor a third body can pay this debt. Keep
// the new rank split, even if weights or registration order changed.
inline float remaining(XZ a, XZ b, XZ due) {
    const XZ delta = b - a;
    const float d2 = dot(delta, delta), paid = dot(delta, due);
    if (!(d2 > 0 && __builtin_isfinite(d2) && __builtin_isfinite(paid))) return 0;
    return paid <= 0 ? 1.f : paid >= d2 ? 0.f : 1.f - paid/d2;
}

struct Pair {
    Body *a, *b;
    XZ da, db; // captured in server order, then reduced to one installment
    XZ heldA, heldB; // native closing installments, including repeat contributions
    bool accepted, canceled, recorded, vertical;
    unsigned consumed[2]; // per side, bit 0 first installment, bit 1 tail
    XZ orient(Body* from, XZ v) const { return from == a ? v : v * -1.f; }
    XZ held(Body* body) const { return body == a ? heldA : heldB; }
    bool delivered() const {
        return (!a->carriesPush() || (consumed[0] & 1)) &&
               (!b->carriesPush() || (consumed[1] & 1));
    }
    bool valid() {
        if (!canceled && (!a->live() || !b->live())) canceled = true;
        return !canceled;
    }
};

// The tree/bush packet passes a stable pointer to its root. A second
// plant can push in the same direction without paying the first one's debt.
struct Plant {
    Body* body;
    unsigned root;
    XZ half, nativeHalf;
    bool paid;
};

// Keep the preceding interval while its last installment is consumed.
// No guest pointers to stack arguments or per-unit copies of this state.
struct Server {
    unsigned step;
    bool solved, closed, started;
    // Preserve publication and correction order. A busy DR writer with
    // no body mustn't consume a slot needed to finish another pair.
    std::deque<Body> entries;
    std::vector<Pair> pairs;
    std::vector<Plant> plants;
    Plant* plant(Body* b, unsigned root) {
        for (Plant& p : plants)
            if (p.body == b && p.root == root) return &p;
        return nullptr;
    }
    std::unordered_map<unsigned, Body*> bodies;
    std::unordered_map<unsigned long long, unsigned> indices;

    Body* find(unsigned status) {
        auto it = bodies.find(status);
        return it == bodies.end() ? nullptr : it->second;
    }
    Body* collider(dCcD_GObjInf* obj) {
        auto* b = find(gabi::ea(obj->mStts.get()));
        if (!b) b = find(gabi::ea(obj));
        return b;
    }
    Body* note(unsigned status, unsigned shape = 0) {
        const unsigned index = shape ? shape : status;
        if (auto* b = find(index)) return b;
        Body& b = entries.emplace_back();
        b.status = status;
        b.stop = ~0u;
        bodies.emplace(index, &b);
        return &b;
    }
    static unsigned long long key(Body* a, Body* b) {
        unsigned long long x = a->key(), y = b->key();
        return x < y ? (x << 32) | y : (y << 32) | x;
    }
    Pair* lookup(Body* a, Body* b) {
        auto it = indices.find(key(a,b));
        return it == indices.end() ? nullptr : &pairs[it->second];
    }
    Pair* append(Body* a, Body* b) {
        indices.emplace(key(a,b), pairs.size());
        Pair& p = pairs.emplace_back();
        p.a = a;
        p.b = b;
        return &p;
    }
    XZ take(Body* body, bool tail) {
        // Cancel dependent contacts in solver order before any writer
        // spends them. An earlier independent edge stays payable.
        if (!tail && !started) {
            started = true;
            for (Body& b : entries) b.eligible = b.live();
            for (Pair& p : pairs) {
                if (!p.accepted || (p.a->eligible && p.b->eligible)) continue;
                p.canceled = true;
                p.a->eligible = p.b->eligible = false;
            }
        }
        XZ sum{};
        for (Pair& p : pairs) {
            if (!p.accepted || (body != p.a && body != p.b)) continue;
            if (tail && !p.delivered()) continue;
            if (!p.valid()) continue;
            p.consumed[body == p.b] |= tail ? 2 : 1;
            sum = sum + (body == p.a ? p.da : p.db);
        }
        if (body->plantReader() && body->live()) {
            for (Plant& p : plants) {
                if (p.body != body || (tail && !p.paid)) continue;
                p.paid = true;
                sum = sum + p.half;
            }
        }
        return sum;
    }
};
static Server frames[2];
static Server *server = frames, *previous = frames + 1;

inline Body* note(unsigned status, unsigned shape = 0) {
    const unsigned now = t60_step_counter();
    if (server->step != now) {
        Server* tmp = previous;
        previous = server;
        server = tmp;
        server->step = now;
        server->entries.clear();
        server->pairs.clear();
        server->plants.clear();
        server->bodies.clear();
        server->indices.clear();
        server->started = server->closed = server->solved = false;
    }
    return server->note(status, shape);
}
extern "C" __attribute__((visibility("default"))) void wwhd_fork_sphere(
        unsigned kind, unsigned shape, unsigned status, float x, float y, float z, float radius) {
    if (!active() || t60::tick30() || !status || !shape || (kind != Keese && kind != Skeleton)) return;
    Body* b = note(status, kind == Skeleton ? shape : 0);
    if (b->cyl) {
        if (b->status != status || b->cyl != shape || b->kind != kind ||
            !(b->center == XZ{x,z}) || b->y != y || b->radius != radius) b->blocked = true;
        return;
    }
    b->kind = kind;
    b->cyl = shape;
    b->center = {x,z};
    b->y = y;
    b->radius = radius;
    if (kind == Skeleton) {
        auto* st = gabi::at<dCcD_Stts>(status);
        b->moved = true;
        b->id = st->m_apid;
        b->actor = gabi::ea(st->mp_actor.get());
    }
}
extern "C" __attribute__((visibility("default"))) void wwhd_fork_body(
    unsigned kind, unsigned cyl, unsigned status, float x, float y, float z, bool eligible) {
    if (t60::tick30()) {
        // Never rotate the midpoint ledger on the closing execute. Require
        // the same admitted walker to have consumed both movement steps.
        if (kind != Chu || !eligible || !active() || server->closed ||
            t60_step_counter() - server->step != 1) return;
        Body* b = server->find(status);
        if (!b || !b->admitted || !b->taken || b->kind != Chu || b->cyl != cyl || !b->live()) return;
        if (b->resolved && (!(b->center == XZ{x,z}) || b->y != y)) b->blocked = true;
        b->center = {x,z};
        b->y = y;
        b->resolved = true;
        return;
    }
    if (Body* b = note(status)) {
        if (!eligible) b->blocked = true;
        if (b->cyl) {
            // Identical publication is idempotent. Never replace the
            // identity under a pending installment with a second shape.
            if (b->cyl != cyl || b->kind != kind || !(b->center == XZ{x,z}) || b->y != y)
                b->blocked = true;
            return;
        }
        b->kind = kind;
        b->cyl = cyl;
        b->center = {x,z};
        b->y = y;
    }
}
extern "C" __attribute__((visibility("default"))) void wwhd_fork_contact(
    unsigned status, unsigned id, XZ* part, float* whole) {
    const XZ owed = *part;
    *part = {};
    const unsigned now = t60_step_counter();
    if (!t60::tick30()) {
        Body* b = note(status);
        if (b->moved) {
            b->blocked = true;
            return;
        }
        b->moved = true;
        b->id = id;
        b->actor = gabi::load<unsigned>(status + 0x0c);
        b->owed = owed;
        if (now - previous->step == 2) {
            Body* old = previous->find(status);
            if (old) {
                if (old->id != id || old->actor != b->actor) old->invalid = true;
                else *part = b->first = previous->take(old, true);
            }
        }
        return;
    }
    if (now - server->step != 1) return;
    Body* b = server->find(status);
    if (!b || b->taken || !b->moved) return;
    if (b->id != id || b->actor != gabi::load<unsigned>(status + 0x0c)) {
        b->invalid = true;
        return;
    }
    b->taken = true;
    b->closingOwed = owed;
    *part = b->second = server->take(b, false);
    if (whole) {
        const XZ sum = b->first + *part;
        if (sum.x) whole[0] += sum.x;
        if (sum.z) whole[2] += sum.z;
    }
}
extern "C" __attribute__((visibility("default"))) void wwhd_fork_contact_clip(
        unsigned status, float dx, float dz) {
    const unsigned phase = t60::tick30();
    if (t60_step_counter() - server->step != phase) return;
    Body* b = server->find(status);
    // On the first step the actor publishes its kind after BG_check.
    if (b && (phase ? b->taken : b->moved)) b->clip[phase] = {dx,dz};
}

inline void hit(dCcD_GObjInf* obj, dCcD_GObjInf*) {
    if (server->step != t60_step_counter()) return;
    if (Body* b = server->find(gabi::ea(obj->mStts.get()))) {
        if (b->cyl == gabi::ea(obj)) ++b->hits;
    }
}

// A correction against an untracked or repeated shape can change the
// next overlap. It cannot invalidate earlier contacts on the same body.
inline void barrier(Body* b, unsigned cyl) {
    if (!b || b->cyl != cyl) return;
    ++b->corrections;
    if (b->stop == ~0u) b->stop = server->pairs.size();
}

// Called before either PlusCcMove. Don't reconstruct pair vectors from
// m_cc_move: additions can be transverse, opposing or from another source.
inline void capture(dCcD_GObjInf* u, dCcD_GObjInf* v, XZ& da, XZ& db, bool vertical = false) {
    const bool closing = t60::tick30();
    if (t60_step_counter() - server->step != unsigned(closing)) return;
    Body* a = server->collider(u);
    Body* b = server->collider(v);
    const bool match = a && b && a->cyl == gabi::ea(u) && b->cyl == gabi::ea(v) && a->id != b->id;
    if (!closing) {
        if (server->solved) return;
        if (!match || vertical || !a->native() || !b->native() || server->lookup(a,b)) {
            barrier(a, gabi::ea(u));
            barrier(b, gabi::ea(v));
            return;
        }
        Pair* p = server->append(a,b);
        p->da = da;
        p->db = db;
        ++a->corrections;
        ++b->corrections;
        return;
    }
    if (match) {
        Pair* p = server->lookup(a,b);
        if (!p) p = server->append(a,b);
        p->vertical |= vertical;
        if (!vertical && !p->recorded && p->delivered() && p->valid()) {
            // Compare only shares that the actors actually spend. Including
            // Stalfos's ignored accumulator undercredits the other actor.
            const float k = remaining(a->carriesPush() ? da : XZ{}, b->carriesPush() ? db : XZ{},
                                      p->orient(a, p->db - p->da));
            if (a->carriesPush()) da = da * k;
            if (b->carriesPush()) db = db * k;
        }
        if (p->a->carriesPush()) p->heldA = p->heldA + (a == p->a ? da : db) * .5f;
        if (p->b->carriesPush()) p->heldB = p->heldB + (a == p->a ? db : da) * .5f;
        p->recorded = true;
    }
    if (a && a->carriesPush()) a->closing = a->closing + da;
    if (b && b->carriesPush()) b->closing = b->closing + db;
}

inline Body* prior(Body& b) {
    if (server->step - previous->step != 2) return nullptr;
    Body* old = previous->find(b.key());
    return old && !old->invalid && old->id == b.id && old->actor == b.actor &&
           old->kind == b.kind && old->cyl == b.cyl ? old : nullptr;
}

inline void close() {
    if (t60_step_counter() - server->step != 1 || server->closed) return;
    server->closed = true;
    for (Plant& p : server->plants)
        if (p.paid && !p.body->live()) p.paid = false;
    // A disabled or removed body at the closing boundary cancels the
    // pending tail even if it becomes active again before the next read.
    for (Pair& p : server->pairs) {
        if (!p.delivered()) continue;
        if (!p.valid() || !(p.a->shape()->mObjCo.mSPrm & p.b->shape()->mObjCo.mSPrm & 1))
            p.canceled = true;
    }
}

// After Move, before Clear. Only the closing sample writes the native
// accumulator. Remove exactly the installment still in flight, projected
// onto this root's new separation. A reversal earns no credit.
extern "C" __attribute__((visibility("default"))) bool wwhd_fork_plant(
        unsigned status, unsigned cyl, unsigned root, XZ* push) {
    const bool closing = t60::tick30();
    if (!active() || t60_step_counter() - server->step != unsigned(closing) ||
        !server->solved || server->closed != closing || !finite(*push)) return false;
    Body* b = server->find(status);
    if (!b || !b->plantReader() || b->cyl != cyl || !b->live()) return false;
    Plant* p = server->plant(b, root);
    if (!closing) {
        if (!b->eligible || p) return false;
        Body* old = prior(*b);
        Plant* held = old && previous->closed ? previous->plant(old, root) : nullptr;
        if ((!old || !previous->closed || held) &&
            !(b->owed == (old && previous->closed ? old->closing * .5f : XZ{}))) return false;
        XZ half = *push * (.5f * remaining({}, *push, held ? held->nativeHalf : XZ{}));
        server->plants.push_back({b, root, half, {}, false});
    } else {
        if (!p) {
            server->plants.push_back({b, root, {}, {}, false});
            p = &server->plants.back();
        }
        if (p->paid) *push = *push * remaining({}, *push, p->half);
        p->nativeHalf = p->nativeHalf + *push * .5f;
        b->closing = b->closing + *push;
    }
    return true;
}

// After a complete closing Move we know which pairs actually contributed.
// An external write cannot be a second payment by an absent pair. For a
// recorded contribution, require the original ordered sum before trusting
// either share. Never decompose an unknown aggregate by direction.
inline bool known(Body& a, Body& b, XZ& due) {
    Body *u = prior(a), *v = prior(b);
    Pair* old = u && v ? previous->lookup(u,v) : nullptr;
    if (old && old->vertical) return false;
    if (u && v && previous->closed && (!old || !old->recorded)) return true;
    if (!(a.owed == (u ? u->closing * .5f : XZ{})) ||
        !(b.owed == (v ? v->closing * .5f : XZ{}))) return false;
    if (old) due = old->orient(u, old->heldB - old->heldA);
    return true;
}

inline bool impact(dCcD_GObjInf* obj) {
    return (obj->mObjAt.mRPrm & 1) || (obj->mObjTg.mRPrm & 1);
}
inline bool prepare(Body& b) {
    if (b.blocked || b.hits != b.corrections || !b.live() || b.registered != b.native()) return false;
    auto* c = b.shape();
    if (impact(c) || (c->mGObjCo.mSPrm & 1) || !finite(b.owed) ||
        !c->mStts->m_weight || c->mStts->m_weight == 255) return false;
    if (b.round())
        return finite(b.center) && __builtin_isfinite(b.y) && b.radius > 0 && __builtin_isfinite(b.radius);
    auto& cylinder = gabi::at<dCcD_Cyl>(b.cyl)->mCyl;
    if (b.native()) {
        // Native Co has already advanced these centers sequentially.
        const auto& p = cylinder.mCenter;
        b.center = {p.x,p.z};
        b.y = p.y;
    }
    b.radius = cylinder.mRadius;
    return finite(b.center) && __builtin_isfinite(b.y) && b.radius > 0 && cylinder.mHeight > 0;
}

// Shared narrow phase for post-BG positions. Never advance the guest
// attack or target geometry from a supplemental body test.
inline bool ranked(dCcS* s, const unsigned char ranks[11][11], Body& a, Body& b, XZ& da, XZ& db) {
    if (!a.eligible || !b.eligible || a.id == b.id || (a.actor && a.actor == b.actor)) return false;
    auto* u = a.shape();
    auto* v = b.shape();
    const unsigned p = u->mObjCo.mSPrm, q = v->mObjCo.mSPrm;
    if ((p & q & 0x80) || !(p & (q >> 3) & 14) || !(q & (p >> 3) & 14)) return false;
    if (!a.carriesPush() && !b.carriesPush()) return false;
    // cM3d_Cross_CylSphDepthHD tests vertical intervals separately, then
    // uses horizontal penetration. Sph/Sph measures full spatial distance
    // even when SetPosCorrect projects separation onto the ground plane.
    const bool both = a.round() && b.round();
    if (!both) {
        const float al = a.round() ? a.y-a.radius : a.y, bl = b.round() ? b.y-b.radius : b.y;
        const float ah = a.y + (a.round() ? a.radius : float(gabi::at<dCcD_Cyl>(a.cyl)->mCyl.mHeight));
        const float bh = b.y + (b.round() ? b.radius : float(gabi::at<dCcD_Cyl>(b.cyl)->mCyl.mHeight));
        if (!(bl <= ah && al <= bh)) return false;
    }
    const XZ d = b.center - a.center;
    const float distance = __builtin_sqrtf(gabi::fmadds(d.x, d.x, d.z*d.z));
    const float dy = b.y - a.y;
    const float separation = both ? __builtin_sqrtf(gabi::fmadds(d.z,d.z,gabi::fmadds(d.x,d.x,dy*dy))) : distance;
    const float depth = a.radius + b.radius - separation;
    constexpr float epsilon = 3.814697265625e-06f; // dCcS::SetPosCorrect
    if (!(depth >= epsilon && __builtin_isfinite(depth))) return false;
    const int r = s->GetRank(u->mStts->m_weight), t = s->GetRank(v->mStts->m_weight);
    const unsigned share = gabi::load<unsigned char>(gabi::ea(ranks) + r*11 + t);
    const XZ push = distance < epsilon ? XZ{depth,0} : d * (depth/distance);
    da = push * (-.01f * share);
    db = push * (.01f * (100-share));
    return true;
}

inline void probe(dCcS* s, const unsigned char ranks[11][11], Body& a, Body& b) {
    XZ da, db, due{};
    if (!ranked(s,ranks,a,b,da,db) || !known(a,b,due)) return;
    Pair* pair = server->append(&a,&b);
    a.center = a.center + da;
    b.center = b.center + db;
    if (a.carriesPush()) pair->da = da;
    if (b.carriesPush()) pair->db = db;
}

inline void blockImpacts(dCcS* s) {
    // An active attack with no hit doesn't own displacement. Include
    // impacts on a separate guard/head status of the same live actor.
    for (int i = 0; i < s->mObjCount; ++i) {
        auto* obj = s->mpObj[i].get();
        if (!obj || !obj->mStts || !impact(obj)) continue;
        auto* st = obj->mStts.get();
        for (Body& b : server->entries)
            if (b.status == gabi::ea(st) ||
                (b.actor && b.actor == gabi::ea(st->mp_actor.get()) && b.id == st->m_apid))
                b.blocked = true;
    }
}

inline void solve(dCcS* s, const unsigned char ranks[11][11]) {
    if (server->step != t60_step_counter() || server->solved) return;
    server->solved = true;
    blockImpacts(s);
    for (int i = 0; i < s->mObjCoCount; ++i) {
        auto* obj = s->mpObjCo[i].get();
        if (!obj) continue;
        Body* b = server->collider(obj);
        if (b && b->cyl == gabi::ea(obj)) b->registered = true;
    }
    for (Body& b : server->entries) b.eligible = prepare(b);
    // An excluded correction still advanced the native cylinders. Later
    // edges using either center can therefore be artificial. Keep earlier
    // independent edges and stop at the first unsupported dependency.
    for (unsigned i = 0; i < server->pairs.size(); ++i) {
        Pair& p = server->pairs[i];
        XZ due{};
        if (!p.a->eligible || !p.b->eligible || i >= p.a->stop || i >= p.b->stop ||
            !known(*p.a,*p.b,due)) {
            p.canceled = true;
            p.a->eligible = p.b->eligible = false;
        }
    }
    for (Body& b : server->entries) {
        if (b.stop != ~0u) b.eligible = false;
        b.admitted = b.eligible;
    }
    // Visit the already-corrected bodies in registration order. The
    // remaining probes follow the actors' order, once per unordered pair.
    for (int i = 0; i < s->mObjCoCount; ++i) {
        auto* obj = s->mpObjCo[i].get();
        if (!obj) continue;
        Body* a = server->find(gabi::ea(obj->mStts.get()));
        if (!a || !a->eligible || a->visited || a->cyl != gabi::ea(obj)) continue;
        a->visited = true;
        for (Body& b : server->entries) {
            if (!b.native()) probe(s,ranks,*a,b);
        }
    }
    for (unsigned i = 0; i < server->entries.size(); ++i) {
        Body& a = server->entries[i];
        if (!a.eligible || a.native()) continue;
        for (unsigned j = i+1; j < server->entries.size(); ++j) {
            Body& b = server->entries[j];
            if (!b.native()) probe(s,ranks,a,b);
        }
    }
    for (Pair& p : server->pairs) {
        if (p.canceled) continue;
        XZ due{};
        if (!known(*p.a,*p.b,due)) continue;
        const float k = .5f * remaining(p.da, p.db, due);
        if (!k) continue;
        p.da = p.da * k;
        p.db = p.db * k;
        p.accepted = true;
    }
}

// ChkCo has finished. Its Chu cylinders still describe the frame start,
// while other registered bodies already include native corrections.
// Add missing responses in registration order without replaying callbacks.
inline void closingWalkers(dCcS* s, const unsigned char ranks[11][11]) {
    if (s->mObjCoCount < 2 || !server->solved || server->closed || t60_step_counter() - server->step != 1) return;
    bool any = false;
    for (Body& b : server->entries) {
        b.visited = false;
        any |= b.resolved;
    }
    if (!any) return;
    blockImpacts(s);
    Body* ordered[sizeof(s->mpObjCo) / sizeof(s->mpObjCo[0])];
    unsigned count = 0;
    for (int i = 0; i < s->mObjCoCount; ++i) {
        auto* obj = s->mpObjCo[i].get();
        if (!obj || !(obj->mObjCo.mSPrm & 1) || impact(obj) || (obj->mGObjCo.mSPrm & 1)) continue;
        Body* b = server->collider(obj);
        if (!b || b->cyl != gabi::ea(obj) || b->visited || !b->admitted || b->blocked ||
            (b->carriesPush() && !b->taken) || !b->live() ||
            !obj->mStts->m_weight || obj->mStts->m_weight == 255) continue;
        b->visited = true;
        if (b->round()) {
            auto& shape = gabi::at<dCcD_Sph>(b->cyl)->mSph;
            b->center = {shape.mCenter.x,shape.mCenter.z};
            b->y = shape.mCenter.y;
            b->radius = shape.mRadius;
        } else {
            auto& shape = gabi::at<dCcD_Cyl>(b->cyl)->mCyl;
            if (!(shape.mHeight > 0)) continue;
            if (b->kind == Chu) {
                if (!b->resolved || (obj->mObjAt.mSPrm & 1)) continue;
                b->center = b->center + b->closing;
            } else {
                b->center = {shape.mCenter.x,shape.mCenter.z};
                b->y = shape.mCenter.y;
            }
            b->radius = shape.mRadius;
        }
        if (finite(b->center) && __builtin_isfinite(b->y) && b->radius > 0 && __builtin_isfinite(b->radius))
            ordered[count++] = b;
    }
    for (unsigned i = 0; i < count; ++i) for (unsigned j = i+1; j < count; ++j) {
        Body& a = *ordered[i];
        Body& b = *ordered[j];
        if (!a.resolved && !b.resolved) continue;
        Pair* p = server->lookup(&a,&b);
        if (p && (p->recorded || p->canceled)) continue;
        XZ da, db;
        if (!ranked(s,ranks,a,b,da,db)) continue;
        // The fresh positions include completed travel. Only an unpaid
        // midpoint tail can reduce this push, exactly as in SetPosCorrect.
        a.center = a.center + da;
        b.center = b.center + db;
        capture(a.shape(),b.shape(),da,db);
        if (a.carriesPush()) cCcD_Stts_PlusCcMoveHD(a.shape()->mStts,da.x,0.f,da.z);
        if (b.carriesPush()) cCcD_Stts_PlusCcMoveHD(b.shape()->mStts,db.x,0.f,db.z);
    }
}

inline float survived(XZ d, XZ share, XZ total, XZ clip) {
    // A wall or opposing shove can erase motion. Neither a transverse
    // push nor a favorable clip can earn extra credit for this pair.
    const float clipped = dot(d,clip), own = dot(d,share);
    const float paid = dot(d,total) + (clipped < 0 ? clipped : 0);
    if (!(paid > 0 && own > 0 && finite(clip))) return 0;
    return paid < own ? paid : own;
}
inline float stale(Body& u, Body& v, Pair* pair, XZ d) {
    if (v.kind != Chu) return 0;
    Body *a = prior(u), *b = prior(v);
    Pair* old = a && b ? previous->lookup(a,b) : nullptr;
    XZ held{}, first{}, second{};
    if (old) {
        if (old->recorded && !old->vertical && v.owed == b->closing * .5f) held = old->held(b);
        if (old->consumed[b == old->b] & 2)
            first = b == old->a ? old->da : old->db;
    }
    if (pair && (pair->consumed[&v == pair->b] & 1))
        second = &v == pair->a ? pair->da : pair->db;
    float paid = survived(d, first + held, v.first + held, v.clip[0]);
    if (v.taken) {
        if (!(v.closingOwed == v.owed)) held = {};
        paid += survived(d, second + held, v.second + held, v.clip[1]);
    }
    return paid;
}
inline float credit(dCcD_GObjInf* a, cXyz* p, dCcD_GObjInf* b, cXyz* q, float depth) {
    if (t60_step_counter() - server->step != 1) return depth;
    Body* u = server->collider(a);
    Body* v = server->collider(b);
    if (!u || !v || u->cyl != gabi::ea(a) || v->cyl != gabi::ea(b)) return depth;
    if ((u->kind != Chu && v->kind != Chu) || !u->identified() || !v->identified()) return depth;
    Pair* pair = server->lookup(u,v);
    const XZ d{q->x - p->x, q->z - p->z};
    const float len = __builtin_sqrtf(dot(d,d));
    if (!(len > .00001f)) return depth;
    // Chu's center predates BOTH executes. A previous midpoint can still
    // have moved it on the first one, even if no new contact was sampled.
    const float paid = (stale(*u,*v,pair,d) + stale(*v,*u,pair,d * -1.f)) / len;
    return paid <= 0.f ? depth : paid >= depth ? 0.f : depth - paid;
}
} // namespace fork60::contact
