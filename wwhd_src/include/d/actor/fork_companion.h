// Controlled companions move BEFORE dispatching the next player command.
// Keep command timers and native attack registration with that dispatch.
#pragma once
#include "d/fork_contact.h"
#include "d/actor/fork_companion_input.h"

namespace hybridCompanion {
struct Point {
    float x, y, z;
    template<class V> void read(const V& v) { x = v.x; y = v.y; z = v.z; }
    template<class V> void write(V& v) const { v.x = x; v.y = y; v.z = z; }
    template<class V> bool at(const V& v) const { return x == v.x && y == v.y && z == v.z; }
};

// t60w already marked an interpolated skeleton. Give it this step's
// checked base, without a holder offset or a second animation advance.
// As in t60nh::picture, keep joint callback writes and morph blends private.
template<bool medli, class A> static inline void pose(A* a, t60nh::Morf body,
                                         t60nh::Morf arm = {}, t60nh::Morf wing = {}) {
    static unsigned char saved[sizeof(A)];
    static t60nh::Keep poses[3];
    t60nh::rigidNote(gabi::ea(a));
    memcpy(saved, a, sizeof(A));
    t60nh::keep(poses[0], body);
    t60nh::keep(poses[1], arm);
    t60nh::keep(poses[2], wing);
    const float dt = t60_set_dt(1.f);
    a->setBaseMtx();
    if constexpr (medli) a->setAttention(true);
    Point eye, attention, head;
    eye.read(a->eyePos);
    attention.read(a->attention_info.position);
    head.read(a->mEyePos);
    t60_set_dt(dt);
    for (auto& p : poses) t60nh::restore(p);
    memcpy(a, saved, sizeof(A));
    eye.write(a->eyePos);
    attention.write(a->attention_info.position);
    head.write(a->mEyePos);
}

struct Step {
    const void* actor;
    unsigned id, tick, action;
    int phase;
    Point start, intended, checked, origin, push;
    float vy, gravity, limit, forward, extraX, extraZ, midVy, slideX, slideZ;
    short yaw;
    bool grounded, landed, stop, canceled, wind, confirmed;
    Point windStart;
    unsigned char polygon[sizeof(cBgS_PolyInfo)];
    Command cmd;
    short waistX, waistY, facing, firstYaw;
    bool mirror, special, turning;
};
// Only player slot zero can start a pair. Never put host state in the guest actor.
template<class A> inline Step pending{};

template<class A> static inline bool hasControl(A* a) {
    return dComIfGp_getPlayer(0) == a && !(a->actor_status & 0x2000) &&
        !(a->mNpcFlags & 3) && !a->eventInfo.mCommand && !a->demoActorID &&
        a->home.roomNo >= 0 && (unsigned)a->current.roomNo < 64 && a->mActionStatus > 0;
}
template<class A> static inline bool freeControl(A* a) {
    if (!fork60::contact::midpoint() || t60::tick30() || !hasControl(a) ||
        a->mAcch.ChkWaterIn()) return false;
    const auto& s = pending<A>;
    if (s.actor == a && s.tick == t60_step_counter() && s.id == a->mBsPcId) return false;
    if (!a->mAcch.ChkGroundHit()) return true;
    auto* p = static_cast<cBgS_PolyInfo*>(&a->mAcch.m_gnd);
    return p->mpBgW && gabi::call<BOOL>(0x02008254, dComIfG_Bgsp(), p);
}

template<class A> static inline bool closing(A* a) {
    const auto& s = pending<A>;
    return fork60::contact::active() && t60::tick30() && !t60::first_step() &&
           s.actor == a && s.id == a->mBsPcId && s.tick + 1 == t60_step_counter();
}
template<class A, class Action> static inline Step* take(A* a, const Action& action, bool released) {
    if (!closing(a)) return nullptr;
    auto& s = pending<A>;
    s.actor = nullptr;
    // A new owner or an external placement cancels the unspent leg. Returning
    // nullptr here would run a second, whole-frame move from the midpoint.
    s.canceled = released || !hasControl(a) || !s.checked.at(a->current.pos) ||
                 s.phase != a->mActionStatus || action.i != -1 || action.d || s.action != action.f;
    // Finish the already committed movement on its original heading.
    // An external turn or takeover owns the new heading instead.
    if (!s.canceled && s.turning && a->current.angle.y == s.firstYaw)
        a->current.angle.y = s.yaw;
    if constexpr (requires { a->mWaistRotX; }) {
        if (s.mirror && !s.canceled) {
            a->mWaistRotX = s.waistX;
            a->mWaistRotY = s.waistY;
            a->shape_angle.y = s.facing;
        }
    }
    return &s;
}

// The native command computes the next heading after travel. Expose the
// first half of its bounded turn now, without turning the prior velocity.
template<class A> static inline void turn(A* a, Step& s, short scale, short high, short low) {
    if (a->current.angle.y != s.yaw) return;
    const float dt = t60_set_dt(1.f);
    cLib_addCalcAngleS(&a->current.angle.y, s.cmd.angle, scale, high, low);
    t60_set_dt(dt);
    s.firstYaw = s.yaw + short(a->current.angle.y - s.yaw)/2;
    s.turning = true;
    a->current.angle.y = s.firstYaw;
}

// Read CPad through its step view, including on the whole-frame dispatch.
// Keep the HD entry points used by these actors (their local A/B names).
template<bool medli, class A> static inline void sample(A* a, Step& s, bool close) {
    auto& c = s.cmd;
    const float dt = t60_set_dt(.5f);
    c.launch |= gabi::call<BOOL>(0x02007898, 0) != 0;
    c.cancel |= gabi::call<BOOL>(0x020078BC, 0) != 0;
    c.back |= a->mAcch.ChkGroundHit() && gabi::call<BOOL>(0x02007840, 0);
    double stick;
    short angle;
    if constexpr (medli) {
        stick = gabi::call<float>(0x020079B4, 0);
        angle = a->getStickAngY(0);
    } else {
        stick = gabi::call<double>(0x020079B4, 0);
        angle = a->getStickAngY();
    }
    t60_set_dt(dt);
    // Movement precedes the command that sets the NEXT velocity. Integrate
    // the two equal-duration inputs in world space, never average signed
    // angles across the wrap. Preserve an unchanged command bit for bit.
    if (!close) {
        c.actor = a;
        c.stick = stick;
        c.angle = angle;
    } else if (c.angle == angle || !stick || !c.stick) {
        if (!c.stick) c.angle = angle;
        c.stick = (c.stick + stick) * .5;
    } else if (short(c.angle - angle) == -32768) {
        if (stick > c.stick) c.angle = angle;
        c.stick = __builtin_fabs(c.stick - stick) * .5;
    } else {
        float x = float(c.stick*cM_ssin(c.angle) + stick*cM_ssin(angle));
        float z = float(c.stick*cM_scos(c.angle) + stick*cM_scos(angle));
        c.stick = .5 * __builtin_sqrtf(x*x + z*z);
        if (c.stick > 1.) c.stick = 1.;
        if (c.stick) c.angle = cM_atan2s(x,z);
    }
}

struct Dispatch {
    Command* saved;
    template<class A, class Action> Dispatch(A* a, const Action& action) : saved(current()) {
        auto& s = pending<A>;
        current() = nullptr;
        if (fork60::contact::active() && s.confirmed && s.tick + 1 == t60_step_counter() &&
            s.cmd.actor == a && s.id == a->mBsPcId && hasControl(a) &&
            s.action == action.f && s.phase == a->mActionStatus) {
            s.confirmed = false;
            current() = &s.cmd;
        }
    }
    ~Dispatch() { current() = saved; }
};

// Keep the host RAII object's declaration out of gen.py's guest locals.
template<class A, class Action> static inline Dispatch dispatchFor(A* a, const Action& action) {
    return Dispatch(a, action);
}

// Both actors update velocity before moving. Medli chases a signed target.
// Makar has a floor, including when the propeller changes it above current vy.
template<bool medli> static inline float vertical(float v, float g, float limit,
                                                  float t, float& velocity) {
    if (medli) g = v < limit ? g : v > limit ? -g : 0.f;
    const float end = v + g;
    const bool low = end < limit && (!medli || g < 0.f);
    const bool high = medli && g > 0.f && end > limit;
    if (!low && !high) {
        velocity = v + g * t;
        return t == 1.f ? end : .5f * v + .375f * g;
    }
    // Match the clamped full displacement. After the crossing travel at
    // the limit. Before it use the velocity-first arc over the shorter span.
    if (low && v <= limit) { velocity = limit; return t * limit; }
    const float cross = (limit - v) / g;
    if (t >= cross) { velocity = limit; return t * limit; }
    velocity = v + g * t;
    return t * limit + .5f * g * t * (t - cross);
}

template<bool medli, class A> static inline void half(A* a, Step& s, bool close) {
    auto& p = a->current.pos;
    auto& v = a->speed;
    const float vy = v.y, g = a->gravity, limit = a->maxFallSpeed;
    const bool stop = close && s.stop && s.landed && vy == 0.f;
    v.x = stop ? 0.f : a->speedF * cM_ssin(a->current.angle.y);
    v.z = stop ? 0.f : a->speedF * cM_scos(a->current.angle.y);
    float sx = 0.f, sz = 0.f;
    if constexpr (!medli) {
        sx = a->mSlideSpeed.x;
        sz = a->mSlideSpeed.z;
    } else if (s.wind) {
        sx = a->mWindVelocity.x;
        sz = a->mWindVelocity.z;
    }
    // The companion cylinders only enter the native server at the close.
    // Its accumulator stays live between halves. Split it privately and
    // charge any later change only on the remaining leg.
    const auto& c = a->mStts.m_cc_move;
    Point part{c.x - .5f*s.push.x, c.y - .5f*s.push.y, c.z - .5f*s.push.z};
    const float dt = t60_set_dt(.5f);
    const auto extra = fork60::contact::extra(gabi::ea(&a->mStts), part.x, part.z);
    t60_set_dt(dt);
    if constexpr (medli) {
        // Wind is evaluated after the native move and before Acch. A radial
        // source can be crossed by that move (including the native push).
        // If contact changes the second leg, recompute only its share from
        // the original chase state, keeping the first displacement spent.
        if (s.wind && (!close || stop || !s.intended.at(p) || s.forward != a->speedF ||
                       s.yaw != a->current.angle.y || !s.push.at(c) || extra.x || extra.z)) {
            Point here;
            here.read(p);
            if (!close) {
                s.windStart.read(a->mWindVelocity);
                p.x = (p.x + v.x) + (c.x + extra.x);
                p.z = (p.z + v.z) + (c.z + extra.z);
            } else {
                s.windStart.write(a->mWindVelocity);
                p.x = ((p.x - .5f*s.slideX) + .5f*v.x) + (part.x + extra.x);
                p.z = ((p.z - .5f*s.slideZ) + .5f*v.z) + (part.z + extra.z);
            }
            const float saved = t60_set_dt(1.f);
            daPy_py_objWindHitCheck(a, &a->mCyl2);
            t60_set_dt(saved);
            here.write(p);
            sx = a->mWindVelocity.x;
            sz = a->mWindVelocity.z;
        }
    }
    if (!close) { s.slideX = sx; s.slideZ = sz; }
    const bool same = close && !stop && s.forward == a->speedF && s.yaw == a->current.angle.y &&
                      s.intended.x == p.x && s.intended.z == p.z &&
                      sx == s.slideX && sz == s.slideZ;
    if (!close) { s.extraX = extra.x; s.extraZ = extra.z; }
    if (same) {
        p.x = ((s.start.x + v.x) + (c.x + (s.extraX + extra.x))) + sx;
        p.z = ((s.start.z + v.z) + (c.z + (s.extraZ + extra.z))) + sz;
    } else {
        p.x = ((p.x + .5f*v.x) + (part.x + extra.x)) + .5f*sx;
        p.z = ((p.z + .5f*v.z) + (part.z + extra.z)) + .5f*sz;
    }
    float next;
    if (close && !s.landed && s.intended.y == p.y && s.midVy == vy &&
        s.gravity == g && s.limit == limit) {
        vertical<medli>(s.vy, g, limit, 1.f, next);
        p.y = (s.start.y + next) + c.y;
    } else {
        const float dy = vertical<medli>(vy, g, limit, .5f, next);
        p.y = (p.y + dy) + part.y;
    }
    v.y = next;
    if (!close) s.midVy = next;
}

// Acch corrects current.pos itself. Give its line sweep the same carrier
// transform on old.pos, using the same poly key as RideCallBack. Accumulate
// only carrier travel for the frame origin used by Makar's height gauge.
template<class A> static inline void sweep(A* a, Step& s, bool close) {
    auto& bg = a->mAcch;
    auto& old = a->old.pos;
    const Point from = close ? s.checked : s.start;
    from.write(old);
    Point target;
    target.read(a->current.pos);
    const bool resting = bg.ChkGroundHit() && a->speed.y == 0.f && target.y == from.y;
    const bool support = bg.ChkGroundHit();
    auto* poly = static_cast<cBgS_PolyInfo*>(&bg.m_gnd);
    const float dt = t60_set_dt(.5f);
    if (support && poly->mpBgW && gabi::call<BOOL>(0x02008254, dComIfG_Bgsp(), poly) &&
        gabi::call<BOOL>(0x024EEABC, dComIfG_Bgsp(), poly)) {
        // Use old.pos as the passenger-history key for each rigid point.
        // Typical and TypicalRotY rotate around the deck, so the frame
        // origin, sweep start and unblocked target have different travel.
        const unsigned fn = gabi::load<unsigned>(unsigned(poly->mpBgW) + 0xA8);
        auto transform = [&](Point point) {
            point.write(old);
            gabi::call(0x024EF968, dComIfG_Bgsp(), poly, 1u, &old, 0u, 0u);
            point.read(old);
            return point;
        };
        if (fn == 0x024EE658 || fn == 0x024EE708) {
            target = transform(target);
            if (close) s.origin = transform(s.origin);
            const Point start = transform(from);
            if (!close) s.origin = start;
        } else {
            transform(from);
            const float dx = old.x - from.x, dy = old.y - from.y, dz = old.z - from.z;
            s.origin.x += dx;
            s.origin.y += dy;
            s.origin.z += dz;
            target.x += dx;
            target.z += dz;
        }
    }
    bg.CrrPos(dComIfG_Bgsp());
    // GroundCheck uses strict >. A propeller landing with zero gravity
    // may remain exactly on the checked plane. Never bridge a ledge.
    if (resting && !bg.ChkGroundHit() && bg.GetGroundH() != -1000000000.f &&
        bg.GetGroundH() + bg.m_ground_up_h == a->current.pos.y &&
        !(bg.m_flags & dBgS_Acch::GRND_NONE) && poly->mpBgW &&
        gabi::call<BOOL>(0x02008254, dComIfG_Bgsp(), poly)) {
        bg.m_flags = (bg.m_flags & ~u32(dBgS_Acch::GROUND_AWAY)) |
                     dBgS_Acch::GROUND_FIND | dBgS_Acch::GROUND_HIT;
        gabi::call(0x024EFBC0, dComIfG_Bgsp(), poly, a);
    }
#if defined(GABI_GAME_BUILD) && GABI_T60
    fork60::contact::wwhd_fork_contact_clip(gabi::ea(&a->mStts),
        a->current.pos.x - target.x, a->current.pos.z - target.z);
#endif
    t60_set_dt(dt);
    if (close) s.origin.write(old);
}

template<bool medli, class A> static inline Step* begin(A* a, bool stopOnLanding, bool wind = false, bool ceiling = false) {
    auto& s = pending<A>;
    s = {};
    s.actor = a;
    s.id = a->mBsPcId;
    s.tick = t60_step_counter();
    s.phase = a->mActionStatus;
    if constexpr (medli) s.action = a->mCurrPlayerActionFunc.f;
    else s.action = a->mPlayerAction.f;
    s.start.read(a->current.pos);
    s.origin = s.start;
    s.push.read(a->mStts.m_cc_move);
    s.vy = a->speed.y;
    s.gravity = a->gravity;
    s.limit = a->maxFallSpeed;
    s.forward = a->speedF;
    s.yaw = a->current.angle.y;
    s.grounded = a->mAcch.ChkGroundHit();
    s.stop = stopOnLanding;
    s.wind = wind;
    half<medli>(a, s, false);

    if constexpr (medli) {
        if (ceiling && a->current.pos.y > a->mBasePosY) a->current.pos.y = a->mBasePosY;
    }
    s.intended.read(a->current.pos);
    sweep(a, s, false);
    s.checked.read(a->current.pos);
    s.landed = !s.grounded && a->mAcch.ChkGroundHit();
    if (s.landed)
        memcpy(s.polygon, static_cast<cBgS_PolyInfo*>(&a->mAcch.m_gnd), sizeof(s.polygon));
    return &s;
}

template<class A, class C> static inline void publish(A* a, C* cylinder) {
    fork60::contact::body(fork60::contact::Companion, cylinder, &a->mStts,
                          &a->current.pos, !a->mAcch.ChkWaterIn());
}

template<bool medli, class A> static inline void correct(A* a, Step* s, bool moving) {
    if (!s) {
        a->mAcch.CrrPos(dComIfG_Bgsp());
    } else if (moving) {
        sweep(a, *s, true);
        if constexpr (!medli) sample<false>(a, *s, true);
        s->confirmed = true;
        if (s->landed) {
            gabi::Local<cBgS_PolyInfo> poly;
            memcpy(static_cast<void*>(poly.get()), s->polygon, sizeof(s->polygon));
            s->cmd.touch = gabi::call<BOOL>(0x02008254, dComIfG_Bgsp(), poly.get());
            s->cmd.height = s->checked.y;
        }
    } else if (s->checked.at(a->current.pos)) {
        s->origin.write(a->old.pos);
    }
}
} // namespace hybridCompanion
