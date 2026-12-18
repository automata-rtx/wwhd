// FORK: the body, unlike the lantern, needs sustained reflected light.
// The actor and collision server may be in different translation units.
#pragma once
#include "d/fork_beam.h"
#include "d/fork_hit_clock.h"
#include "d/d_bg_s.h"

namespace fork60::jalhalla {
constexpr unsigned body = 0x9e4; // bpw_class::mBodyCoSph
// Only stamped process IDs cross units. The scene may report both a read-only
// beam and a native hit in one Move, or multiple mirrors on one body.
constexpr unsigned sample=0x45, previousTurn=0x47, lit=0x49, pendingRay=0x4b;
constexpr unsigned remainder=0x51, readTurn=0x55, last=0x59;
// Move writes the raw scene stamp and a single pending observation.
// Only the consuming actor needs the pause-adjusted hit clock.
inline void illuminate(unsigned shape,unsigned id) {
    beam::mark(shape+lit,id);
    wwhd_t60_latch_set(shape+pendingRay,id);
}
inline void mark(unsigned key,unsigned id) {
    wwhd_t60_latch_set(key,hit_clock::stamp());
    wwhd_t60_latch_set(key+1,id);
}
inline bool stamped(unsigned key,unsigned id,unsigned age) {
    return wwhd_t60_latch_pending(key,hit_clock::stamp()-age) &&
           wwhd_t60_latch_pending(key+1,id);
}

template<class Boss> inline bool eligible(Boss* p) {
    return p->mType==0 && p->mAlpha>0 && !p->mIsLightFrozen &&
           p->mBodyAction>=0 && p->mBodyAction<=3 &&
           (p->mBodyCoSph.mObjTg.mSPrm&1);
}

// Consume the preceding Move on either physical turn. A full original
// alpha unit takes two consecutive illuminated turns. A dark turn
// invalidates both the fractional credit and the visible buildup.
template<class Boss> inline bool exposure(Boss* p) {
    const unsigned id=p->actor.mBsPcId, shape=gabi::ea(&p->mBodyCoSph);
    if (stamped(shape+readTurn,id,0)) return false;
    // A mismatching latch query retires the key. Keep the duplicate
    // guard independent from the continuity check across hit stop.
    const bool light=beam::stamped(shape+lit,id,1) ||
        (stamped(shape+previousTurn,id,1) && wwhd_t60_latch_pending(shape+pendingRay,id));
    wwhd_t60_latch_set(shape+pendingRay,~id);
    mark(shape+previousTurn,id);
    mark(shape+readTurn,id);
    const bool charging=p->mBodyAction==3 &&
        (p->mActionState==0x50 || p->mActionState==0x51);
    if (p->mIsLightFrozen || (p->mBodyAction==3 && !charging) ||
        (charging && p->mHitType==0xb)) return false;
    if (!eligible(p) || !light) {
        if (charging) {
            if (p->mAlpha>0) p->mAlpha=200;
            p->mHitType=0;
        }
        return false;
    }
    if (!charging) {
        p->mBodyAction=3;
        p->mActionState=0x50;
        p->mAlpha=200;
    }
    if (!stamped(shape+last,id,1)) p->mAlpha=200;
    mark(shape+last,id);
    p->mHitType=10;
    if (charging && stamped(shape+remainder,id,1)) ++p->mAlpha;
    else mark(shape+remainder,id);
    return true;
}
// At close, posMove has chosen the actual displacement. Only subdivide
// free flight, never infer it across carry, a push or a capped fall.
template<class Boss, class Query, class Finish>
inline void flight(Boss* p, float limit, Query query, Finish finish) {
    auto& a=p->actor;
    auto& bg=p->mAcch;
    const bool thrown=p->mActionState==0x55 && p->mIsThrown;
    if (!beam::split() || !t60::tick30() || p->mType || p->mBodyAction!=3 ||
        (!thrown && p->mActionState!=0x5b && p->mActionState!=101) ||
        (a.actor_status&0x2000) || a.speed.y<=-100.f || a.current.pos.z>limit ||
        bg.m_tbl_size!=1 || (bg.m_flags & (1 | dBgS_Acch::GROUND_HIT |
        dBgS_Acch::WALL_NONE | dBgS_Acch::WALL_HIT | dBgS_Acch::SEA_CHECK |
        dBgS_Acch::WATER_IN | dBgS_Acch::ROOF_HIT)) || p->mAcchCir.ChkWallHit())
        return finish();
    const auto old=a.old.pos.get(), end=a.current.pos.get(), v=a.speed.get();
    if (old.x+v.x!=end.x || old.y+v.y!=end.y || old.z+v.z!=end.z)
        return finish();

    // CrrPos runs its native line and circle tests on scratch storage.
    // No ground/ride, water or roof callbacks. RwgWallCorrect subtracts
    // pm_speed.y from the circle height, so supply the HALF displacement.
    gabi::Local<dBgS_Acch> check;
    gabi::Local<dBgS_AcchCir> circle;
    gabi::Local<cXyz> from, mid, delta;
    std::memcpy(check.get(),&bg,sizeof(dBgS_Acch));
    std::memcpy(circle.get(),&p->mAcchCir,sizeof(dBgS_AcchCir));
    circle->m_wall_h=p->mWallHalfHeight;
    circle->m_wall_r=p->mWallRadius;
    check->m_flags |= dBgS_Acch::GRND_NONE | dBgS_Acch::ROOF_NONE | dBgS_Acch::WATER_NONE;
    check->pm_out_poly_info=0;
    check->pm_angle=0;
    check->pm_shape_angle=0;
    check->pm_acch_cir=circle.get();
    check->pm_old_pos=from.get();
    check->pm_pos=mid.get();
    check->pm_speed=delta.get();
    // Velocity-first integration gives y(t)=y0+v0*t+g*t*(t+1)/2.
    delta->set(.5f*v.x,.5f*v.y-.125f*a.gravity,.5f*v.z);
    from->set(old.x,old.y-p->mBgOffsetY,old.z);
    const float x=old.x+delta->x, z=old.z+delta->z;
    mid->set(x,(old.y+delta->y)-p->mBgOffsetY,z);
    query(check.get());
    // dBgS::Regist gives actor-owned geometry a process ID. Its pose
    // at close does not prove an intervening contact.
    if (!circle->ChkWallHit() || !check->ChkWallHit() || circle->mActorId!=0xffffffffu ||
        (check->m_flags & dBgS_Acch::LINE_CHECK_HIT) || mid->z>limit)
        return finish();

    // Carry the correction through the remaining travel once. Preserve
    // the first triangle for action_damage even if the end clears it.
    a.current.pos.x=end.x+(mid->x-x);
    a.current.pos.z=end.z+(mid->z-z);
    finish();
    if (thrown) {
        auto& result=p->mAcchCir;
        result.mPolyIndex=circle->mPolyIndex;
        result.mBgIndex=circle->mBgIndex;
        result.mpBgW=circle->mpBgW;
        result.mActorId=circle->mActorId;
        result.m_wall_angle_y=circle->m_wall_angle_y;
        result.m_flags |= dBgS_AcchCir::WALL_HIT;
        bg.m_flags |= dBgS_Acch::WALL_HIT;
    }
}
} // namespace fork60::jalhalla
