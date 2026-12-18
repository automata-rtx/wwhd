// FORK: the parts path can publish individual blade targets. Only a
// complete active joint set opts into split projectile segments.
#pragma once
#include "d/fork_hit_clock.h"

namespace fork60::stalfos {
inline bool pair() { return t60::steps() == 2 && mode() == 1; }
constexpr unsigned status = 0x62c, head = 0x668, stride = 0x12c;
inline bool bone(unsigned offset) {
    return offset >= head && offset < head + 7*stride && (offset-head) % stride == 0;
}

// Runtime latch keys inside mBodySph[0]. The collision server and actor
// can have private statics in separate decomp units. Match the active
// midpoint used by blade::Sweep, including a pause before the close.
inline void mark(unsigned actor, unsigned process) {
    wwhd_t60_latch_set(actor + 0x669, hit_clock::stamp());
    wwhd_t60_latch_set(actor + 0x66a, process);
}
inline void intact(unsigned actor, unsigned process) {
    mark(actor, process);
    // Projectile history still requires consecutive raw submissions.
    wwhd_t60_latch_set(actor + head + 3, t60_step_counter());
    wwhd_t60_latch_set(actor + head + 4, process);
}
inline bool projectile(unsigned actor, unsigned process) {
    const unsigned step = t60_step_counter() - unsigned(t60::tick30());
    return wwhd_t60_latch_pending(actor + head + 3, step) &&
           wwhd_t60_latch_pending(actor + head + 4, process);
}
inline bool registered(unsigned actor, unsigned process) {
    return pair() && wwhd_t60_latch_pending(actor + 0x669, hit_clock::stamp() - unsigned(t60::tick30())) &&
           wwhd_t60_latch_pending(actor + 0x66a, process);
}

// Same tag consumed by combat::Attack for both Moves. That server
// spends a strike only when Link's body actually accepts it (guard too).
inline void weapon(unsigned sphere) {
    wwhd_t60_latch_set(sphere + 5, t60_step_counter());
}

// The actor and cCcS may be compiled in separately localized objects.
// Keep one externally visible, POD-only handoff. Slots are retired at
// the next registration, after damage_check has had its opportunity.
struct Hit {
    unsigned target, process, at, source, id, type;
    unsigned char power, spl, se, cut, count, strong;
};
extern "C" {
__attribute__((visibility("default"))) inline Hit wwhd_fork_st_hits[0x300]{};
}
inline Hit* slot(unsigned tg, bool create) {
    // The collision server has at most 0x300 targets. A stale slot for
    // a deleted actor must not hide an existing entry after a collision.
    Hit* empty = nullptr;
    for (auto& h : wwhd_fork_st_hits) {
        if (h.target == tg) return &h;
        if (!h.target && !empty) empty = &h;
    }
    return create ? empty : nullptr;
}
inline void accepted(unsigned at, unsigned tg) {
    if (!pair()) return;
    const unsigned ts = gabi::load<unsigned>(tg + 0x44);
    const unsigned as = gabi::load<unsigned>(at + 0x44);
    if (as && at - as == 0xe9c - status && ts &&
        gabi::load<unsigned>(as + 12) == at - 0xe9c &&
        gabi::load<short>(at - 0xe9c + 14) == 0xbe &&
        gabi::load<unsigned>(ts + 12) == tg - 0x765c &&
        gabi::load<short>(tg - 0x765c + 14) == 0xa8) {
        wwhd_t60_latch_set(at + 8, gabi::load<unsigned>(as + 16));
        return;
    }
    if (!ts || !bone(tg - (ts - status))) return;
    const unsigned a = ts - status;
    if (gabi::load<unsigned>(ts + 12) != a || gabi::load<short>(a + 14) != 0xbe) return;
    const unsigned source = as ? gabi::load<unsigned>(as + 12) : 0;
    if (!source) return;
    auto* h = slot(tg, true);
    if (!h) return;
    wwhd_t60_latch_set(a + head + 9, gabi::load<unsigned>(ts + 16));
    *h = {tg, gabi::load<unsigned>(ts + 16), at, source, gabi::load<unsigned>(as + 16),
          gabi::load<unsigned>(at + 0x10), gabi::load<unsigned char>(at + 0x14),
          gabi::load<unsigned char>(at + 0x6f), gabi::load<unsigned char>(at + 0x6c)};
    if (gabi::load<short>(source + 14) == 0xa8) {
        h->cut = gabi::load<unsigned char>(source + 0x3ac);
        h->count = gabi::load<unsigned char>(source + 0x3ad);
        h->strong = gabi::load<unsigned char>(source + 0x69e8);
    }
}
inline void clearHits(unsigned actor, unsigned id) {
    if (!wwhd_t60_latch_pending(actor + head + 9, id)) return;
    for (auto& h : wwhd_fork_st_hits)
        if (bone(h.target - actor)) h.target = 0;
    wwhd_t60_latch_set(actor + head + 9, ~id);
}

// Link can still be reading the previous Move's live attack object.
// Publish a changed reaction only when both executes are complete.
inline void stage(unsigned at, unsigned char old) {
    if (!pair()) return;
    const auto next = gabi::load<unsigned char>(at + 0x6f);
    if (old == next || !wwhd_t60_latch_pending(at + 8, gabi::load<unsigned>(at - 0xe9c + 4))) return;
    wwhd_t60_latch_set(at + 6, t60_step_counter());
    wwhd_t60_latch_set(at + 7, next == 7);
    gabi::store<unsigned char>(at + 0x6f, old);
}
inline void prepare(unsigned at) {
    if (!pair() || gabi::load<unsigned>(at + 0x10) != 0x01000000) return;
    if (wwhd_t60_latch_pending(at + 6, t60_step_counter()))
        gabi::store<unsigned char>(at + 0x6f, wwhd_t60_latch_pending(at + 7, 1) ? 7 : 6);
    if (at - gabi::load<unsigned>(at + 0x44) == 0xe9c - status)
        wwhd_t60_latch_set(at + 8, ~gabi::load<unsigned>(at - 0xe9c + 4));
}
} // namespace fork60::stalfos
