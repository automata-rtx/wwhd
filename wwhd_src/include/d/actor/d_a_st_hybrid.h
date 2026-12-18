// FORK: physical motion, terrain and intact combat. Preserve one action,
// joint animation, damage reader and part command per design interval.
#pragma once
#include "d/actor/d_a_st_contact.h"
#include "d/fork_contact.h"
#include "d/fork_hit_clock.h"

namespace Stalfos::parts { inline bool mace(st_class*, unsigned); }

namespace Stalfos::hybrid {
using namespace StalfosHD;

struct Point {
    float x, y, z;
    void read(const cXyz& v) { x = v.x; y = v.y; z = v.z; }
    void write(cXyz& v) const { v.x = x; v.y = y; v.z = z; }
};

struct Motion {
    st_class* actor;
    unsigned process, step;
    Point start, intended, middle;
    float forward, midForward, vy, midVy;
    short yaw;
    bool grounded, landed, redirected;
    bool swung;
    Point weaponOrigin;
    bool wall, sweep;
    Point tip;
};
inline Motion moves[64];
#include "d/actor/d_a_st_pose.h"

inline Motion* closing(st_class* a) {
    if (!fork60::stalfos::pair() || !t60::tick30() || t60::first_step()) return nullptr;
    const unsigned now = fork60::hit_clock::stamp();
    for (auto& m : moves)
        if (m.actor == a && m.process == a->mBsPcId && m.step + 1 == now)
            return &m;
    return nullptr;
}

inline bool ordinary(st_class* a) {
    // Recall 2 persists so a mace relinquished by Link can still return.
    // sita_move also retains the deleted upper actor's ID after the join.
    // Check the live separation and attachment state, not these two tokens.
    if (a->mCountdownToDeath || a->mDeleteRequest || a->home.pos.y - a->current.pos.y > 4000.f ||
        a->demoActorID || a->eventInfo.mCommand || a->mEnemyIce.mFreezeDuration ||
        a->mEnemyIce.mLightShrinkTimer || a->mEnemyIce.mDeathState ||
        a->mUpperSeparate || a->bodyForm || a->mHeadState ||
        a->mAmbushTrigger || a->mKnockbackSpeed != 0.f || a->mMoveAngleOffset ||
        a->mPartsAttached != 25 || (a->mPartCommand && a->mPartCommand != 2)) return false;
    return (a->mActionState == ST_ACTION_PATROL && (a->mMode == 0 || a->mMode == 1)) ||
           (a->mActionState == ST_ACTION_FIGHT && a->mMode == 0) ||
           a->mActionState == ST_ACTION_FIGHT_UNARMED;
}

inline bool walking(const HIO_c& h, int frame) {
    return (frame >= h.mStepStartFrame1 && frame <= h.mStepEndFrame1) ||
           (frame >= h.mStepStartFrame2 && frame <= h.mStepEndFrame2);
}

// Only read commands determined before the action's random choices.
// fight's sway uses the counter that daSt_Execute will increment once.
struct Command {
    float target, limit;
    short turn, offset;
};
inline Command command(st_class* a, const HIO_c& h) {
    Command c{0.f, a->mSpeedStep, a->mTurnStep, 0};
    if (a->mActionState == ST_ACTION_PATROL) {
        c.limit = 5.f;
        if (!a->mMode && walking(h, gabi::ftoi(stMorf(gabi::ea((void*)a->mpMorf)).mFrame))) {
            c.target = h.mPatrolSpeed;
            c.turn = 0x800;
        }
    } else if (a->mActionState == ST_ACTION_FIGHT) {
        c.turn = 0x200;
        const int b = a->mFightBehavior;
        const bool retreat = b == 3 || b == 8;
        if (retreat || b == 0xd || b == 0x12 || b == 0x16 || b == 0x1b) {
            c.target = REG8_F(3) + (retreat ? -2.f : 10.f);
            c.offset = (short)gabi::ftoi((REG0_F(13) + 10000.f) *
                         angle_sine(((u32)a->mFrameCounter + 1) * (REG0_S(8) + 500)));
        }
    }
    return c;
}

// Damage and the blade server use the same active midpoint.
inline bool published(st_class* a) {
    return !t60::first_step() && fork60::stalfos::registered(gabi::ea(a), a->mBsPcId);
}

// Count only actual decrements. Hit stop, event holds and ice can skip
// executes while the global step counter keeps advancing. Check the
// expected guest value too, so action-owned protection cannot inherit it.
inline void protect(st_class* a) {
    if (!fork60::stalfos::pair() || !t60::tick30()) return;
    const unsigned key = gabi::ea(&a->mNoHitTimer);
    wwhd_t60_latch_set(key, a->mNoHitTimer);
    wwhd_t60_latch_set(key + 1, a->mBsPcId);
    wwhd_t60_latch_set(key + 2, published(a));
}
inline bool reopens(st_class* a) {
    const unsigned key = gabi::ea(&a->mNoHitTimer);
    return wwhd_t60_latch_pending(key, a->mNoHitTimer) &&
           wwhd_t60_latch_pending(key + 1, a->mBsPcId);
}
inline void countdown(st_class* a) {
    const bool tracked = fork60::stalfos::pair() && t60::tick30() && reopens(a);
    --a->mNoHitTimer;
    if (tracked) wwhd_t60_latch_set(gabi::ea(&a->mNoHitTimer), a->mNoHitTimer);
}
inline bool expiredMid(st_class* a) {
    return reopens(a) && wwhd_t60_latch_pending(gabi::ea(&a->mNoHitTimer) + 2, 1);
}
inline bool mayRead(st_class* a) {
    if (a->mNoHitTimer) return false;
    // If the midpoint was skipped, a protected closing hit can still
    // be present. Only a new registration could have replaced it.
    if (!fork60::stalfos::pair() || !t60::tick30() || !expiredMid(a)) return true;
    return published(a);
}

// ChkTgHit validates the live source first. Only borrow the saved cut
// fields during the synchronous attack classifier. Its other consumers
// must continue to see the player's current procedure and attack.
inline const fork60::stalfos::Hit* received(st_class* a, unsigned sphere, unsigned object) {
    if (!fork60::stalfos::pair() || !object) return nullptr;
    auto* h = fork60::stalfos::slot(sphere, false);
    if (!h || h->at != object || h->process != a->mBsPcId) return nullptr;
    auto* s = at<dCcD_GObjInf>(object)->mStts.get();
    return s && s->m_apid == h->id && gabi::ea(s->mp_actor.get()) == h->source &&
           stActor(h->source).mBsPcId == h->id ? h : nullptr;
}
// The loose head uses cc_at_check, which also reads Link's cut *after*
// at_power_check to apply the strong spin bonus. Cover that whole call.
inline void classify(AttackInfo& info, unsigned player, const fork60::stalfos::Hit* h,
                     st_class* head = nullptr) {
    const auto check = [&] {
        if (head) cc_at_check(head, &info);
        else at_power_check(&info);
    };
    if (!h || h->source != player) return check();
    auto& p = stPlayer(player);
    const u8 cut = p.mCutType, count = p.mCutCount, strong = p.mStrongJumpCut;
    p.mCutType = h->cut;
    p.mCutCount = h->count;
    p.mStrongJumpCut = h->strong;
    check();
    p.mCutType = cut;
    p.mCutCount = count;
    p.mStrongJumpCut = strong;
}

// A second Move clears unread hits. Leave the whole set alone then,
// except at a midpoint expiry where all older hits were protected.
// t60effcnt::counts already protects hit marks on this step.
// Co is owned by the closing registration.
inline void targets(st_class* a, const Pose& pose, const StCollisionJoints& joints) {
    const bool unarmed = a->mActionState == ST_ACTION_FIGHT_UNARMED;
    const int mode = a->mMode;
    if (a->mTgMode || (unarmed && (mode <= 2 || (mode >= 50 && mode <= 53)))) return;
    bool submit = !a->mNoHitTimer || (a->mNoHitTimer == 1 && reopens(a));
    const bool discard = a->mNoHitTimer == 1 && expiredMid(a);
    for (auto& s : a->mBodySph)
        if ((!discard && (s.mObjTg.mRPrm & 1)) || !(s.mObjTg.mSPrm & 1) ||
            s.mSph.mRadius <= 0.f || (s.mObjAt.mSPrm & 1)) submit = false;
    if (submit) fork60::stalfos::intact(gabi::ea(a), a->mBsPcId);
    for (unsigned i = 0; i < 7; ++i) {
        auto& s = a->mBodySph[i];
        auto& p = s.mSph.mCenter;
        pose.joint(a, joints.values[i]);
        const auto& mat = *stCalcMatrix().get();
        p.set(mat.m[0][3], mat.m[1][3], mat.m[2][3]);
        if (!i) a->eyePos.copy(p); // ChkShieldFrontRange reads the attacker's eye.
        const unsigned co = s.mObjCo.mSPrm;
        if (co & 1)
            fork60::contact::sphere(fork60::contact::Skeleton, &s, &a->mStts, &p, s.mSph.mRadius);
        if (!submit) continue;
        s.mObjCo.mSPrm = co & ~1u;
        collision_register(gabi::ea(&s));
        s.mObjCo.mSPrm = co;
    }
}

// fight() chooses the window before changing behavior. Preview the
// spin chase without advancing the action, animation, RNG or frame parity.
inline short rotation(st_class* a, float& spin) {
    if (a->mActionState != ST_ACTION_FIGHT) return 0;
    const int b = a->mFightBehavior;
    const bool right = b == 12 || b == 13 || b == 21 || b == 22;
    const bool left = b == 17 || b == 18 || b == 26 || b == 27;
    gabi::Local<VectorLocal> scratch;
    auto& center = scratch->value;
    center.x = a->mSpinSpeed;
    const float dt = t60_set_dt(1.f);
    cLib_addCalc2(&center.x, right ? 1.f : left ? -1.f : 0.f, 1.f, right || left ? .1f : .02f);
    t60_set_dt(dt);
    spin = .5f * (float(a->mSpinSpeed) + float(center.x));
    const float scale = REG0_F(11) + 5000.f;
    const int from = gabi::ftoi(scale * a->mSpinSpeed);
    const int to = gabi::ftoi(scale * center.x);
    return gabi::ftoi(.5f * from + .375f * (to-from));
}

inline bool wallCross(st_class* a, cXyz* from, cXyz* to) {
    gabi::Local<LineCheckLocal> line;
    initialize_line(line);
    const bool hit = line_cross(line, from, to, a);
    finish_line(line);
    return hit;
}

// A live spin uses the two intervals of the newly calculated BUKI path.
// Only the closing action may choose the random patrol wait.
inline void finishSweep(st_class* a, const Motion& m) {
    if (a->mAtMode != 2 || a->mActionState != ST_ACTION_FIGHT) return;
    bool hit = m.wall;
    if (!hit && std::fabs(float(a->mSpinSpeed)) > .9f &&
        std::fabs(float(a->speedF)) > std::fabs(float(a->mTargetSpeed)) * .9f) {
        gabi::Local<VectorLocal> from, to;
        m.tip.write(from->value);
        joint_matrix(a, ST_JNT_BUKI_e);
        const auto& b = *stCalcMatrix().get();
        const float d = REG0_F(10) + 80.f;
        to->value.set(b.m[0][3]+b.m[0][0]*d, b.m[1][3]+b.m[1][0]*d, b.m[2][3]+b.m[2][0]*d);
        hit = wallCross(a, &from->value, &to->value);
    }
    if (hit) {
        a->mAtMode = 0;
        a->mActionState = ST_ACTION_PATROL;
        wait_set(a);
        a->mMode = 1;
        a->mTimers[1] = gabi::ftoi(random_positive(40.f));
    }
}

// cc_set reads the endpoint BEFORE nun_control advances it. Keep the
// corresponding halfway sample from the same chain interval. The windup
// (mode 3) starts this history but has no active attack of its own.
struct Chain {
    st_class* actor;
    unsigned id, frame;
    Point half;
};
inline Chain chains[64]{};
inline void retire(st_class* a) {
    for (auto& c : chains) if (c.actor == a) c.actor = nullptr;
    for (auto& h : fork60::stalfos::wwhd_fork_st_hits)
        if (fork60::stalfos::bone(h.target - gabi::ea(a))) h.target = 0;
}
inline void nunchaku(st_class* a, Motion& m, const Pose& pose) {
    if (a->mActionState != ST_ACTION_FIGHT_UNARMED ||
        (a->mMode != 3 && a->mMode != 4) || !a->mNunMode) return;
    Chain* slot = nullptr;
    for (auto& c : chains) {
        if (c.actor == a) { slot = &c; break; }
        if (!c.actor && !slot) slot = &c;
    }
    if (!slot) return;
    auto& s = a->mWeaponSph;
    if (a->mMode == 4 && a->mNunMode == 3 && !a->mTgMode && s.mStts &&
        slot->actor == a && slot->id == a->mBsPcId && slot->frame + 1 == a->mFrameCounter) {
        gabi::Local<VectorLocal> pos;
        slot->half.write(pos->value);
        m.weaponOrigin.read(s.mSph.mCenter);
        m.swung = true;
        s.mSph.mRadius = 30.f;
        if (a->mAtStarted) {
            dCcD_Sph_MoveCAt(&s, &pos->value);
            s.mGObjAt.mVec.x *= 2.f;
            s.mGObjAt.mVec.y *= 2.f;
            s.mGObjAt.mVec.z *= 2.f;
        } else dCcD_Sph_StartCAt(&s, &pos->value);
        s.mObjAt.mSPrm |= 1;
        fork60::stalfos::weapon(gabi::ea(&s));
        collision_register(gabi::ea(&s));
    }
    // Same BUKI attachment (0x210 / 0x30) as nun_control. Mode 3 has no
    // idle twirl bias. Integrate the free velocity-first leg at t=.5
    // (gravity -20), then constrain it to the native chain length.
    pose.joint(a, ST_JNT_BUKI_e);
    MtxTrans(1, REG8_F(5)+10.f, float(REG8_F(6)), float(REG8_F(7)));
    mDoMtx_YrotM(stCalcMatrix().get(), short(REG0_S(5)));
    mDoMtx_ZrotM(stCalcMatrix().get(), short(REG0_S(6)));
    const float scale = a->mEnemyIce.mScaleXZ;
    MtxScale(1, scale, float(a->mEnemyIce.mScaleY), scale);
    MtxTrans(1, REG8_F(8)+60.f, float(REG8_F(9)), float(REG8_F(10)));
    mDoMtx_YrotM(stCalcMatrix().get(), short(REG8_S(7)));
    mDoMtx_ZrotM(stCalcMatrix().get(), short(REG8_S(8)));
    gabi::Local<VectorLocal> offset, pivot;
    offset->value.set(REG0_F(10), REG0_F(11), REG0_F(12));
    MtxPosition(&offset->value, &pivot->value);
    const auto& p = a->mNun.mPos[2];
    const auto& v = a->mNun.mSpeed[2];
    const auto& h = pivot->value;
    float x = (p.x-h.x) + .5f*v.x, y = (p.y-h.y) + .5f*v.y - 7.5f, z = (p.z-h.z) + .5f*v.z;
    const float length = std::sqrt(x*x+y*y+z*z);
    if (!(length > 0.f)) { slot->actor = nullptr; return; }
    const float k = (30.f + REG6_F(4)) / length;
    *slot = {a, a->mBsPcId, a->mFrameCounter, {h.x+k*x, h.y+k*y, h.z+k*z}};
}

inline void weapon(st_class* a, Motion& m, const Pose& pose, float spin, float goal) {
    if (a->mActionState != ST_ACTION_FIGHT || a->mWeaponState != 10 ||
        a->mNunMode || a->mTgMode || !a->mWeaponSph.mStts) return;
    const int b = a->mFightBehavior;
    const bool rotating = b == 26 || std::fabs(spin) > .5f;
    if (!rotating && b != 2 && b != 7 && b != 100) return;
    if (a->mParts[11].mDetached || !parts::mace(a, find_actor(a->mHeldWeaponEntityId))) return;
    const bool odd = ((unsigned(a->mFrameCounter) + 1) & 1) != 0;
    gabi::Local<VectorLocal> scratch, start, tip;
    auto& center = scratch->value;
    const float offset = REG0_F(10) + (odd ? 80.f : 30.f);
    joint_matrix(a, ST_JNT_BUKI_e);
    const auto& mat = *stCalcMatrix().get();
    const float x = mat.m[0][3] + mat.m[0][0]*offset;
    const float y = mat.m[1][3] + mat.m[1][0]*offset;
    const float z = mat.m[2][3] + mat.m[2][0]*offset;
    const float reach = REG0_F(10) + 80.f;
    auto point = [&](cXyz& p, float d) {
        p.set(mat.m[0][3] + mat.m[0][0]*d, mat.m[1][3] + mat.m[1][0]*d,
              mat.m[2][3] + mat.m[2][0]*d);
    };
    point(start->value, reach);
    pose.joint(a, ST_JNT_BUKI_e);
    point(center, offset);
    point(tip->value, reach);
    m.tip.read(tip->value);
    m.sweep = true;
    if (std::fabs(spin) > .9f && std::fabs(m.midForward) > .9f * std::fabs(goal) &&
        wallCross(a, &start->value, &tip->value)) {
        m.wall = true;
        return;
    }
    auto& s = a->mWeaponSph;
    m.weaponOrigin.read(s.mSph.mCenter);
    m.swung = true;
    s.mSph.mRadius = (rotating ? std::fabs(spin)*1.5f : 1.f) * (odd ? 70.f : 50.f);
    const u8 old = s.mGObjAt.mSpl;
    s.mGObjAt.mSpl = std::fabs(spin) > .5f ? 7 : 6;
    fork60::stalfos::stage(gabi::ea(&s), old);
    if (a->mAtStarted) {
        dCcD_Sph_MoveCAt(&s, &center);
        // MoveCAt includes the alternating local offset once. Scale
        // only the physical half-step to the original impulse units.
        s.mGObjAt.mVec.x += center.x - x;
        s.mGObjAt.mVec.y += center.y - y;
        s.mGObjAt.mVec.z += center.z - z;
    } else {
        dCcD_Sph_StartCAt(&s, &center);
    }
    s.mObjAt.mSPrm |= 1;
    fork60::stalfos::weapon(gabi::ea(&s));
    collision_register(gabi::ea(&s));
}

inline void midpoint(st_class* a, const HIO_c& h, const StCollisionJoints& joints) {
    if (!fork60::stalfos::pair() || !t60::first_step() || t60::tick30() ||
        t60::dt() != .5f || !ordinary(a)) return;
    // HD starts this body at zero and falls in steps of five. An external
    // off-grid launch crossing the cap needs its own clamped path.
    if (a->speed.y < -45.f && a->speed.y != -50.f) return;
    const unsigned play = stGetGameInfoWithLinkage<u32>();
    if (*at<be<u8>>(play, 0x5292)) return;
    auto* bg = at<StGameInfoView>(play)->mBgS;
    auto* poly = static_cast<cBgS_PolyInfo*>(&a->mAcch.m_gnd);
    if (poly->mpBgW && (!gabi::call<BOOL>(0x02008254, bg, poly) ||
                        gabi::call<BOOL>(0x024EEABC, bg, poly))) return;
    if (!poly->mpBgW && (a->mAcch.m_flags & 0x20)) return;

    const unsigned now = fork60::hit_clock::stamp();
    Motion* slot = nullptr;
    for (auto& x : moves) {
        if (!x.actor || x.step != now) {
            if (!slot) slot = &x;
        } else if (x.actor == a && x.process == a->mBsPcId) return;
    }
    if (!slot) return;
    auto& m = *slot;
    m = {};
    m.actor = a;
    m.process = a->mBsPcId;
    m.step = now;
    m.start.read(a->current.pos);
    m.forward = a->speedF;
    m.vy = a->speed.y;
    m.yaw = a->current.angle.y;
    m.redirected = false;
    m.swung = false;
    m.grounded = (a->mAcch.m_flags & 0x20) != 0;
    const Command c = command(a, h);
    const float dt = t60_set_dt(1.f);
    if (m.grounded && c.turn) {
        const auto& goal = a->mActionState == ST_ACTION_FIGHT ||
                           (a->mActionState == ST_ACTION_PATROL && !a->mMode)
                         ? stActor(player_pointer()).current.pos : a->mPlayerPos;
        const short angle = cM_atan2s<s16>(goal.x - m.start.x, goal.z - m.start.z);
        cLib_addCalcAngleS2(&a->current.angle.y, angle, 2, c.turn);
    }
    cLib_addCalc2(&a->speedF, c.target, 1.f, c.limit);
    t60_set_dt(dt);
    const float dv = (float)a->speedF - m.forward;
    m.midForward = m.forward + .5f * dv;
    a->speedF = m.midForward;
    const short endYaw = a->current.angle.y + c.offset;
    mDoMtx_YrotS(stCalcMatrix().get(), endYaw);
    a->current.angle.y = m.yaw; // the action still owns the turn and its sound angles
    const auto& mat = *stCalcMatrix().get();
    a->speed.x = mat.m[0][2] * m.midForward;
    a->speed.z = mat.m[2][2] * m.midForward;
    // Move before acceleration: t*v + t*(t-1)*dv/2. Clamp the stored
    // fall speed. A supported zero-speed root cannot rise off the floor.
    const float travel = .5f * m.forward - .125f * dv;
    a->speed.y = m.vy < -47.5f ? -50.f : m.vy - 2.5f;
    m.intended.x = m.start.x + mat.m[0][2] * travel;
    m.intended.z = m.start.z + mat.m[2][2] * travel;
    m.intended.y = m.start.y + (m.grounded && !m.vy ? 0.f :
                                .5f * m.vy + (m.vy <= -50.f ? 0.f : .625f));
    m.intended.write(a->current.pos);
    dBgS_Acch_CrrPos(&a->mAcch, bg);
    m.middle.read(a->current.pos);
    m.midVy = a->speed.y;
    m.landed = (a->mAcch.m_flags & 0x20) != 0;
    float spin = 0.f;
    Pose pose;
    const short angle = rotation(a, spin);
    pose.sample(a, m, endYaw, angle);
    targets(a, pose, joints);
    weapon(a, m, pose, spin, c.target);
    nunchaku(a, m, pose);
}

// Keep a correction or external displacement. In free motion round the
// original sum once, including at large map coordinates.
inline float finish(float start, float intended, float now, float velocity) {
    if (now == intended) return start + velocity;
    return now + (velocity - (intended - start));
}

inline void complete(st_class* a, Motion& m) {
    auto& p = a->current.pos;
    if (m.redirected) {
        p.x += .5f * a->speed.x;
        p.z += .5f * a->speed.z;
    } else {
        p.x = finish(m.start.x, m.intended.x, p.x, a->speed.x);
        p.z = finish(m.start.z, m.intended.z, p.z, a->speed.z);
    }
    const bool impulse = a->speed.y != m.midVy;
    if (impulse) {
        const float vy = a->speed.y;
        p.y = (float)p.y + (.5f * vy + (vy <= -50.f ? 0.f : .625f));
        a->speed.y = vy < -47.5f ? -50.f : vy - 2.5f;
    } else if (!m.landed) {
        p.y = finish(m.start.y, m.intended.y, p.y, m.vy);
        a->speed.y = m.vy < -45.f ? -50.f : m.vy - 5.f;
    }
    m.actor = nullptr;
    const float dt = t60_set_dt(.5f);
    dBgS_Acch_CrrPos(&a->mAcch, at<StGameInfoView>(stGetGameInfoWithLinkage<u32>())->mBgS);
    t60_set_dt(dt);
    // GroundCheck uses strict penetration. A second check exactly on
    // the same support must not lose the landing or skip the next turn.
    if (m.landed && !impulse && p.y == a->mAcch.m_ground_h && p.y == m.middle.y &&
        !(a->mAcch.m_flags & 0x20))
        a->mAcch.m_flags = (a->mAcch.m_flags & ~dBgS_Acch::GROUND_AWAY) |
                           dBgS_Acch::GROUND_HIT | dBgS_Acch::GROUND_FIND;
}
} // namespace Stalfos::hybrid
