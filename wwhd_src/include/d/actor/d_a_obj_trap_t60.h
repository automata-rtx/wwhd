/* d_a_obj_trap_t60.h (WWHD, true 60 build, 2026-11-19): the blade trap (Obj_Trap, d_a_obj_trap.cpp, daObjTrap_c) on a general step length
 * (dt = 1/N). Decomp build only. Separate file:
 * the actor's sources keep thin calls.
 *
 * Legacy patrol, wall / block checks and BG movement commit on tick30 at dt 1. Hybrid runs the
 * physical trap each half. The draw makes the light state on the
 * tick30 step's draw only (rule 14); the rest of the draw writes no logic state. Never held. dt 1: the original. Negative control: T60C_NEGCTRL runs the execute
 * on every step at dt. */
#pragma once
#include "d/t60_objw.h"
#include "d/actor/fork_puzzle.h"
#include "d/actor/fork_surface_rate.h"
#include <cmath>
#include <unordered_map>

class daObjTrap_c;
namespace objtrap_t60 {
static inline const t60w::Ops<daObjTrap_c>& ops() { return t60objw::Logic<daObjTrap_c>::kOps; }
/* the draw's light state: the tick30 step's draw only (rule 14) */
static inline bool drawStep() { return t60objw::drawStep(); }

// Intersect a relative XZ segment with the closed forward semicircle.
// Clip to the front first, then test the nearest point on that interval.
inline bool enters(double x, double z, double x1, double z1, double dx, double dz) {
    const double a = dx*x + dz*z, b = dx*x1 + dz*z1;
    if (!(a >= 0 || b >= 0)) return false;
    const double lo = a < 0 ? a/(a-b) : 0;
    const double hi = b < 0 ? a/(a-b) : 1;
    const double vx = x1-x, vz = z1-z, size = vx*vx + vz*vz;
    double t = size ? -(x*vx + z*vz)/size : 0;
    t = t < lo ? lo : t > hi ? hi : t;
    x += t*vx;
    z += t*vz;
    return x*x + z*z <= 400.*400.;
}

struct XZ {
    float x, z;
    template<class P> void read(const P& p) { x = p.x; z = p.z; }
    template<class P> void write(P& p) const { p.x = x; p.z = z; }
    template<class P> bool matches(const P& p) const { return p.x == x && p.z == z; }
};

struct Search {
    unsigned step, player, id;
    int room;
    XZ start, end, from, target, dir, previous;
    float speed;
    bool pending, whole;

    template<class Trap, class Player>
    bool valid(Trap* a, Player* p) const {
        return p && a->mDirectionValid == 1 && step + 1 == t60_step_counter() &&
               player == gabi::ea(p) && id == p->mBsPcId && room == p->current.roomNo &&
               end.matches(a->current.pos) && target.matches(a->mTarget) &&
               dir.matches(a->mDirection) && speed == a->mMoveSpeed;
    }

    template<class P> bool crosses(const P& to, bool continuous) const {
        const double x = double(to.x)-end.x, z = double(to.z)-end.z;
        return enters(continuous ? double(from.x)-start.x : x,
                      continuous ? double(from.z)-start.z : z, x, z, dir.x, dir.z);
    }

    // A later player has now supplied the previous segment. A held player
    // supplies one move per pair, in either order, known by the next opening.
    template<class Trap, class Player>
    bool complete(Trap* a, Player* p) {
        if (!pending) return false;
        pending = false;
        if (!valid(a,p)) return false;
        gabi::Local<cXyz> before;
        if (t60objw::fsOldEarlier(player,before.get()))
            return crosses(p->old.pos, room == p->old.roomNo);
        return crosses(p->current.pos, room == p->old.roomNo && from.matches(p->old.pos));
    }

    template<class Trap, class Player>
    void remember(Trap* a, Player* p) {
        end.read(a->mSavedPosition);
        target.read(a->mTarget);
        dir.read(a->mDirection);
        speed = a->mMoveSpeed;
        step = t60_step_counter();
        player = gabi::ea(p);
        id = p->mBsPcId;
        room = p->current.roomNo;
        previous.read(p->current.pos);
    }

    template<class Trap, class Player>
    bool sample(Trap* a, Player* p) {
        if (!p || a->mDirectionValid != 1) { *this = {}; return false; }
        const bool held = t60_held(p->mBsPcId);
        const bool continuation = valid(a,p);
        const bool closing = held && t60::tick30() && whole && continuation;
        if (!closing) {
            start.read(a->current.pos);
            from.read(p->current.pos);
        }
        const bool consistent = continuation && previous.matches(p->old.pos);
        remember(a,p);
        whole = held;
        if (held) {
            pending = t60::tick30();
            return false;
        }
        gabi::Local<cXyz> before;
        pending = !t60objw::fsOldEarlier(player,before.get());
        if (pending) return false;
        from.read(p->old.pos);
        // On closing the snapshot is still the frame start. Check the
        // actual preceding player endpoint instead of sweeping a teleport.
        const bool connected = t60::first_step() || !continuation ? from.matches(*before) : consistent;
        return crosses(p->current.pos, connected && p->old.roomNo == room);
    }
};

// Native chase updates velocity before adding it. Fractionally sum the
// geometric sequence v[n] = target + (v[0]-target)*.94^n. A clamped
// increment instead follows constant acceleration, x(.5)=.5*v0+.375*dv.
struct Stroke {
    bool open, chase, arrived;
    XZ end, finalSpeed, midpoint, velocity, target, direction, command;
    float speed;

    template<class Trap> bool resumes(Trap* a, bool pursuing) const {
        return open && chase == pursuing && midpoint.matches(a->current.pos) &&
               velocity.matches(a->mDisplacement) && target.matches(a->mTarget) &&
               direction.matches(a->mDirection) && command.matches(a->mSearchVelocity) &&
               speed == a->mMoveSpeed;
    }
    template<class Trap> void halfChase(Trap* a) {
        const auto& v = a->mDisplacement;
        const auto& goal = a->mSearchVelocity;
        const double change = .06 * std::hypot(double(goal.x)-v.x, double(goal.z)-v.z);
        const double q = change < 1 || change > 100 ? 1. : std::sqrt(.94);
        const double k = (.5+q)/((1+q)*(1+q));
        const double dx = double(finalSpeed.x)-v.x, dz = double(finalSpeed.z)-v.z;
        auto& p = a->mSavedPosition;
        p.x = float(p.x + .5*v.x + k*dx);
        p.z = float(p.z + .5*v.z + k*dz);
        velocity = {float(v.x + dx/(1+q)), float(v.z + dz/(1+q))};
    }
};

struct Motion {
    unsigned id;
    Search search;
    Stroke stroke;
    bool half;
    float amplitude;
    XZ base, offset, recoil;
};

// Keep elapsed recoil time over a paused execute. Only the search needs
// adjacent samples. Retire the state on teardown or a rate change.
static inline auto& motions() {
    static std::unordered_map<unsigned,Motion> states;
    return states;
}
template<class Trap> static Motion& motion(Trap* a) {
    auto& m = motions()[gabi::ea(a)];
    if (m.id != a->mBsPcId) {
        m = {};
        m.id = a->mBsPcId;
        // Entering Hybrid during an existing bounce. The native field
        // already holds the next amplitude after the .17 / 1 decay.
        const float next = a->mBounceAmplitude;
        m.amplitude = next > 1.f/.17f-1.f ? next/.83f : next+1.f;
    }
    return m;
}

// Like the two native static line checks, local to this actor unit.
// Both probes compete by travel from their own start. A hit placing the
// trap at world zero is valid and cannot use the original zero sentinel.
struct Probe {
    bool active, hit;
    double nearest;
    template<class P> bool accept(const P& v) {
        const double d = double(v.x)*v.x + double(v.z)*v.z;
        if (hit && d >= nearest) return false;
        hit = true;
        nearest = d;
        return true;
    }
};
static inline Probe& probe() { static Probe p{}; return p; }
}  // namespace objtrap_t60
