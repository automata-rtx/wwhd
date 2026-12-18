// Included at the parts implementation inside namespace Stalfos.
// Per-pair state is host-only. A different process at the same address,
// skipped execute, or changed mode cannot finish another actor's step.
#pragma once
namespace parts {
using hybrid::Point;

struct Leg {
    Point start, velocity, middle, goal;
    short rotX, rotY, rotZ;
    short pitch, yaw;
    float speed;
    int state;
    bool landed, newWait, docking, waiting;
};
struct Pair {
    st_class* actor;
    unsigned process, step;
    Leg legs[26];
    bool prepared, joined;
};
inline Pair pairs[64];
inline Pair* sampling;
inline const hybrid::Pose* sampled;
inline void jointMatrix(st_class* a, int joint) {
    if (sampled && sampling && sampling->actor == a) sampled->joint(a, joint);
    else joint_matrix(a, joint);
}

inline Pair* current(st_class* a) {
    if (!fork60::stalfos::pair()) return nullptr;
    if (sampling && sampling->actor == a) return sampling;
    if (!t60::tick30() || t60::first_step()) return nullptr;
    const unsigned now = fork60::hit_clock::stamp();
    for (auto& p : pairs)
        if (p.actor == a && p.process == a->mBsPcId && p.step + 1 == now)
            return &p;
    return nullptr;
}

inline Leg* leg(st_class* a, st_p* part) {
    auto* p = current(a);
    if (!p) return nullptr;
    const unsigned offset = gabi::ea(part) - gabi::ea(a->mParts);
    if (offset >= sizeof(a->mParts) || offset % sizeof(st_p)) return nullptr;
    auto& l = p->legs[offset / sizeof(st_p)];
    return l.state ? &l : nullptr;
}

// st_break_wait normally runs before this interval's part loop. An
// attachment may already follow the joint without starting the ten-step
// recovery countdown one decision early.
inline bool ready(st_class* a) {
    if (a->mPartsAttached < 25) return false;
    const auto* p = current(a);
    return !p || !p->joined;
}

// Split signed angle increments by differences so odd and wrapped s16
// rotations consume exactly the original increment, including negatives.
inline void turn(be<s16>& angle, short delta, bool first) {
    angle = short(angle + (first ? delta / 2 : delta - delta / 2));
}
inline void integrate(st_p* b, Leg& l, bool first) {
    auto& pos = b->mPartPos;
    auto& v = b->mPartVelocity;
    auto& r = b->mPartRot;
    auto& d = b->mPartRotAdd;
    turn(r.x, d.x, first);
    turn(r.y, d.y, first);
    turn(r.z, d.z, first);
    // A wall, ceiling, bounce or hit owns the remaining interval. Only
    // combine uninterrupted sums, to avoid an extra rounding per frame.
    auto advance = [first](float x, float start, float dx, float original) {
        if (!first && dx == original && x == start + .5f * original)
            return start + original;
        return x + .5f * dx;
    };
    pos.x = advance(pos.x, l.start.x, v.x, l.velocity.x);
    pos.z = advance(pos.z, l.start.z, v.z, l.velocity.z);
    // Move first. Unlike speed_pos_calc, the -50 test gates the next
    // subtraction, so -50 itself advances to -55 and then stays there.
    const float vy = l.velocity.y;
    const float dv = vy < -50.f ? 0.f : -2.5f;
    const float half = l.start.y + (.5f * vy - .25f * dv);
    if (!first && l.landed && v.y == 0.f) {
        // The contact stopped this part. Recheck the actual support
        // instead of applying the free-flight curvature above the floor.
        v.y = -2.5f;
    } else if (!first && !l.landed && pos.y == half && v.y == vy + dv) {
        pos.y = l.start.y + vy;
        v.y = vy + 2.f * dv;
    } else {
        const float step = v.y < -50.f ? 0.f : -2.5f;
        pos.y += .5f * v.y - .25f * step;
        v.y += step;
    }
}

// Steering is a single bounded turn per interval. Consume the selected
// velocity in two legs, including any change since the first leg.
inline void fly(st_p* b, Leg& l, bool first) {
    auto& p = b->mPartPos;
    const auto& v = b->mPartVelocity;
    if (first) l.velocity.read(v);
    auto step = [first](float x, float start, float mid, float v, float initial) {
        if (!first && v == initial && x == mid) return start + initial;
        return x + .5f * v;
    };
    p.x = step(p.x, l.start.x, l.middle.x, v.x, l.velocity.x);
    p.y = step(p.y, l.start.y, l.middle.y, v.y, l.velocity.y);
    p.z = step(p.z, l.start.z, l.middle.z, v.z, l.velocity.z);
    if (first) l.middle.read(p);
}
inline void flightTurn(st_p* b, Leg& l, bool first) {
    auto adjust = [first](be<s16>& x, short& initial) {
        if (first) {
            const short delta = short(x - initial);
            x = short(initial + delta / 2);
            initial = short(delta - delta / 2);
        } else x = short(x + initial);
    };
    adjust(b->mPartRot.x, l.rotX);
    adjust(b->mPartRot.y, l.rotY);
    adjust(b->mPartRot.z, l.rotZ);
    adjust(b->mFlyAngleX, l.pitch);
    adjust(b->mFlyAngleY, l.yaw);
    if (first) {
        const float end = b->mFlySpeed;
        b->mFlySpeed = l.speed + .5f * (end - l.speed);
        l.speed = end;
    } else b->mFlySpeed = l.speed;
}
// Dock against the current joint on each leg. Apply at most half the
// axis budget to a new target, even when it crosses behind the part.
inline void dock(st_p* b, Leg& l, const cXyz& goal, bool first) {
    auto& p = b->mPartPos;
    const auto& v = b->mPartVelocity;
    auto axis = [first](float x, float start, float mid, float to, float prev, float v, float old) {
        float cap = std::fabs(v) + 5.f;
        if (!first && x == mid && to == prev && v == old) x = start;
        else cap *= .5f;
        const float d = to - x;
        return x + (d > cap ? cap : d < -cap ? -cap : d);
    };
    p.x = axis(p.x, l.start.x, l.middle.x, goal.x, l.goal.x, v.x, l.velocity.x);
    p.y = axis(p.y, l.start.y, l.middle.y, goal.y, l.goal.y, v.y, l.velocity.y);
    p.z = axis(p.z, l.start.z, l.middle.z, goal.z, l.goal.z, v.z, l.velocity.z);
    if (first) {
        l.middle.read(p);
        l.goal.read(goal);
    }
    turn(b->mPartRot.x, b->mPartRotAdd.x, first);
    turn(b->mPartRot.y, b->mPartRotAdd.y, first);
    turn(b->mPartRot.z, b->mPartRotAdd.z, first);
}

// d_a_boko.h daBoko_c::mNowMode at 0x430. CARRY also remains set
// throughout a throw. Only WAIT and ENEMY_CARRY can use our matrix.
inline bool mace(st_class* a, unsigned actor) {
    if (!actor || stActor(actor).mBsPcId != a->mHeldWeaponEntityId ||
        stActor(actor).mProfName != 0x1cf || stActor(actor).mParameters != 2) return false;
    const unsigned mode = gabi::load<u8>(actor + 0x430);
    return mode == 0 || mode == 2;
}
inline void hand(st_class* a, unsigned weapon, bool returning) {
    mDoMtx_YrotM(stCalcMatrix().get(), (s16)(REG8_S(1) + 16000));
    mDoMtx_XrotM(stCalcMatrix().get(), (s16)REG8_S(2));
    mDoMtx_ZrotM(stCalcMatrix().get(), (s16)REG8_S(3));
    MtxTrans(1, (f32)REG8_F(9), (f32)REG8_F(10), REG8_F(11) + 65.0f);
    if (a->mAmbushTrigger)
        MtxTrans(0, 20000.0f, 20000.0f, 20000.0f);
    u32 model = stHeldWeapon(weapon).mpModel.v.get();
    if (model) {
        copy_model_matrix(model, stCalcMatrix().v.get());
        if (returning && !a->mAmbushTrigger) {
            const auto& mat = *stCalcMatrix().get();
            stActor(weapon).current.pos.set(mat.m[0][3], mat.m[1][3], mat.m[2][3]);
        }
    }
}
inline void place(st_class* a, st_p* b) {
    MtxTrans(0, (f32)b->mPartPos.x, (f32)b->mPartPos.y, (f32)b->mPartPos.z);
    mDoMtx_YrotM(stCalcMatrix().get(), (s16)b->mPartRot.y);
    mDoMtx_XrotM(stCalcMatrix().get(), (s16)b->mPartRot.x);
    const float sx = a->mEnemyIce.mScaleXZ, sy = a->mEnemyIce.mScaleY;
    MtxScale(1, sx, sy, sx);
}

inline bool headTurn(st_class* a, unsigned frame) {
    const unsigned key = gabi::ea(&a->mNoHitTimer);
    return a->mHeadState && wwhd_t60_latch_pending(key + 5, frame) &&
           wwhd_t60_latch_pending(key + 6, a->mBsPcId);
}
inline bool unread(st_class* a) {
    if (a->mNoHitTimer == 1 && hybrid::expiredMid(a)) {
        // Discard protected hits on the first vulnerable midpoint. If
        // the closing reader missed its turn, registering the head again
        // would clear a hit accepted on that very midpoint.
        auto& head = a->mBodySph[0];
        return (head.mObjTg.mRPrm & 1) && headTurn(a, a->mFrameCounter) &&
               hybrid::received(a, gabi::ea(&head), head.mObjTg.mHitObj);
    }
    for (auto& s : a->mBodySph)
        if (s.mObjTg.mRPrm & 1) return true;
    return false;
}
inline bool canPublish(st_class* a) {
    return !a->mTgMode && (!a->mNoHitTimer ||
           (a->mNoHitTimer == 1 && hybrid::reopens(a))) && !unread(a);
}
// A hit accepted before the protection boundary belongs to the loose
// head. Let the normal reader consume it before st_break_wait shields it.
inline bool lastHit(st_class* a) {
    const auto& tg = a->mBodySph[0].mObjTg;
    const int state = a->mParts[15].mPartState;
    return fork60::stalfos::pair() && a->mActionState == ST_ACTION_BREAK_WAIT &&
           a->mMode == 1 && a->mReassembleWait == 1 && a->mHeadState &&
           (state == 6 || state == 7) && (tg.mRPrm & 1) && tg.mHitObj;
}

// These two clocks originate at a checked contact. Keep the phase
// alongside the native countdown, keyed by process, across pair slots.
inline void phase(st_class* a, bool death, bool early) {
    if (fork60::stalfos::pair())
        wwhd_t60_latch_set(gabi::ea(&a->mParts[15]) + (death ? 7 : 6),
                           early ? unsigned(a->mBsPcId) : ~unsigned(a->mBsPcId));
}
inline bool earlyPhase(st_class* a, bool death) {
    return fork60::stalfos::pair() &&
           wwhd_t60_latch_pending(gabi::ea(&a->mParts[15]) + (death ? 7 : 6), a->mBsPcId);
}
inline bool upperActor(st_class* a, unsigned addr) {
    return addr && stActor(addr).mBsPcId == a->mUpperBodyEntityId && stActor(addr).mProfName == 0xbe;
}
inline void target(st_class* a, unsigned index, Point p, bool submit) {
    auto& s = a->mBodySph[index];
    if (s.mSph.mRadius <= 0.f) return;
    p.write(s.mSph.mCenter);
    const unsigned co = s.mObjCo.mSPrm;
    if (co & 1)
        fork60::contact::sphere(fork60::contact::Skeleton, &s, &a->mStts, &s.mSph.mCenter, s.mSph.mRadius);
    if (!submit || !(s.mObjTg.mSPrm & 1) || (s.mObjAt.mSPrm & 1)) return;
    fork60::stalfos::intact(gabi::ea(a), a->mBsPcId);
    if (index == 0 && a->mHeadState && a->mNoHitTimer == 1 && hybrid::expiredMid(a)) {
        // Remember the skull's own turn. The scene can advance while its
        // closing reader is absent. A later close cannot reuse this marker.
        const unsigned key = gabi::ea(&a->mNoHitTimer);
        wwhd_t60_latch_set(key + 5, a->mFrameCounter);
        wwhd_t60_latch_set(key + 6, a->mBsPcId);
    }
    s.mObjCo.mSPrm = co & ~1u;
    collision_register(gabi::ea(&s));
    s.mObjCo.mSPrm = co;
}
inline void headPosition(st_class* a, st_p* b, bool first) {
    if (!a->mHeadState || a->mUpperSeparate || a->mEnemyIce.mLightShrinkTimer) return;
    Point pos;
    pos.read(b->mPartPos);
    pos.write(a->eyePos);
    pos.write(a->attention_info.position);
    a->attention_info.position.y += 30.f;
    if (first) {
        if ((b->mPartState == 6 || b->mPartState == 7) && a->mReassembleWait)
            target(a, 0, pos, canPublish(a));
    } else if (a->mBodySph[0].mSph.mRadius > 0.f) {
        // cc_set registered a pointer before part_move refreshed mpMorf2.
        pos.write(a->mBodySph[0].mSph.mCenter);
    }
}

#include "d/actor/d_a_st_parts_body.h"

inline void midpoint(st_class* a, const StCollisionJoints& joints) {
    if (!fork60::stalfos::pair() || t60::tick30() || !t60::first_step() || t60::dt() != .5f) return;
    if (a->mCountdownToDeath) {
        if (a->mCountdownToDeath == 1 && earlyPhase(a, true)) {
            phase(a, true, false);
            // Keep the terminal countdown visible until the process
            // actually leaves the actor list (draw and the linked half).
            wwhd_t60_latch_set(gabi::ea(&a->mParts[15]) + 8, fork60::hit_clock::stamp() + 1);
            wwhd_t60_latch_set(gabi::ea(&a->mParts[15]) + 9, a->mBsPcId);
            fopAcM_delete(a);
        }
        return;
    }
    if (a->mDeleteRequest || a->home.pos.y - a->current.pos.y > 4000.f ||
        a->demoActorID || a->eventInfo.mCommand || a->mEnemyIce.mFreezeDuration ||
        a->mEnemyIce.mLightShrinkTimer || a->mEnemyIce.mDeathState || a->mAmbushTrigger) return;
    const bool lower = a->mActionState == ST_ACTION_LOWER_BODY;
    const bool upper = a->mActionState == ST_ACTION_UPPER_BODY ||
                       (a->mActionState == ST_ACTION_HEAD_DAMAGE && a->bodyForm == 1);
    const bool broken = a->mActionState == ST_ACTION_BREAK_WAIT;
    if (!lower && !upper && !broken && !a->mHeadState && a->mPartsAttached == 25 &&
        !a->mParts[11].mDetached) return;
    if (*at<be<u8>>(stGetGameInfoWithLinkage<u32>(), 0x5292)) return;
    const unsigned now = fork60::hit_clock::stamp();
    Pair* pair = nullptr;
    for (auto& x : pairs) {
        if (x.actor && x.step == now) {
            if (x.actor == a && x.process == a->mBsPcId) return;
        } else if (!pair) pair = &x;
    }
    if (!pair) return;
    *pair = {};
    pair->actor = a;
    pair->process = a->mBsPcId;
    pair->step = now;
    if (lower || a->mUpperSeparate) {
        const unsigned id = a->mUpperBodyEntityId;
        const unsigned address = find_actor(id);
        if (upperActor(a, address)) {
            auto* u = at<st_class>(address);
            // daSt_Execute will retire this lower half before St_move.
            if (u->mCountdownToDeath || u->mDeleteRequest) return;
        } else if (a->mUpperSeparate) return;
    }
    hybrid::Pose pose;
    if (lower || upper || broken)
        splitBody(a, *pair, joints, lower, pose);
    // Run exactly the native line tests and contact responses. Timer
    // expiry, command consumption and joint attachment remain single-owner.
    const float dt = t60_set_dt(1.f);
    sampling = pair;
    for (unsigned i = 0; i < 26; ++i) {
        auto& b = a->mParts[i];
        if (!b.mpPartModel || (a->mNunMode && (i == 3 || i == 4))) continue;
        if (!b.mDetached) {
            if (sampled && !b.mPartState) {
                pose.joint(a, i);
                const auto& mat = *stCalcMatrix().get();
                b.mPartPos.set(mat.m[0][3], mat.m[1][3], mat.m[2][3]);
                copy_model_matrix(gabi::ea(b.mpPartModel.get()), stCalcMatrix().v.get());
                if (i == 11 && a->mWeaponState == 10) {
                    const unsigned w = find_actor(a->mHeldWeaponEntityId);
                    if (mace(a, w) && (stActor(w).actor_status & 0x2000)) hand(a, w, true);
                }
                if (i == 15 && (upper || broken) && !a->mUpperSeparate) {
                    a->eyePos.copy(b.mPartPos);
                    a->attention_info.position.copy(b.mPartPos);
                    a->attention_info.position.y += 30.f;
                }
            }
            continue;
        }
        const int state = b.mPartState;
        if (state != 1 && state != 2 && (state < 5 || state > 8)) continue;
        if (i == 15 && (state == 6 || state == 7)) {
            // A pending hit owns the launch. The final descending command
            // enters return without part_posmove, but the loose skull is
            // still hittable right up to that boundary.
            if ((a->mNoHitTimer <= 1 && unread(a)) ||
                (a->mReassembleWait == 1 && a->mMode == 1 && b.mPartVelocity.y <= 0.f)) {
                headPosition(a, &b, true);
                continue;
            }
            if (!a->mReassembleWait && b.mPartVelocity.y <= 0.f && a->mMode != 0 &&
                a->mMode != 20 && a->mMode != 35) continue;
        }
        auto& l = pair->legs[i];
        l.state = state;
        l.waiting = state == 1 && b.mWaitTimer > 1;
        l.start.read(b.mPartPos);
        l.velocity.read(b.mPartVelocity);
        l.rotX = b.mPartRot.x;
        l.rotY = b.mPartRot.y;
        l.rotZ = b.mPartRot.z;
        l.pitch = b.mFlyAngleX;
        l.yaw = b.mFlyAngleY;
        l.speed = b.mFlySpeed;
        part_move(a, i);
        if (a->mCountdownToDeath) break;
    }
    sampling = nullptr;
    sampled = nullptr;
    t60_set_dt(dt);
}
} // namespace parts
