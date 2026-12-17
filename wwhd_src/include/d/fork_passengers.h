// FORK: only the selected moving surfaces consult this host-side history.
#pragma once
#include "d/fork_hybrid.h"

#if defined(GABI_GAME_BUILD) && GABI_T60
extern "C" __attribute__((visibility("default"))) unsigned wwhd_fork_passengers(unsigned actor, unsigned id);
extern "C" __attribute__((visibility("default"))) void wwhd_fork_attach(unsigned poly, unsigned pos);
extern "C" __attribute__((visibility("default"))) unsigned wwhd_fork_climb(unsigned poly, unsigned pos, unsigned op);
#endif

namespace fork60::passengers {
// Link and the BG server live in different game units. Return the live
// mesh identity on success, zero when the caller must keep the hold.
// 0 query, 1 seed, 2 advance, 3 apply initial native move and seed, 4 release.
inline unsigned climb(unsigned poly, unsigned pos, unsigned op) {
#if defined(GABI_GAME_BUILD) && GABI_T60
    if (mode() == 1) return wwhd_fork_climb(poly, pos, op);
#else
    (void)poly; (void)pos; (void)op;
#endif
    return 0;
}
// Capture the mesh at impact, before the next actor can move it.
inline void attach(unsigned poly, unsigned pos) {
#if defined(GABI_GAME_BUILD) && GABI_T60
    if (mode() == 1)
        wwhd_fork_attach(poly, pos);
#else
    (void)poly;
    (void)pos;
#endif
}
enum State : unsigned { Clear, Mixed, PlayerHeld };
inline unsigned state(unsigned actor, unsigned id) {
#if defined(GABI_GAME_BUILD) && GABI_T60
    return wwhd_fork_passengers(actor, id);
#else
    (void)actor;
    (void)id;
    return Clear;
#endif
}

// The scene increments mCounter0 after all actors on tick30. Read only
// the previous bank, even if a rider executes before its carrier.
struct History {
    // Only the last confirmed Link contact on the closing step matters.
    // A midpoint touch must not hold a wheel after a jump or transfer.
    struct PlayerContact {
        unsigned actor, id, player, process, frame;
    } link[2]{};
    void board(unsigned actor, unsigned id, unsigned player, unsigned process, unsigned frame) {
        link[frame & 1] = {actor, id, player, process, frame};
    }
    bool riding(unsigned actor, unsigned id, unsigned player, unsigned process, unsigned frame) const {
        const auto& last = link[(frame - 1) & 1];
        return last.frame == frame - 1 && last.actor == actor && last.id == id &&
               last.player == player && last.process == process;
    }

    struct Bank {
        unsigned tag, count;
        bool overflow;
        struct Contact { unsigned actor, id; } hits[256];
        bool contains(unsigned actor, unsigned id) const {
            for (unsigned i = 0; i < count; ++i)
                if (hits[i].actor == actor && hits[i].id == id)
                    return true;
            return overflow;
        }
    } banks[2]{};
    void record(unsigned actor, unsigned id, unsigned frame) {
        Bank& bank = banks[frame & 1];
        if (bank.tag != frame) {
            bank.tag = frame;
            bank.count = 0;
            bank.overflow = false;
        }
        if (bank.contains(actor, id))
            return;
        // A released BG slot can be reused within one frame. Keep both
        // identities and fall back conservatively on excessive churn.
        if (bank.count == 256)
            bank.overflow = true;
        else
            bank.hits[bank.count++] = {actor, id};
    }
    bool mixed(unsigned actor, unsigned id, unsigned frame) const {
        const unsigned previous = frame - 1;
        const Bank& bank = banks[previous & 1];
        return bank.tag == previous && bank.contains(actor, id);
    }
};
} // namespace fork60::passengers
