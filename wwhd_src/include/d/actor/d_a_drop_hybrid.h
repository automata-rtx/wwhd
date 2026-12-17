// FORK: physical halves for free field items and Boko. No guest layout changes.
#pragma once
#include "d/fork_hybrid.h"

namespace hybridDrop {
inline bool enabled() {
    return t60::dt() == .5f && t60::steps() == 2 && fork60::mode() == 1;
}

// Only a completed first move can shorten a tick30 move. Keep ownership
// through nested executes, never evict a live pair, and discard on reuse.
template<class Actor, class State> struct Step {
    struct Pair : State {
        Actor* actor;
        u32 id, step;
        float x, y, z, vy, g, cap;
        float mx, my, mz, vx, midVy, vz;
    };
    static inline Pair slots[128];
    static inline Pair* active;
    Pair* outer = active;
    bool line = false;

    Step(Actor* a, bool start) {
        active = nullptr;
        if (!enabled()) return;
        const u32 now = t60_step_counter();
        if (t60::first_step()) {
            if (!start) return;
            for (auto& p : slots) {
                if (p.actor && p.step == now) continue;
                p = {};
                p.actor = a;
                p.step = now;
                p.id = a->mBsPcId;
                active = &p;
                break;
            }
        } else {
            for (auto& p : slots) {
                if (p.actor == a && p.step + 1 == now && p.id == a->mBsPcId) {
                    active = &p;
                    break;
                }
            }
        }
        // Halving travel can take each segment below Acch's wall radius.
        if (active && !(a->mAcch.m_flags & dBgS_Acch::LINE_CHECK)) {
            a->mAcch.OnLineCheck();
            line = true;
        }
    }
    ~Step() {
        if (line) active->actor->mAcch.OffLineCheck();
        if (active && t60::tick30()) active->actor = nullptr;
        active = outer;
    }
    static Pair* get(Actor* a) {
        return active && active->actor == a ? active : nullptr;
    }
    static bool mid(Actor* a) { return !t60::tick30() && get(a); }

    // Use the shared speed-first mover for both samples. At large map
    // coordinates two float additions can drift every frame, and two
    // individually clamped arcs needn't add up to the clamped stock move.
    // Round once per uninterrupted axis, before the second terrain check.
    static void move(Actor* a, const cXyz* push = nullptr) {
        auto* p = get(a);
        auto& q = a->current.pos;
        auto& v = a->speed;
        const float x = q.x, y = q.y, z = q.z, vy = v.y;
        const float dt = t60_set_dt(.5f);
        fopAcM_posMoveF(a, nullptr);
        t60_set_dt(dt);
        if (t60::first_step()) {
            p->x = x; p->y = y; p->z = z; p->vy = vy;
            p->g = a->gravity; p->cap = a->maxFallSpeed;
            p->mx = q.x; p->my = q.y; p->mz = q.z;
            p->vx = v.x; p->midVy = v.y; p->vz = v.z;
        } else {
            if (x == p->mx && v.x == p->vx) q.x = p->x + p->vx;
            if (z == p->mz && v.z == p->vz) q.z = p->z + p->vz;
            if (y == p->my && vy == p->midVy && a->gravity == p->g && a->maxFallSpeed == p->cap) {
                const float next = p->vy + p->g;
                const float end = next < p->cap ? p->cap : next;
                v.y = end;
                q.y = p->y + end;
            }
            // A displacement arriving after the first sample is owed in full.
            if (push) {
                q.x = float(q.x) + push->x;
                q.y = float(q.y) + push->y;
                q.z = float(q.z) + push->z;
            }
        }
    }
};
} // namespace hybridDrop
