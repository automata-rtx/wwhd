/**
 * d_a_bdk_eff.cpp (WWHD)
 * Boss - Helmaroc King (battle): my_effect_move (the feather and rock effects; eff_hane_move and
 * eff_Grock_move are inlined into it).
 *
 * Ported from the GameCube decompilation
 * (zeldaret/tww src/d/actor/d_a_bdk.cpp) to the WWHD layout and code, verified against
 * cking.rpx. "HD:" marks where WWHD's code differs from the GameCube source.
 */
#include "d/actor/d_a_bdk_eff.h"
#include "d/actor/d_a_tower_hybrid.h"

using gabi::fadds_ppc;
using gabi::fsubs_ppc;

/* inline dBgS_GndChk / dBgS_LinChk on the stack (this TU's vtables) */
static const dBgS_GndChk_vt bdk_gnd_vt = {0x10007E98, 0x10007EA8, 0x10007EC8, 0x10007EB8};
static const dBgS_LinChk_vt bdk_lin_vt = {0x10007F08, 0x10007F18, 0x10007F38, 0x10007F28};
struct FeatherKick : fork60::tower::Sample {
    fork60::tower::Cooldown cooldown;
    s16 yaw,frame,life;
    bool launch;
};
static FeatherKick featherKicks[40]{};

static void featherImpulse(bdk_eff_s* e,const FeatherKick& kick,bool decide) {
    if (kick.launch) {
        e->mAngle.y=(s16)(kick.yaw+(decide ? (s16)gabi::ftoi(cM_rndFX(4000.f)) : 0));
        e->mSpeedF=((decide?cM_rndF(5.f):0.f)+10.f)+REG0_F(8);
        e->mSpeedY=((decide?cM_rndF(5.f):0.f)+10.f)+REG0_F(9);
    }
    if (decide) {
        e->mSpin.z=(s16)gabi::ftoi(cM_rndFX(REG0_F(10)+1500.f));
        e->mSpin.x=(s16)gabi::ftoi(cM_rndFX(REG0_F(16)+1500.f));
        e->mBlowTimer=(s8)gabi::ftoi(cM_rndF(30.f)+30.f);
    } else {
        // The minimum native cooldown starts now, including spin-only hits.
        e->mBlowTimer=30;
    }
}

static void featherContact(bdk_class* a,bdk_eff_s* e,bool first) {
    if (!e->mSph.ChkTgHit() || e->mBlowTimer) return;
    auto* obj=static_cast<dCcD_GObjInf*>(e->mSph.GetTgHitObj());
    dCcD_Stts* stts=obj ? obj->mStts : nullptr;
    auto* source=stts ? stts->mp_actor.get() : nullptr;
    if (source) {
        auto& kick=featherKicks[e-a->mEff];
        kick.launch=e->mSpeedF<5.f;
        if (kick.launch) {
            gabi::Local<cXyz> d;
            cXyz_mi(&e->mPos,d,&source->current.pos);
            kick.yaw=cM_atan2s(d->x,d->z);
        }
        if (first) {
            kick.mark(a);
            kick.frame=e->mFrameCounter;
            kick.life=e->mLifeTimer;
        }
        featherImpulse(e,kick,!first);
    }
    if (fork60::boss::paired()) e->mSph.ClrTgHit();
}
static bool featherDecision(bdk_class* a,bdk_eff_s* e) {
    auto& kick=featherKicks[e-a->mEff];
    if (!fork60::boss::paired() || !t60::tick30() || !kick.follows(a)) return false;
    kick.address=0;
    if (e->mBlowTimer!=30 || e->mFrameCounter!=(s16)(kick.frame+1) || e->mLifeTimer!=kick.life)
        return false;
    featherImpulse(e,kick,true);
    kick.cooldown.start(a,e->mBlowTimer);
    return true;
}

/* eff_hane_move (inlined). HD: the ground height is GroundCross + 10 (GameCube 20), capped at 9820 */
static inline void eff_hane_move(bdk_class* i_this, bdk_eff_s* i_eff, gabi::Local<cXyz>& vec1, gabi::Local<cXyz>& vec2,
                                 gabi::Local<cXyz>& tmp, gabi::Local<dBgS_GndChk>& gndChk,
                                 gabi::Local<dBgS_LinChk>& linChk) {
    fopAc_ac_c* actor = i_this;
    f32 pivotTarget = -130.0f;
    f32 pivotStep = 2.0f;
    f32 flutterTarget;
    f32 flutterStep;

    dBgS_GndChk_ct(gndChk.get(), bdk_gnd_vt, false);
    dBgS_LinChk_ct(linChk.get(), bdk_lin_vt, false);

    const bool first=fork60::boss::middle();
    auto& sample=fork60::tower::featherSteps[i_eff-i_this->mEff];
    const bool split=first || (fork60::boss::paired() && sample.follows(i_this));
    if (first) sample.mark(i_this);
    const float gravity=-fadds_ppc(REG8_F(14),0.1f);
    const float terminal=fadds_ppc(REG8_F(15),-5.f);
    const bool kicked=featherDecision(i_this,i_eff);
    auto& cooldown=featherKicks[i_eff-i_this->mEff].cooldown;
    if (!kicked && !cooldown.tick(i_this,i_eff->mBlowTimer,first) &&
        !first && i_eff->mBlowTimer!=0) {
        i_eff->mBlowTimer = i_eff->mBlowTimer - 1;
    }
    cMtx_YrotS(calc_mtx(), i_eff->mAngle.y);
    vec1->x = 0.0f;
    vec1->y = 0.0f;
    bdkEffect_copyFloat(vec1->z, i_eff->mSpeedF);
    MtxPosition(vec1, vec2);
    bdkEffect_copyFloat(vec2->y, i_eff->mSpeedY);
    if (split) {
        vec2->x*=.5f; vec2->z*=.5f;
        vec2->y=fork60::tower::travel(i_eff->mSpeedY,
            i_eff->mSpeedY<=terminal ? 0.f : gravity,.5f);
    }
    bdkEffect_copyVector(&i_eff->mPosOld, &i_eff->mPos);
    PSVECAdd(&i_eff->mPos, vec2, &i_eff->mPos);
    cXyz_mi(&i_eff->mPos, tmp, &i_eff->mPosOld);
    bdkEffect_copyVector(vec1.get(), tmp.get());
    if (std_sqrtf(PSVECSquareMag(vec1)) > 0.0f) {
        cMtx_YrotS(calc_mtx(), cM_atan2s(vec1->x, vec1->z));
        vec1->x = 0.0f;
        vec1->y = 30.0f;
        vec1->z = 20.0f;
        MtxPosition(vec1, vec2);
        bdkEffect_copyFloat(vec1->x, i_eff->mPos.x);
        f32 y = i_eff->mPos.y;
        bdkEffect_copyFloat(vec1->y, i_eff->mPos.y);
        bdkEffect_copyFloat(vec1->z, i_eff->mPos.z);
        vec1->y = fadds_ppc(y, 30.0f);
        PSVECAdd(vec2, &i_eff->mPos, vec2);
        linChk->Set(vec1.get(), vec2.get(), actor);
        if (dComIfG_Bgsp()->LineCross(linChk.get())) {
            bdkEffect_copyFloat(i_eff->mPos.x, i_eff->mPosOld.x);
            bdkEffect_copyFloat(i_eff->mPos.z, i_eff->mPosOld.z);
            i_eff->mSpeedF = 0.0f;
        }
    }

    {
        f32 y = i_eff->mPos.y;
        bdkEffect_copyFloat(vec1->x, i_eff->mPos.x);
        bdkEffect_copyFloat(vec1->y, i_eff->mPos.y);
        bdkEffect_copyFloat(vec1->z, i_eff->mPos.z);
        f32 y2 = fadds_ppc(y, 200.0f);
        bdkEffect_copyFloat(gndChk->m_pos.x, i_eff->mPos.x);
        gndChk->m_pos.y = y2;
        bdkEffect_copyFloat(gndChk->m_pos.z, i_eff->mPos.z);
        vec1->y = y2;
    }
    f32 height = fadds_ppc(dComIfG_Bgsp()->GroundCross(gndChk.get()), 10.0f);
    if (height > 9820.0f) {
        height = 9820.0f;
    }

    i_eff->mSpeedY = fadds_ppc(i_eff->mSpeedY, split ? gravity*.5f : gravity);
    f32 lim = fadds_ppc(REG8_F(15), -5.0f);
    if (i_eff->mSpeedY < lim) {
        i_eff->mSpeedY = lim;
    }

    // HD: the unordered case takes the ground branch.
    if (!(i_eff->mPos.y > height)) {
        i_eff->mPos.y = height;
        if (!first) cLib_addCalc0(&i_eff->mSpeedF, 1.0f, 0.1f);
        if (!first) i_eff->mAngle.y = (s16)(i_eff->mAngle.y + i_eff->mSpin.x);
        if (!first) cLib_addCalcAngleS2(&i_eff->mSpin.x, 0, 10, 10);
        if (!first) cLib_addCalcAngleS2(&i_eff->mSpin.z, 0, 10, 10);
        if (!first) cLib_addCalcAngleS2(&i_eff->mAngle.x, 0, 10, 200);
        if (!first) cLib_addCalcAngleS2(&i_eff->mAngle.z, 0, 10, 200);
    } else {
        f32 flutterAmplitude = i_eff->mFlutterAmplitude;
        i_eff->mAngle.x = (s16)gabi::ftoi(gabi::fmuls_ppc(cM_ssin(i_eff->mFrameCounter * 0x500), flutterAmplitude));
        i_eff->mAngle.z = (s16)gabi::ftoi(gabi::fmuls_ppc(cM_scos(i_eff->mFrameCounter * 0x400), flutterAmplitude));
        if (i_eff->mBlowTimer != 0) {
            flutterTarget = fadds_ppc(REG8_F(7), 15000.0f);
            flutterStep = 1000.0f;
            pivotTarget = fadds_ppc(REG8_F(8), -300.0f);
            pivotStep = 10.0f;
        } else {
            flutterTarget = 8000.0f;
            flutterStep = 200.0f;
        }
        if (!first) cLib_addCalc2(&i_eff->mFlutterAmplitude, flutterTarget, 1.0f, flutterStep);
    }

    if (!first) i_eff->mSpin.y = (s16)(i_eff->mSpin.y + i_eff->mSpin.z);
    if (i_eff->mPos.y > fadds_ppc(REG8_F(11), 9930.0f)) {
        if (!first) cLib_addCalc2(&i_eff->mPivotHeight, pivotTarget, 0.1f, pivotStep);
    } else {
        if (!first) cLib_addCalc0(&i_eff->mPivotHeight, 0.1f, 1.3f);
    }
    MtxTrans(i_eff->mPos.x, i_eff->mPos.y, i_eff->mPos.z, 0);
    cMtx_YrotM(calc_mtx(), i_eff->mSpin.y);
    MtxTrans(0.0f, -i_eff->mPivotHeight, 0.0f, 1);
    cMtx_XrotM(calc_mtx(), i_eff->mAngle.x);
    cMtx_ZrotM(calc_mtx(), i_eff->mAngle.z);
    MtxTrans(0.0f, i_eff->mPivotHeight, 0.0f, 1);
    f32 scale = i_eff->mScale;
    MtxScale(scale, scale, scale, 1);
    bdkEffect_setBaseTRMtx(i_eff->mpModel, calc_mtx());

    if (!first && i_eff->mLifeTimer != 0) {
        i_eff->mLifeTimer = i_eff->mLifeTimer - 1;
    }

    if (fork60::boss::paired() && !kicked) featherContact(i_this,i_eff,first);
    if (i_eff->mPos.y < 9700.0f || i_eff->mLifeTimer == 0 || BdkEffect_land_area_check(&i_eff->mPos, 3000.0f) == FALSE) {
        i_eff->mVanish = 1;
    } else {
        i_eff->mSph.SetC(&i_eff->mPos);
        if (!first || !fork60::tower::pending(i_eff->mSph)) dComIfG_Ccsp_Set(&i_eff->mSph);
    }

    if (!fork60::boss::paired()) featherContact(i_this,i_eff,false);
    if (!first && i_eff->mVanish != 0) {
        cLib_addCalc0(&i_eff->mScale, 1.0f, 0.05f);
        if (i_eff->mScale < 0.05f) {
            i_eff->mType = 0;
        }
    }
    bdkEffect_destroyChecks(linChk.get(), gndChk.get());
}

/* eff_Grock_move (inlined) */
static inline void eff_Grock_move(bdk_class* i_this, bdk_eff_s* eff) {
    f32 pivotTarget = 0.0f;
    if (eff->mFrameCounter == 1) {
        pivotTarget = -10.0f;
    }
    MtxTrans(eff->mPos.x, fadds_ppc(eff->mPos.y, pivotTarget), eff->mPos.z, 0);
    bdkEffect_setBaseTRMtx(eff->mpModel, calc_mtx());
}

// HD: feather and rock updates are inlined into the effect loop.
/* 02071A68 */
void my_effect_move(bdk_class* i_this) {
    gabi::Local<cXyz> vec1;
    gabi::Local<cXyz> vec2;
    gabi::Local<cXyz> tmp;
    gabi::Local<dBgS_GndChk> gndChk;
    gabi::Local<dBgS_LinChk> linChk;
    bdk_eff_s* eff = &i_this->mEff[0];
    for (s32 i = 0; i < 40; i++, eff++) {
        if (eff->mType != 0) {
            if (!fork60::boss::middle()) eff->mFrameCounter = eff->mFrameCounter + 1;
            if (eff->mType == 1) {
                eff_hane_move(i_this, eff, vec1, vec2, tmp, gndChk, linChk);
            } else if (eff->mType == 2) {
                eff_Grock_move(i_this, eff);
            }
        }
    }
}


/* WWHD glue
 ext 02008B4C void BdkEffect_cBgS_LinChk_dt(cBgS_LinChk*, u32)
 ext 02008DAC void BdkEffect_cBgS_Chk_dt(cBgS_Chk*, u32)
 ext 02065208 BOOL BdkEffect_land_area_check(cXyz*, f32)
*/
