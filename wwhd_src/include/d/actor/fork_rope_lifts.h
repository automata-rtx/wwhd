// FORK: physical samples between the original decisions of Mflft, Klft and Ilift.
#pragma once
#include "d/actor/fork_surface.h"
#include "d/actor/fork_rope_contact.h"

namespace fork60::rope {
// Both actor orders use the virtual lift callback. Never carry a preview
// across a step or a reused BG slot.
struct Support {
    u32 actor, process, stamp;
    float x, y, z, rate;
    template<class A> bool live(A* a) const {
        return actor == gabi::ea(a) && process == a->mBsPcId && stamp == t60_step_counter();
    }
    template<class A, class Chase> void command(A* a, cXyz* destination, Chase chase) {
        if (!live(a))
            *this = {gabi::ea(a), a->mBsPcId, t60_step_counter(), 0, a->current.pos.y, 0, a->mLiftUpRate};
        // Use guest locals for the native chase, including its rounding.
        gabi::Local<be<f32>> height, gain;
        *height.get() = y;
        *gain.get() = rate;
        const float dt = t60_set_dt(1.f);
        chase(height.get(), destination->y, .2f, 1000.f * rate);
        chase(gain.get(), 1.f, 1.f, .05f);
        t60_set_dt(dt);
        x = destination->x;
        z = destination->z;
        y = *height.get();
        rate = *gain.get();
    }
};
// One delay belongs to the lift, shared by all three ropes. Count active
// executes, so a pause spends no time and a whole step preserves any half.
struct CutClock {
    u32 actor, process, mesh, stamp;
    bool half;
    template<class A> void start(A* a) {
        *this = {gabi::ea(a), a->mBsPcId, gabi::ea(a->pm_bgw), t60_step_counter(), false};
    }
    template<class A> bool count(A* a, float dt) {
        if (actor != gabi::ea(a) || process != a->mBsPcId || mesh != gabi::ea(a->pm_bgw)) {
            // A timer inherited from whole-frame play starts on the native grid.
            start(a);
            half = dt != 1.f && !t60::tick30();
            return !half;
        }
        if (stamp == t60_step_counter()) return false;
        stamp = t60_step_counter();
        if (dt == 1.f) return true;
        half = !half;
        return !half;
    }
};
inline CutClock* cutClock(dBgW* bg) {
    static CutClock clocks[256]{};
    if (!bg) return nullptr;
    const u32 slot = bg->m_id;
    return slot < 256 ? &clocks[slot] : nullptr;
}

// Collision Move follows actor execution. Read the registered cylinder
// on the next physical execute, before Move can replace its result.
// The original timer 15 first accepts another hit at 9 (six intervals).
struct Window {
    u32 actor, process, probe, last;
    bool paid, sampled;
    template<class A> void bind(A* a) {
        if (actor != gabi::ea(a) || process != a->mBsPcId)
            *this = {gabi::ea(a), a->mBsPcId, 0, 0, false, false};
    }
    bool ready(u32 at) const { return !paid || at - last >= 12; }
    template<class A> bool submit(A* a, int i) {
        bind(a);
        const u32 now = t60_step_counter();
        // The native closing list also serves whole-step attacks. Keep it
        // intact during shake, but never register an already broken rope.
        if (a->mRopeCut[i] || (!t60::tick30() && (!ready(now) || a->mRopeHitTimer[i] > 10)))
            return false;
        probe = now;
        sampled = true;
        return true;
    }
    template<class A> bool accept(A* a, int i) {
        bind(a);
        const u32 now = t60_step_counter();
        if (!sampled || (now - probe != 1 && !(t60::tick30() && now - probe == 2)) ||
            !ready(probe) || a->mRopeHitTimer[i] > 10)
            return false;
        sampled = false;
        last = probe;
        paid = true;
        return true;
    }
    template<class A> bool justHit(A* a) const {
        return paid && actor == gabi::ea(a) && process == a->mBsPcId &&
               t60_step_counter() - last <= 2;
    }
};
inline float travel(float initial, float final) {
    // Both path motors change speed BEFORE moving. Sample before clipping.
    return .5f * initial + .375f * (final - initial);
}
inline float fall(float y, float speed, float floor) {
    // Mflft moves BEFORE gravity. A platform supported by lava stays put.
    if (speed == 0 && y <= floor) return floor;
    float next = speed - 5.f;
    if (next < -300.f) next = -300.f;
    const float mid = y + (.5f * speed - .125f * (next - speed));
    return mid > floor ? mid : floor;
}
inline s16 halfAngle(s16 a, s16 b) {
    return s16(a + s16(b - a) / 2);
}
inline s16 ease(s16 a, s16 target, int divisor, int cap) {
    const int d = s16(target - a) / divisor;
    return halfAngle(a, s16(a + (d < -cap ? -cap : d > cap ? cap : d)));
}
inline float wave(s16 frame, int frequency) {
    return cM_ssin(frame * frequency + frequency / 2);
}

// The oscillators read their amplitudes BEFORE the chases. The actor fields
// already hold the next envelope, so remember the values used by the mesh.
struct Envelope {
    float pitch, roll, x, z, sink;
    Envelope between(Envelope b) const {
        return {(.5f * pitch + .5f * b.pitch), (.5f * roll + .5f * b.roll),
                (.5f * x + .5f * b.x), (.5f * z + .5f * b.z), (.5f * sink + .5f * b.sink)};
    }
};
struct History {
    u32 actor, id, mesh, stamp;
    Envelope last;
    template<class A>
    Envelope sample(A* a, dBgW* bg, Envelope current) {
        const u32 now = t60_step_counter();
        if (t60::tick30())
            *this = {gabi::ea(a), a->mBsPcId, gabi::ea(bg), now, current};
        else if (actor == gabi::ea(a) && id == a->mBsPcId && mesh == gabi::ea(bg) && now - stamp == 1)
            return last.between(current);
        return current;
    }
};
template<class A>
Envelope envelope(A* a, dBgW* bg, Envelope current) {
    static History history[256]{};
    return history[u32(bg->m_id)].sample(a, bg, current);
}

// Preserve a brief board even when the rider jumps off before the normal
// callback. Sustained contact still uses the full closing displacement.
// Store measurements only. Never dereference a rider after its callback.
struct Load {
    float x, y, z, dx, dz;
    bool player, moving;
};
struct Rides {
    struct Hit {
        u32 lift, process, mesh, rider, stamp;
        bool used, closed, later;
        Load load;
    } hits[256]{};
    struct Visit { u32 lift, process, stamp; } visits[256]{};

    template<class A>
    const Load* playerAtMidpoint(A* a, dBgW* bg) const {
        for (const auto& h : hits)
            if (h.used && !h.closed && h.load.player &&
                h.stamp == t60_step_counter() - u32(t60::tick30()) &&
                h.lift == gabi::ea(a) && h.process == a->mBsPcId && h.mesh == gabi::ea(bg))
                return &h.load;
        return nullptr;
    }

    // One response per rider. A converted rider seen only at close is
    // aboard for one sample, just like a board followed by a mid-pair exit.
    // A whole-frame rider has only one callback opportunity.
    template<class A>
    bool report(A* a, dBgW* bg, u32 rider, Load load, bool& brief) {
        const u32 now = t60_step_counter(), lift = gabi::ea(a), mesh = gabi::ea(bg);
        const bool close = t60::tick30();
        Hit* free = nullptr;
        for (auto& h : hits) {
            if (!h.used || now - h.stamp > 2 || (h.closed && now != h.stamp)) {
                if (!free) free = &h;
                continue;
            }
            if (h.lift != lift || h.process != a->mBsPcId || h.mesh != mesh || h.rider != rider)
                continue;
            if (now == h.stamp) return false;
            if (close && now - h.stamp == 1) {
                brief = false;
                free = &h;
                break;
            }
        }
        const auto& v = visits[u32(bg->m_id)];
        const bool later = v.lift == lift && v.process == a->mBsPcId && v.stamp == now;
        if (free) *free = {lift, a->mBsPcId, mesh, rider, now, true, close, later, load};
        return close;
    }
    template<class A, class Apply>
    void preview(A* a, dBgW* bg, Apply apply) const {
        for (const auto& h : hits)
            if (h.used && !h.closed && h.stamp == t60_step_counter() &&
                h.lift == gabi::ea(a) && h.process == a->mBsPcId && h.mesh == gabi::ea(bg))
                apply(a, h.load, true);
    }
    template<class A, class Apply>
    void consume(A* a, dBgW* bg, Apply apply) {
        const u32 now = t60_step_counter(), lift = gabi::ea(a);
        visits[u32(bg->m_id)] = {lift, a->mBsPcId, now};
        for (auto& h : hits) {
            if (!h.used || h.closed || h.lift != lift || h.process != a->mBsPcId ||
                h.mesh != gabi::ea(bg)) continue;
            // A rider executing later still has its closing callback ahead.
            const u32 due = h.later ? 2 : 1;
            if (now - h.stamp < due) continue;
            h.used = false;
            if (now - h.stamp == due) {
                // If actor order changes on the closing step, a later
                // duplicate must not apply this contact a second time.
                if (t60::tick30()) {
                    h.used = h.closed = true;
                    h.stamp = now;
                }
                const float dt = t60_set_dt(1.f);
                apply(a, h.load, true);
                t60_set_dt(dt);
            }
        }
    }
};
inline bool sampling(dBgW* bg) {
    return mode() == 1 && t60::steps() == 2 && bg && bg->ChkUsed();
}
} // namespace fork60::rope
