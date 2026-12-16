// FORK: only the selected MoveBG actors use this. No global BG timing change.
#pragma once
#include "d/fork_hybrid.h"
#include "d/fork_passengers.h"
#include "d/actor/fork_lift_motion.h"
#include "d/actor/fork_lift_carrier.h"
#include "d/t60_whole.h"

namespace fork60::lift {
// The Step lives through the ordinary execute on tick30. Run its decisions,
// chases and effects once with the original dt, without marking it whole.
struct Step {
    float dt = 1.f;
    bool split = false;
    Step(bool supported) {
        if (supported && mode() == 1 && t60::dt() < 1.f) {
            split = true;
            dt = t60_set_dt(1.f);
            if (t60::tick30())
                t60py_swap_begin();
        }
    }
    void restore() {
        if (split) {
            if (t60::tick30())
                t60py_swap_end();
            t60_set_dt(dt);
            split = false;
        }
    }
    ~Step() { restore(); }

    // Restore the actor's frame start for the final calculation. Never restore
    // mBgMtx or the mesh: MoveBGExecute must carry from the last real sample.
    template<class A, class Predict>
    bool advance(A* a, float vibration, Predict predict, float* offset = nullptr) {
        if (!split) {
            // A held carrier or one falling back to whole-frame execution
            // must lose its previous per-step marker on this real pass.
            if (enabled() && step() && t60::tick30())
                wwhd_t60_latch_set(stepKey(gabi::ea(a)), ~u32(a->mBsPcId));
            return false;
        }
        static Interval slots[256]{};
        const u32 actor = gabi::ea(a), id = a->mBsPcId, mesh = gabi::ea(a->mpBgW.get());
        // FORK: restore the real dt before the caller's whole-frame Guard.
        // Only an unresolved load or this lift's own held Link defers it.
        // A hold outlives its last request by one frame. Give that rider
        // the entire move on tick30 but advertise eligibility immediately
        // so Link doesn't keep requesting the hold indefinitely.
        const unsigned riders = passengers::state(actor, id);
        if (riders != passengers::Clear) {
            restore();
            wwhd_t60_latch_set(stepKey(actor), riders == passengers::Mixed ? ~id : id);
            return false;
        }
        const u32 tag = t60w::frameTag();
        Interval& interval = slots[u32(a->mpBgW->m_id)];
        auto& p = a->current.pos;
        if (t60::first_step() || !interval.matches(actor, id, mesh, tag)) {
            const Pose start{p.x, p.y, p.z, vibration};
            interval = {actor, id, mesh, tag, start, start};
            if (!t60::tick30())
                predict(interval.end);
        }
        const Pose pose = t60::tick30() ? interval.start : interval.at(float(t60::step()) * dt);
        p.x = pose.x;
        p.y = pose.y;
        p.z = pose.z;
        if (offset)
            *offset = pose.vibration;
        if (!t60::tick30()) {
            wwhd_t60_latch_set(stepKey(actor), id);
            return true;
        }
        a->old.pos.x = pose.x;
        a->old.pos.y = pose.y;
        a->old.pos.z = pose.z;
        interval.actor = 0;
        return false;
    }
};
} // namespace fork60::lift
