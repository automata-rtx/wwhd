/**
 * d_a_bdk_exe.cpp (WWHD)
 * Boss - Helmaroc King (battle): daBdk_Execute (damage_check, end_set, col_set, tail_control and
 * kamen_break_move are inlined into it).
 *
 * Ported from the GameCube decompilation
 * (zeldaret/tww src/d/actor/d_a_bdk.cpp) to the WWHD layout and code, verified against
 * cking.rpx. "HD:" marks where WWHD's code differs from the GameCube source.
 */
#include "d/actor/d_a_bdk_exe.h"
#include "d/actor/d_a_tower_hybrid.h"
#include "d/actor/d_a_bdk_t60.h" /* true60: the whole frame on the tick30 step (the whole-frame form rule) */

using gabi::fadds_ppc;
using gabi::fmuls_ppc;
using gabi::fsubs_ppc;

/* ---- local bindings (SHARED-CANDIDATE) ---- */

static inline void ccs_Set_bdk(void *obj) { cCcS_Set(dComIfG_Ccsp(), obj); }
// Damage and hit animation are immediate. Commit the event bit, tower
// knockdown, mask stage and end script once, after the closing action.
enum class BdkOutcome { None, Tower, Mask, Death };
static bool bdkTransition(bdk_class* a) {
    // The fourth strike leaves stage 3 visible until the demo is accepted.
    return a->mAction==ACTION_START || a->mAction==ACTION_END ||
           a->mAction==0x6e /* ACTION_AFTER_FIGHT */ || a->mAction==ACTION_T_DOWN ||
           (a->mAction==ACTION_KAMEN_DEMO && a->mMaskBreakStage<4);
}

// An accepted hit outlives the pose and movement samples. Helmaroc is
// unique. Retire his result on replacement or a reset of the fight.
struct BdkCommit {
    BdkOutcome result;
    unsigned address,id;
    int stage,tower;
    void accept(bdk_class* a,BdkOutcome value) {
        result=value;
        address=gabi::ea(a);
        id=a->mBsPcId;
        stage=a->mMaskBreakStage;
        tower=a->mTowerBattle;
    }
    void validate(bdk_class* a) {
        if (result==BdkOutcome::None) return;
        if (address!=gabi::ea(a) || id!=unsigned(a->mBsPcId) ||
            stage!=a->mMaskBreakStage || tower!=a->mTowerBattle ||
            (result==BdkOutcome::Death)!=(a->health<=0) || bdkTransition(a))
            result=BdkOutcome::None;
    }
};
static BdkCommit bdkCommit{};

// A stopped half can put two midpoints (or closes) next to each other.
// Count complete active intervals since impact, independent of parity.
struct BdkTimer : fork60::tower::Cooldown {
    template<class T> void count(bdk_class* a,T& timer,bool first) {
        if (fork60::boss::paired() && address==gabi::ea(a) &&
            id==unsigned(a->mBsPcId) && expected>0 && expected==timer) {
            const unsigned elapsed=(fork60::hit_clock::stamp()-step)/2;
            step+=2*elapsed;
            expected=elapsed>=unsigned(expected) ? 0 : expected-int(elapsed);
            timer=expected;
        } else {
            address=0;
            if (!first && timer) timer=timer-1;
        }
    }
};
struct BdkHits : fork60::tower::Sample {
    BdkTimer immune,shake,crest;
    bool interrupt,holdPeck;
    void count(bdk_class* a,bool first) {
        immune.count(a,a->mDamageTimer,first);
        shake.count(a,a->mMaskShakeTimer,first);
        crest.count(a,a->mTosakaHitTimer,first);
    }
};
static BdkHits bdkHits{};
static void bdkProgress(bdk_class* i_this,BdkOutcome result) {
    fopAc_ac_c* actor=i_this;
    if (result==BdkOutcome::Death) {
        /* end_set (inlined); HD: the pause timer is a static, play+0x5B44 cleared */
        reinterpret_cast<BdkExePlay *>(dComIfGp_get())->mBossDeathValue = 0.0f;
        BdkExe_pauseTimer() = 8;
        i_this->mEff[0x27].mType = 0;
        i_this->mAction = ACTION_END;
        if (actor->current.pos.y < 9810.0f) {
            i_this->mDemoMode = 100;
            i_this->mState = (i_this->mHeadPos.y < 10000.0f) ? 0 : 1;
        } else {
            i_this->mFinalHitHigh = 1;
            i_this->mState = 2;
            i_this->mDemoMode = 100;
        }
        actor->actor_status |= fopAcStts_UNK4000_e;
        mDoAud_bgmStop_bdk(30);
        if (gabi::ea(&actor->eyePos) != 0) {
            bdk_monsSeStart_e(actor, JA_SE_CV_DK_LAST_DAMAGE, 0);
        }
    } else {
        if (result==BdkOutcome::Tower) {
            i_this->mAction = ACTION_T_DOWN;
            i_this->mState = 0;
            bdk_monsSeStart_e(actor, JA_SE_CV_DK_LAST_DAMAGE, 0);
            mDoAud_bgmStop_bdk(30);
        } else {
            dComIfGs_onEventBit(0x3C01);
            u8 n = (u8)(i_this->mMaskBreakStage + 1);
            i_this->mMaskBreakStage = n;
            if (REG_S(10, 1) != 0 || n == 4) {
                i_this->mMaskBreakStage = 3;
                i_this->mAction = ACTION_KAMEN_DEMO;
                i_this->mState = 0;
                bdk_seStart(actor, JA_SE_CM_DK_BREAK_MASK, 0);
            } else {
                i_this->mTimers[2] = 0xF;
            }
        }
    }
}

/* damage_check (inlined). HD: no pause timers; a REG switch skips the mask-break demo count; the
 * spin-attack (type 1) hit cools down for 3 frames, a hammer hit for 12; a damage with the
 * ground flag sets the wait action and state 10; a REG switch keeps 4 health */
static inline void damage_check(bdk_class *i_this) {
    fopAc_ac_c *actor = i_this;
    auto player = (BdkExePlayer *)dComIfGp_getPlayer(0);
    const bool first=fork60::boss::middle();
    i_this->mStts.Move(); /* dCcD_GStts::Move */
    if (bdkCommit.result!=BdkOutcome::None ||
        (fork60::boss::paired() && bdkTransition(i_this))) return;
    gabi::Local<CcAtInfo_bdk> atInfo;
    u8 hit_type = 0;
    atInfo->pParticlePos = 0;
    if (i_this->mMaskBreakStage < 4) {
        if (!i_this->mHeadTgSph.ChkTgHit())
            return;
        hit_type = 1;
        atInfo->mpObj = gabi::ea(i_this->mHeadTgSph.GetTgHitObj());
        atInfo->pParticlePos = gabi::ea(i_this->mHeadTgSph.GetTgHitPosP());
    } else {
        if (!i_this->mTosakaTgSph.ChkTgHit())
            return;
        hit_type = 2;
        atInfo->mpObj = gabi::ea(i_this->mTosakaTgSph.GetTgHitObj());
        atInfo->pParticlePos = gabi::ea(i_this->mTosakaTgSph.GetTgHitPosP());
    }
    if (i_this->mDamageTimer != 0)
        return;
    at_power_check_bdk(atInfo);
    if (hit_type == 1) {
        i_this->mDamageTimer = 0xC;
        if (atInfo->mResultingAttackType == 9 && i_this->mHeadPos.y < 10000.0f) {
            if (fork60::boss::paired()) i_this->mAttackPart=0;
            actor->health = 0x14; /* health */
            mDoAud_seStart(JA_SE_LK_HAMMER_HIT, &actor->eyePos, 0x32,
                           dComIfGp_getReverb(fopAcM_GetRoomNo(actor)));
            if (player->mCutType == 0x12) { /* HD */
                player->mHammerHitMode = 0xB;
                player->mHammerHitTimer = (s16)(REG_S(18, 7) + 0xFA0);
            }
            const auto result=i_this->mTowerBattle==1 ? BdkOutcome::Tower : BdkOutcome::Mask;
            if (result==BdkOutcome::Tower || (!REG_S(10,1) && i_this->mMaskBreakStage<3)) {
                i_this->mMaskShakeTimer=(s16)(REG0_S(3)+10);
                i_this->mDamageTimer=30;
            }
            if (first) bdkCommit.accept(i_this,result);
            else bdkProgress(i_this,result);
            i_this->mTosakaHitTimer = 0;
            gabi::Local<cXyz> pos;
            gabi::Local<csXyz> angle;
            pos->x = 2.0f;
            pos->y = 2.0f;
            pos->z = 2.0f;
            angle->x = 0;
            angle->z = 0;
            angle->y = (s16)(player->shape_angle.y + 0x8000);
            cXyz *hp = i_this->mHeadTgSph.GetTgHitPosP();
            dComIfGp_particle_set(ID_AK_JN_OK, hp, angle, pos, 0xFF);
            dComIfGp_particle_set(ID_IT_SN_DK_KAMEN_HAHEN00, hp, &actor->shape_angle, nullptr, 0xFF);
            gabi::Local<cXyz> fp;
            BdkExe_copyVector(fp.get(), &actor->current.pos);
            dKy_SordFlush_set_bdk(fp, 1);
            bdk_StartShock(5);
        } else {
            def_se_set_bdk(actor, atInfo->mpObj, 0x40);
        }
        return;
    }
    /* hit_type 2 */
    if (fork60::boss::paired()) i_this->mAttackPart=0;
    u8 type = atInfo->mResultingAttackType;
    if (type == 9) {
        i_this->mDamageTimer = 0xC;
    } else {
        i_this->mDamageTimer = type == 1 ? 3 : 6;
    }
    atInfo->mpActor = cc_at_check_bdk(actor, atInfo);
    bdk_monsSeStart(actor, JA_SE_CV_DK_DAMAGE, 0);
    i_this->mTosakaHitTimer = (s16)(REG0_S(5) + 0x1E);
    {
        f32 px = player->current.pos.x;
        f32 ex = actor->eyePos.x;
        f32 ez = actor->eyePos.z;
        f32 pz = player->current.pos.z;
        i_this->mHitAngleY = cM_atan2s(fsubs_ppc(ex, px), fsubs_ppc(ez, pz));
    }
    if (i_this->mAction == ACTION_KUTI_ATTACK && i_this->mHeadPos.y < 10000.0f) {
        anm_init(i_this, dRes_INDEX_BDK_BCK_DAMAGE1_e, 2.0f, 0, 1.0f, -1, 0);
        s8 n = (s8)(i_this->mHitCount + 1);
        i_this->mState = 10;
        i_this->mHitCount = n;
        if (n >= 6) {
            i_this->mTimers[2] = 10;
            i_this->mDamageTimer = 0x14;
        }
    } else if (i_this->mGroundTimer != 0) {
        if (i_this->mAction != ACTION_WAIT) {
            i_this->mAction = ACTION_WAIT;
        }
        i_this->mState = 10; /* HD */
        anm_init(i_this, dRes_INDEX_BDK_BCK_DAMAGE3_e, 2.0f, 0, 1.0f, -1, 1);
    } else {
        anm_init(i_this, dRes_INDEX_BDK_BCK_DAMAGE2_e, 2.0f, 0, 1.0f, dRes_INDEX_BDK_BAS_DAMAGE2_e, 1);
    }
    if (REG_S(10, 2) != 0) {
        actor->health = 4; /* HD: health kept */
    } else if (!(actor->health > 0)) {
        if (first) bdkCommit.accept(i_this,BdkOutcome::Death);
        else bdkProgress(i_this,BdkOutcome::Death);
        return;
    }
    JPABaseEmitter *emitter = dComIfGp_particle_set(
        ID_IT_SN_DK_DMG_HANE_M00, &actor->current.pos, &actor->shape_angle, nullptr, 0xFF, nullptr,
        (s8)fopAcM_GetRoomNo(actor), &actor->tevStr.mColorK0, &actor->tevStr.mColorK0);
    if (emitter != nullptr) {
        bdk_setGlobalRTMatrix(emitter, bdk_morfAnmMtx(i_this, DK_JNT_J_DK_MUNE2_e));
    }
}

static void bdkDamage(bdk_class* a,bool first) {
    const int immune=a->mDamageTimer;
    const int action=a->mAction,state=a->mState;
    damage_check(a);
    const bool hit=!immune && a->mDamageTimer;
    if (first) {
        bdkHits.holdPeck=hit && a->mDamageTimer==20 && a->mHitCount>=6;
        bdkHits.interrupt=(hit && a->mMaskBreakStage>=4) ||
            state!=a->mState || action!=a->mAction;
        if (hit) {
            auto& target=a->mMaskBreakStage<4 ? a->mHeadTgSph : a->mTosakaTgSph;
            target.ClrTgHit();
        }
    }
    if (hit && fork60::boss::paired()) {
        bdkHits.immune.start(a,a->mDamageTimer);
        if (a->mMaskBreakStage>=4) bdkHits.crest.start(a,a->mTosakaHitTimer);
        else if (a->mDamageTimer==30) bdkHits.shake.start(a,a->mMaskShakeTimer);
    }
}

/* col_set (inlined). HD: the body sphere is 400 in t_lastattack (250 otherwise, no REG); the foot
 * sphere radii use HD registers */
static inline void col_set(bdk_class *i_this) {
    const bool first=fork60::boss::middle();
    auto submit=[first](dCcD_Sph* s){
        if (!first || !fork60::tower::pending(*s)) ccs_Set_bdk(s);
    };
    fopAc_ac_c *actor = i_this;
    gabi::Local<cXyz> offset;
    {
        f32 y = actor->current.pos.y;
        BdkExe_copyFloat(i_this->mBodyCenter.z, actor->current.pos.z);
        i_this->mBodyCenter.y = fadds_ppc(y, 380.0f);
        BdkExe_copyFloat(i_this->mBodyCenter.x, actor->current.pos.x);
    }
    PSMTXCopy(bdk_morfAnmMtx(i_this, DK_JNT_J_DK_ATAMA1_e), calc_mtx());
    offset->x = fadds_ppc(REG8_F(0), 40.0f);
    BdkExe_copyFloat(offset->y, BdkExe_register(8, 1)); /* REG8_F(1) */
    if (i_this->mMaskBreakStage >= 4) {
        offset->z = 0.0f;
        cM3dGSph_SetR_bdk(&i_this->mHeadTgSph.mSph, 80.0f);
    } else {
        offset->z = fadds_ppc(REG8_F(2), -70.0f);
        cM3dGSph_SetR_bdk(&i_this->mHeadTgSph.mSph, 110.0f);
    }
    BdkExe_copyVector(&i_this->mHeadPosOld, &i_this->mHeadPos);
    MtxPosition(offset, &i_this->mHeadPos);
    if (i_this->mAttackPart == 1) {
        PSMTXCopy(bdk_morfAnmMtx(i_this, DK_JNT_J_DK_AGO_e), calc_mtx());
        BdkExe_copyFloat(offset->z, BdkExe_register(8, 5)); /* REG8_F(5) */
        BdkExe_copyFloat(offset->y, BdkExe_register(8, 4)); /* REG8_F(4) */
        offset->x = fadds_ppc(REG8_F(3), 120.0f);
        MtxPosition(offset, &i_this->mHeadAtPos);
    } else {
        i_this->mHeadAtPos.y = -10000.0f;
    }
    cM3dGSph_SetR_bdk(&i_this->mHeadAtSph.mSph, fadds_ppc(REG8_F(6), 70.0f));
    cM3dGSph_SetR_bdk(&i_this->mBodyCCSph.mSph, i_this->mAction == ACTION_T_LASTATTACK ? 400.0f : 250.0f);
    cM3dGSph_SetC_bdk(&i_this->mHeadAtSph.mSph, &i_this->mHeadAtPos);
    cM3dGSph_SetC_bdk(&i_this->mHeadTgSph.mSph, &i_this->mHeadPos);
    cM3dGSph_SetC_bdk(&i_this->mBodyCCSph.mSph, &i_this->mBodyCenter);
    submit(&i_this->mHeadAtSph);
    submit(&i_this->mHeadTgSph);
    submit(&i_this->mBodyCCSph);
    if (i_this->mMaskBreakStage >= 4) {
        PSMTXCopy(bdk_morfAnmMtx(i_this, REG_S(8, 2) + DK_JNT_J_DK_TOSAKA_A3_e), calc_mtx());
        gabi::Local<cXyz> dist;
        BdkExe_copyFloat(offset->z, BdkExe_register(8, 5));
        BdkExe_copyFloat(offset->y, BdkExe_register(8, 4));
        BdkExe_copyFloat(offset->x, BdkExe_register(8, 3));
        MtxPosition(offset, dist);
        cM3dGSph_SetR_bdk(&i_this->mTosakaTgSph.mSph, fadds_ppc(REG8_F(11), 80.0f));
        cM3dGSph_SetC_bdk(&i_this->mTosakaTgSph.mSph, dist);
        submit(&i_this->mTosakaTgSph);
    }
    for (s32 i = 0; i < 2; i++) {
        PSMTXCopy(bdk_morfAnmMtx(i_this, i == 0 ? DK_JNT_J_DK_ASHI_L3_e : DK_JNT_J_DK_ASHI_R3_e), calc_mtx());
        dCcD_Sph *foot = &i_this->mFootCCSph[i];
        if (i_this->mAction == ACTION_T_LASTATTACK) {
            cM3dGSph_SetR_bdk(&foot->mSph, fadds_ppc(REG_F(18, 2), 200.0f));
            foot->OffTgSPrmBit(1); /* OffTgSetBit */
            offset->x = fadds_ppc(REG0_F(3), 100.0f);
            offset->y = fadds_ppc(REG0_F(4), 200.0f);
            BdkExe_copyFloat(offset->z, BdkExe_register(0, 5)); /* REG0_F(5) */
        } else {
            cM3dGSph_SetR_bdk(&foot->mSph, fadds_ppc(REG_F(18, 3), 80.0f));
            foot->OnTgSPrmBit(1); /* OnTgSetBit */
            BdkExe_copyFloat(offset->z, BdkExe_register(0, 5));
            BdkExe_copyFloat(offset->y, BdkExe_register(0, 4)); /* REG0_F(4) */
            offset->x = fadds_ppc(REG0_F(3), 50.0f);
        }
        MtxPosition(offset, &i_this->mFootPos[i]);
        cM3dGSph_SetC_bdk(&foot->mSph, &i_this->mFootPos[i]);
        if (i_this->mAttackPart == 2) {
            foot->OnAtSPrmBit(1); /* OnAtSetBit */
            s16 act = i_this->mAction;
            if (act == ACTION_FLY_ATTACK || act == ACTION_T_FLY || act == ACTION_JIDA_ATTACK) {
                foot->SetAtSpl(9); /* SetAtSpl(dCcG_At_Spl_UNK9) */
            } else {
                foot->SetAtSpl(0);
            }
            if (i_this->mFootAtStarted == 0) {
                dCcD_Sph_StartCAt(&i_this->mFootCCSph[i], &i_this->mFootPos[i]);
                i_this->mFootAtStarted = i_this->mFootAtStarted + 1;
            } else {
                dCcD_Sph_MoveCAt(&i_this->mFootCCSph[i], &i_this->mFootPos[i]);
            }
        } else {
            foot->OffAtSPrmBit(1); /* OffAtSetBit */
            i_this->mFootAtStarted = 0;
        }
        submit(&i_this->mFootCCSph[i]);
    }
}

/* the head swing after the mask broke (inlined into Execute) */
static inline void head_swing(bdk_class *i_this) {
    fopAc_ac_c *actor = i_this;
    if (i_this->mTosakaSwingOn == 0) {
        i_this->mTosakaHitTimer = 0;
        i_this->mTosakaWobbleTarget = 0;
        i_this->mTosakaWobbleAmp = 0;
        return;
    }
    {
        i_this->mHeadTgSph.mGObjTg.mSPrm &= ~1u; /* OffTgShield */
    }
    cMtx_YrotS(calc_mtx(), (s16)-actor->shape_angle.y);
    gabi::Local<cXyz> offset;
    gabi::Local<cXyz> out;
    {
        gabi::Local<cXyz> tmp;
        cXyz_mi(&i_this->mHeadPos, tmp, &i_this->mHeadPosOld);
        BdkExe_copyVector(offset.get(), tmp.get());
    }
    MtxPosition(offset, out);
    s16 angle = (s16)gabi::ftoi(fmuls_ppc(out->z, fadds_ppc(REG8_F(15), -200.0f)));
    if (angle > 8000) {
        angle = 8000;
    } else if (angle < -8000) {
        angle = -8000;
    }
    s32 k = REG_S(8, 4) + 2500;
    s16 mTosakaPhase = i_this->mTosakaPhase;
    f32 f9 = fadds_ppc(REG0_F(5), -2000.0f);
    f32 f13 = fmuls_ppc(f9, i_this->mTosakaSwayScale);
    f32 f0 = fmuls_ppc(4000.0f, i_this->mTosakaTurnRate);
    s16 iVar4 = (s16)gabi::ftoi(fmuls_ppc(cM_ssin(mTosakaPhase * k), f13));
    s16 iVar11 = (s16)gabi::ftoi(f0);
    cLib_addCalc2(&i_this->mTosakaTurnRate, 1.0f, 1.0f, fadds_ppc(REG0_F(4), 0.01f));
    if (i_this->mDemoTimer > REG0_S(9) + 0x41) {
        cLib_addCalc2(&i_this->mTosakaSwayScale, 1.0f, 1.0f, fadds_ppc(REG0_F(2), 0.4f));
    }
    cLib_addCalcAngleS2(&i_this->mTosakaYaw, (s16)(angle + iVar4 + 4500), 4, iVar11);
    cLib_addCalcAngleS2(&i_this->mTosakaRoll, 4, 10, iVar11);
    s16 c = (s16)(i_this->mTosakaPhase + 1);
    i_this->mTosakaPhase = c;
    if (i_this->mTosakaHitTimer != 0) {
        f32 t = (f32)(s32)i_this->mTosakaHitTimer;
        i_this->mTosakaWobbleTarget = 0;
        i_this->mTosakaWobbleAmp = 0;
        offset->x = 0.0f;
        offset->y = 0.0f;
        offset->z = fmuls_ppc(t, fadds_ppc(REG0_F(7), 500.0f));
        cMtx_YrotS(calc_mtx(), i_this->mHitAngleY);
        MtxPosition(offset, out);
        s16 frame = i_this->mFrameCounter;
        i_this->mTosakaHitYaw = (s16)gabi::ftoi(fmuls_ppc(cM_ssin(frame * (REG0_S(4) + 7000)), out->z));
        i_this->mTosakaHitRoll = (s16)gabi::ftoi(fmuls_ppc(cM_ssin(frame * (REG0_S(4) + 7000)), out->x));
        c = i_this->mTosakaPhase;
    }
    if (i_this->mTosakaWobbleTarget > 3000) {
        c = (s16)(c + 1);
        i_this->mTosakaPhase = c;
    }
    {
        f32 mTosakaWobbleAmp = (f32)(s32)i_this->mTosakaWobbleAmp;
        i_this->mTosakaWobbleYawB = (s16)gabi::ftoi(fmuls_ppc(cM_ssin(c * 1500), mTosakaWobbleAmp));
        c = i_this->mTosakaPhase;
        i_this->mTosakaWobbleRollB = (s16)gabi::ftoi(fmuls_ppc(cM_scos(c * 1200), mTosakaWobbleAmp));
        i_this->mTosakaWobbleYawA = (s16)gabi::ftoi(fmuls_ppc(cM_ssin(c * 1500 + 0x4000), mTosakaWobbleAmp));
        f32 m1132b = (f32)(s32)i_this->mTosakaWobbleAmp;
        i_this->mTosakaWobbleRollA = (s16)gabi::ftoi(fmuls_ppc(cM_scos(c * 1200 + 0x4000), m1132b));
    }
    cLib_addCalcAngleS2(&i_this->mTosakaWobbleAmp, i_this->mTosakaWobbleTarget, 2, 500);
    i_this->mTosakaWobbleTarget = 1500;
}

/* tail_control (inlined) */
static inline void tail_control(bdk_class *i_this, bdk_tail_s *tail) {
    gabi::Local<cXyz> sp10;
    gabi::Local<cXyz> sp28;
    {
        gabi::Local<cXyz> tmp;
        cXyz_mi(&tail->mRootPos[1], tmp, &tail->mRootPos[0]);
        BdkExe_copyVector(sp10.get(), tmp.get());
    }
    tail->mRootAngle.y = cM_atan2s(sp10->x, sp10->z);
    {
        f32 z = sp10->z;
        f32 x = sp10->x;
        f32 d = std_sqrtf(gabi::fmadds(x, x, fmuls_ppc(z, z)));
        tail->mRootAngle.x = (s16)-cM_atan2s(sp10->y, d);
    }
    sp10->x = 0.0f;
    sp10->z = 30.0f;
    sp10->y = 0.0f;
    cMtx_YrotS(calc_mtx(), tail->mRootAngle.y);
    cMtx_XrotM(calc_mtx(), tail->mRootAngle.x);
    MtxPosition(sp10, &tail->mRootStep);
    BdkExe_copyVector(&tail->mPos[0], &tail->mRootPos[1]);
    f32 fVar2 = fadds_ppc(i_this->mAcch.GetGroundH(), 5.0f);
    if (i_this->mAction == ACTION_START) {
        fVar2 = -30000.0f;
    }
    for (s32 i = 1; i < 10; i++) {
        cXyz *a24 = &tail->mPos[i];
        cXyz *a24p = &tail->mPos[i - 1];
        cXyz *d8 = &tail->mSpeed[i];
        f32 dx0 = d8->x;
        f32 f8 = (f32)(i - 1);
        f32 dy0 = d8->y;
        f32 dz0 = d8->z;
        f32 f13 = gabi::fnmsubs(f8, 0.1f, 1.0f);
        f32 sy = gabi::fmadds(tail->mRootStep.y, f13, dy0);
        f32 sx = gabi::fmadds(tail->mRootStep.x, f13, dx0);
        f32 sz = gabi::fmadds(tail->mRootStep.z, f13, dz0);
        if (fork60::boss::middle()) { sx*=.5f; sy*=.5f; sz*=.5f; }
        f32 fVar3 = fadds_ppc(a24->y, sy);
        f32 apz = a24p->z;
        f32 ax = a24->x;
        f32 az = a24->z;
        f32 apx = a24p->x;
        if (fVar3 < fVar2) {
            fVar3 = fVar2;
        }
        f32 dx = fadds_ppc(fsubs_ppc(ax, apx), sx);
        f32 dz = fadds_ppc(fsubs_ppc(az, apz), sz);
        f32 dy = fsubs_ppc(fVar3, a24p->y);
        s16 sVar2 = cM_atan2s(dx, dz);
        s16 sVar1 = (s16)-cM_atan2s(dy, std_sqrtf(gabi::fmadds(dx, dx, fmuls_ppc(dz, dz))));
        tail->mAngle[i - 1].y = sVar2;
        tail->mAngle[i - 1].x = sVar1;
        f32 l = fmuls_ppc(fmuls_ppc(gabi::fadds_ppc(fmuls_ppc(20.0f, gabi::fmadds((f32)i, 0.03f, 0.25f)),
                                                    fmuls_ppc(20.0f, gabi::fmadds((f32)i, 0.03f, 0.25f))),
                                    l_HIO.mTailScale),
                          l_HIO.mTailSpacing);
        sp10->x = 0.0f;
        sp10->y = 0.0f;
        sp10->z = l;
        cMtx_YrotS(calc_mtx(), sVar2);
        cMtx_XrotM(calc_mtx(), sVar1);
        MtxPosition(sp10, sp28);
        BdkExe_copyVector(d8, a24);
        f32 nx = fadds_ppc(a24p->x, sp28->x);
        a24->x = nx;
        a24->y = fadds_ppc(a24p->y, sp28->y);
        a24->z = fadds_ppc(a24p->z, sp28->z);
        d8->x = fmuls_ppc(fsubs_ppc(nx, d8->x), 0.77000004f);
        d8->y = fmuls_ppc(fsubs_ppc(a24->y, d8->y), 0.77000004f);
        d8->z = fmuls_ppc(fsubs_ppc(a24->z, d8->z), 0.77000004f);
    }
}

// Keep only collision-time values. A hit object can be replaced by the
// next Move, and the attacker need not survive until the next decision.
struct MaskKick : fork60::tower::Sample {
    int type;
    s16 yaw;
    bool hasActor;
};
static MaskKick maskKicks[4]{};

static void maskImpulse(bdk_class* a,int i,const MaskKick& kick,bool decide) {
    auto* p=&a->mMaskPiecePos[i];
    auto* v=&a->mMaskPieceSpeed[i];
    gabi::Local<cXyz> local;
    local->x=0;
    s16 yaw=kick.yaw;
    if (kick.type==8) {
        float speed=REG0_F(4)+7.f;
        if (decide) {
            speed+=cM_rndF(2.f);
            if (kick.hasActor) yaw=(s16)(yaw+(s16)gabi::ftoi(cM_rndFX(2000.f)));
            a->mMaskPieceSpinRate[i]=(f32)(s16)gabi::ftoi(cM_rndFX(200.f));
        }
        a->mMaskPieceSlideSpeed[i]=speed;
        a->mMaskPieceSlideYaw[i]=yaw;
        // Stock projects the slide on the next grounded update.
        if (!fork60::boss::paired()) return;
        local->y=v->y;
        local->z=speed;
    } else {
        const bool light=kick.type==1;
        local->y=(light?5.f:30.f)+(decide?cM_rndF(light?5.f:10.f):0.f);
        local->z=(light?5.f:10.f)+(decide?cM_rndF(5.f):0.f);
        if (decide && !light) {
            auto& angles=BdkExe_maskAngles(a);
            angles.mTargetRoll[i]=angles.mTargetRoll[i] ? 0 : (cM_rndF(1.f)<.5f ? 0x7fff : -0x7fff);
            angles.mTargetYaw[i]=(s16)(angles.mTargetYaw[i]+(s16)gabi::ftoi(cM_rndFX(32768.f)));
        }
        a->mMaskPieceSlideSpeed[i]=0;
        if (decide) mDoAud_seStart(JA_SE_CM_MAGBALL_BOUND,p,0x63,
                                   dComIfGp_getReverb(fopAcM_GetRoomNo(a)));
    }
    cMtx_YrotS(calc_mtx(),yaw);
    MtxPosition(local,v);
}

static void maskContact(bdk_class* a,int i,bool first) {
    auto& sph=a->mMaskPieceSph[i];
    if (!sph.ChkTgHit() || !(a->mMaskPieceSlideSpeed[i]<1.f)) return;
    gabi::Local<CcAtInfo_bdk> info;
    info->pParticlePos=0;
    info->mpObj=gabi::ea(sph.GetTgHitObj());
    info->mpActor=at_power_check_bdk(info);
    auto& kick=maskKicks[i];
    kick.type=info->mResultingAttackType;
    u32 actor=info->mpActor;
    kick.hasActor=actor!=0;
    if (kick.type==8) {
        kick.yaw=actor ? (s16)gabi::at<fopAc_ac_c>(actor)->shape_angle.y :
                         (s16)a->mMaskPieceSlideYaw[i];
    } else {
        gabi::Local<cXyz> d;
        cXyz_mi(&a->mMaskPiecePos[i],d,sph.GetTgHitPosP());
        kick.yaw=cM_atan2s(d->x,d->z);
    }
    if (first) kick.mark(a);
    maskImpulse(a,i,kick,!first);
    if (fork60::boss::paired()) sph.ClrTgHit();
}

static bool maskDecision(bdk_class* a,int i) {
    auto& kick=maskKicks[i];
    if (!fork60::boss::paired() || !t60::tick30() || !kick.follows(a)) return false;
    kick.address=0;
    maskImpulse(a,i,kick,true);
    return true;
}

/* kamen_break_move (inlined). HD: the fragments turn towards random yaw/roll targets when hit,
 * bounce to 20 + REG (GameCube 14 + REG), keep their tilt; a line hit only stops them */
static inline void kamen_break_move(bdk_class *i_this) {
    fopAc_ac_c *actor = i_this;
    dComIfGp_get(); /* HD: an unused play-object read */
    auto &guard = BdkExe_fragments().mInitialized;
    auto non_pos = &BdkExe_fragments().non_pos;
    if (guard == 0) {
        guard = 1;
        non_pos->y = -50000.0f;
        non_pos->z = -50000.0f;
        non_pos->x = -50000.0f;
    }
    gabi::Local<dBgS_GndChk> gndChk;
    gabi::Local<dBgS_LinChk> linChk;
    dBgS_GndChk_ct(gndChk.get(), bdk_gnd_vt, false);
    dBgS_LinChk_ct(linChk.get(), bdk_lin_vt, false);
    gabi::Local<cXyz> vec1;
    gabi::Local<cXyz> vec2;
    gabi::Local<cXyz> vec4;
    gabi::Local<cXyz> vec5;
    gabi::Local<be<s16>[2]> rot; /* s16 rot2 at +0 (0x24), rot1 at +2 (0x26) */
    const bool first=fork60::boss::middle();
    for (s32 i = 0; i < 4; i++) {
        dCcD_Sph *sph = &i_this->mMaskPieceSph[i];
        if (first && (!i_this->mMaskPieceOn[i] || i_this->mMaskPieceBreakTime[i])) continue;
        if (i_this->mMaskPieceOn[i] == 0) {
            cM3dGSph_SetC_bdk(&sph->mSph, non_pos);
            ccs_Set_bdk(sph);
            continue;
        }
        be<s16> *rots = *rot.get();
        rots[0] = 0;
        rots[1] = 0;
        cXyz *p = &i_this->mMaskPiecePos[i];
        cXyz *v = &i_this->mMaskPieceSpeed[i];
        if (i_this->mMaskPieceBreakTime[i] != 0) {
            s8 t = (s8)(i_this->mMaskPieceBreakTime[i] - 1);
            i_this->mMaskPieceBreakTime[i] = t;
            if (t < 0x14) {
                rots[1] = (s16)gabi::ftoi(fmuls_ppc(cM_ssin(t * 3300), 200.0f));
                rots[0] = (s16)gabi::ftoi(fmuls_ppc(cM_scos(t * 4800), 200.0f));
            }
        } else {
            const bool kicked=maskDecision(i_this,i);
            BdkExe_copyVector(&i_this->mMaskPiecePosOld[i], p);
            auto& moved=fork60::tower::maskSteps[i];
            const bool split=first || (fork60::boss::paired() && moved.follows(i_this));
            if (first) moved.mark(i_this);
            if (split) {
                p->x+=.5f*v->x;
                p->y+=fork60::tower::travel(v->y,-5.f,.5f);
                p->z+=.5f*v->z;
                v->y-=2.5f;
            } else {
                PSVECAdd(p, v, p);
                v->y = fsubs_ppc(v->y, 5.0f);
            }
            if (p->y < 8000.0f) {
                i_this->mMaskPieceOn[i] = 0;
            }
            {

                f32 y = p->y;
                BdkExe_copyFloat(gndChk->m_pos.x, p->x);
                gndChk->m_pos.y = fadds_ppc(y, 200.0f);
                BdkExe_copyFloat(gndChk->m_pos.z, p->z);
            }
            f32 ground_y = fadds_ppc(fadds_ppc(bdk_GroundCross(gndChk.get()), 15.0f), REG0_F(11));
            if (split && v->y==-2.5f && i_this->mMaskPiecePosOld[i].y==ground_y)
                p->y=ground_y;
            if (!(p->y > ground_y)) {
                p->y = ground_y;
                if (v->y < fadds_ppc(REG0_F(2), -30.0f)) {
                    v->y = fadds_ppc(REG0_F(3), 20.0f);
                    i_this->mMaskPieceRockAmp[i] = fadds_ppc(REG0_F(4), 3000.0f);
                    i_this->mMaskPieceAngle[i].z = BdkExe_tables().z_d2[i];
                    mDoAud_seStart(JA_SE_CM_MAGBALL_BOUND, p, 0x63,
                                   dComIfGp_getReverb(fopAcM_GetRoomNo(actor)));
                } else {
                    v->y = 0.0f;
                    s16 target = (s16)gabi::ftoi(
                        fmuls_ppc(cM_ssin(i_this->mFrameCounter * 0x2000 + i * 0x3000), i_this->mMaskPieceRockAmp[i]));
                    if (!first) cLib_addCalc0(&i_this->mMaskPieceRockAmp[i], 1.0f, fadds_ppc(REG0_F(5), 200.0f));
                    if (!first) cLib_addCalcAngleS2(&i_this->mMaskPieceAngle[i].z, (s16)(BdkExe_tables().z_d[i] + target), 1,
                                        0x1000);
                }
                vec1->x = 0.0f;
                vec1->y = 0.0f;
                BdkExe_copyFloat(vec1->z, i_this->mMaskPieceSlideSpeed[i]);
                cMtx_YrotS(calc_mtx(), i_this->mMaskPieceSlideYaw[i]);
                MtxPosition(vec1, vec2);
                BdkExe_copyFloat(v->x, vec2->x);
                BdkExe_copyFloat(v->z, vec2->z);
                if (!first) i_this->mMaskPieceAngle[i].y =
                    (s16)(i_this->mMaskPieceAngle[i].y + (s16)gabi::ftoi(fmuls_ppc(i_this->mMaskPieceSpinRate[i], i_this->mMaskPieceSlideSpeed[i])));
                if (!first) cLib_addCalc0(&i_this->mMaskPieceSlideSpeed[i], 1.0f, fadds_ppc(REG0_F(5), 0.2f));
                if (!kicked) maskContact(i_this,i,first);
            }
            if (!split) {
                cM3dGSph_SetC_bdk(&sph->mSph,p);
                ccs_Set_bdk(sph);
            }
            {
                gabi::Local<cXyz> tmp;
                cXyz_mi(p, tmp, &i_this->mMaskPiecePosOld[i]);
                BdkExe_copyVector(vec1.get(), tmp.get());
            }
            if (std_sqrtf(PSVECSquareMag(vec1)) > 0.0f) {
                Mtx34 *m = calc_mtx();
                cMtx_YrotS(m, cM_atan2s(vec1->x, vec1->z));
                vec1->x = 0.0f;
                vec1->y = 30.0f;
                vec1->z = 20.0f;
                MtxPosition(vec1, vec2);
                BdkExe_copyFloat(vec4->x, p->x);
                f32 y = p->y;
                BdkExe_copyFloat(vec4->z, p->z);
                vec4->y = fadds_ppc(y, 30.0f);
                {
                    gabi::Local<cXyz> tmp;
                    cXyz_pl(p, tmp, vec2);
                    BdkExe_copyVector(vec5.get(), tmp.get());
                }
                dBgS_LinChk_Set(linChk.get(), vec4, vec5, actor);
                if (bdk_LineCross(linChk.get())) {
                    BdkExe_copyFloat(p->x, i_this->mMaskPiecePosOld[i].x);
                    BdkExe_copyFloat(p->z, i_this->mMaskPiecePosOld[i].z);
                    i_this->mMaskPieceSlideSpeed[i] = 0.0f;
                    if (first && maskKicks[i].step==fork60::hit_clock::stamp() && maskKicks[i].type==8)
                        maskKicks[i].address=0;
                }
            }
            if (split && (!first || !fork60::tower::pending(*sph))) {
                cM3dGSph_SetC_bdk(&sph->mSph,p);
                ccs_Set_bdk(sph);
            }
        }
        MtxTrans(p->x, p->y, p->z, 0);
        cMtx_YrotM(calc_mtx(), (s16)(i_this->mMaskPieceAngle[i].y + BdkExe_maskAngles(i_this).mYaw[i]));
        cMtx_ZrotM(calc_mtx(), (s16)(i_this->mMaskPieceAngle[i].z + rots[0] + BdkExe_maskAngles(i_this).mRoll[i]));
        cMtx_XrotM(calc_mtx(), (s16)(i_this->mMaskPieceAngle[i].x + rots[1]));
        if (!first) cLib_addCalcAngleS2(&BdkExe_maskAngles(i_this).mYaw[i], BdkExe_maskAngles(i_this).mTargetYaw[i], 4,
                            0x400);
        if (!first) cLib_addCalcAngleS2(&BdkExe_maskAngles(i_this).mRoll[i], BdkExe_maskAngles(i_this).mTargetRoll[i], 4,
                            0x800);
        MtxTrans(BdkExe_tables().kamen_break_off_x[i], BdkExe_tables().kamen_break_off_y[i],
                 BdkExe_tables().kamen_break_off_z[i], 1);
        bdk_setBaseTRMtx(i_this->mpMaskPieceModel[i], calc_mtx());
    }
    BdkExe_destroyChecks(linChk.get(), gndChk.get());
}

// FORK: col_set supplies the head displacement *after* the joint callback.
// The resulting angular command therefore drives the next two poses. Spend
// half of its capped turn and evaluate the oscillators at the half phase.
// Leave the head baseline alone so a fast turn keeps its native impulse.
struct BdkCrest : fork60::tower::Sample {
    s16 yaw, roll, phase, amp, endYaw, endRoll, joint[4];
    void begin(bdk_class* a) {
        mark(a);
        yaw=a->mTosakaYaw;
        roll=a->mTosakaRoll;
        phase=a->mTosakaPhase;
    }
    void commit(bdk_class* a) {
        endYaw=a->mTosakaYaw;
        endRoll=a->mTosakaRoll;
        joint[0]=a->mTosakaWobbleYawA;
        joint[1]=a->mTosakaWobbleYawB;
        joint[2]=a->mTosakaWobbleRollA;
        joint[3]=a->mTosakaWobbleRollB;
    }
    bool advance(bdk_class* a) {
        if (!a->mTosakaSwingOn || !follows(a) ||
            endYaw!=a->mTosakaYaw || endRoll!=a->mTosakaRoll) return false;
        const int delta=s16(a->mTosakaPhase-phase);
        if (delta!=1 && delta!=2) return false;
        int half=2*int(phase)+delta;
        a->mTosakaYaw=fork60::tower::angleHalf(yaw,endYaw);
        a->mTosakaRoll=fork60::tower::angleHalf(roll,endRoll);
        a->mTosakaWobbleYawA=s16(gabi::ftoi(cM_ssin(half*750+0x4000)*amp));
        a->mTosakaWobbleYawB=s16(gabi::ftoi(cM_ssin(half*750)*amp));
        a->mTosakaWobbleRollA=s16(gabi::ftoi(cM_scos(half*600+0x4000)*amp));
        a->mTosakaWobbleRollB=s16(gabi::ftoi(cM_scos(half*600)*amp));
        return true;
    }
    void finish(bdk_class* a) const {
        a->mTosakaYaw=endYaw;
        a->mTosakaRoll=endRoll;
        a->mTosakaWobbleYawA=joint[0];
        a->mTosakaWobbleYawB=joint[1];
        a->mTosakaWobbleRollA=joint[2];
        a->mTosakaWobbleRollB=joint[3];
    }
};
static BdkCrest bdkCrest{};

// The crest swing consumes the whole head delta. Keep midpoint joint
// output available for targeting without halving that delta on close.
struct BdkPose : fork60::tower::Sample {
    fork60::tower::Point head;
    fork60::tower::Point tail[4][10], velocity[4][10];
    s16 neck,hitYaw,hitRoll;
};
static BdkPose bdkPose{};
static void bdkBody(bdk_class* i_this, bool first) {
    fopAc_ac_c* actor=i_this;
    if (first) {
        bdkPose.mark(i_this);
        bdkPose.head.get(i_this->mHeadPos);
        bdkPose.neck=i_this->mNeckAngleX;
        bdkPose.hitYaw=i_this->mTosakaHitYaw;
        bdkPose.hitRoll=i_this->mTosakaHitRoll;
        // Feed the actual neck and hit angles to nodeCallBack before calc.
        // Closing head_swing still consumes the whole head displacement.
        if (i_this->mLookAtPlayer) {
            s16 look=s16(fopAcM_searchPlayerAngleY(actor)-actor->current.angle.y);
            if (look>7000) look=7000;
            if (look< -7000) look=-7000;
            auto native = fork60::tower::Native{};
            cLib_addCalcAngleS2(&i_this->mNeckAngleX,look,4,0x800);
            i_this->mNeckAngleX=fork60::tower::angleHalf(bdkPose.neck,i_this->mNeckAngleX);
        }
        if (i_this->mTosakaSwingOn && i_this->mTosakaHitTimer) {
            int w=REG0_S(4)+7000;
            float wave=cM_ssin(i_this->mFrameCounter*w+w/2);
            float r=i_this->mTosakaHitTimer*(REG0_F(7)+500.f);
            i_this->mTosakaHitYaw=(s16)gabi::ftoi(wave*r*cM_scos(i_this->mHitAngleY));
            i_this->mTosakaHitRoll=(s16)gabi::ftoi(wave*r*cM_ssin(i_this->mHitAngleY));
        }
        for (int i=0;i<4;++i) for (int j=1;j<10;++j) {
            bdkPose.tail[i][j].get(i_this->mTails[i].mPos[j]);
            bdkPose.velocity[i][j].get(i_this->mTails[i].mSpeed[j]);
        }
    } else if (fork60::boss::paired() && bdkPose.follows(i_this)) {
        bdkPose.head.put(i_this->mHeadPos);
        i_this->mNeckAngleX=bdkPose.neck;
        i_this->mTosakaHitYaw=bdkPose.hitYaw;
        i_this->mTosakaHitRoll=bdkPose.hitRoll;
        for (int i=0;i<4;++i) for (int j=1;j<10;++j) {
            bdkPose.tail[i][j].put(i_this->mTails[i].mPos[j]);
            bdkPose.velocity[i][j].put(i_this->mTails[i].mSpeed[j]);
        }
    }
    J3DModel *model;
    if (i_this->mTowerBattle == 1) {
        f32 s = fmuls_ppc(l_HIO.mBodyScale, 0.85f);
        actor->scale.z = s;
        actor->scale.y = s;
        actor->scale.x = s;
        model = i_this->mpMorf->getModel();
        BdkExe_modelScale(model).x = s;
        BdkExe_modelScale(model).y = s;
        BdkExe_modelScale(model).z = s;
    } else {
        u32 s = BdkExe_word(l_HIO.mBodyScale);
        BdkExe_word(actor->scale.z) = s;
        BdkExe_word(actor->scale.y) = s;
        BdkExe_word(actor->scale.x) = s;
        model = i_this->mpMorf->getModel();
        BdkExe_word(BdkExe_modelScale(model).x) = s;
        BdkExe_word(BdkExe_modelScale(model).y) = s;
        BdkExe_word(BdkExe_modelScale(model).z) = s;
    }
    mDoMtx_stack_c::transS(actor->current.pos.x, actor->current.pos.y, actor->current.pos.z);
    mDoMtx_stack_c::YrotM(actor->shape_angle.y);
    mDoMtx_XrotM(mDoMtx_stack_c::get(), actor->shape_angle.x);
    mDoMtx_ZrotM(mDoMtx_stack_c::get(), actor->shape_angle.z);
    bdk_setBaseTRMtx(model, mDoMtx_stack_c::get());
    const bool halfSwing=first && bdkCrest.advance(i_this);
    i_this->mpMorf->calc(); /* mDoExt_McaMorf::calc */

    col_set(i_this);
    if (halfSwing) bdkCrest.finish(i_this);
    if (!first) {
        const bool swing=fork60::boss::paired() && i_this->mTosakaSwingOn;
        if (swing) {
            bdkCrest.begin(i_this);
            bdkCrest.amp=i_this->mTosakaHitTimer ? 0 : s16(i_this->mTosakaWobbleAmp);
        } else bdkCrest.address=0;
        head_swing(i_this);
        if (swing) bdkCrest.commit(i_this);
    }
    for (s32 i = 0; i < 4; i++) {
        tail_control(i_this, &i_this->mTails[i]);
    }
    actor->shape_angle.y = actor->current.angle.y;
    actor->shape_angle.z = actor->current.angle.z;
    PSMTXCopy(bdk_morfAnmMtx(i_this, DK_JNT_J_DK_ATAMA1_e), calc_mtx());
    {
        gabi::Local<cXyz> offset;
        offset->x = fadds_ppc(REG0_F(10), 120.0f);
        offset->y = 0.0f;
        offset->z = fadds_ppc(REG0_F(12), -120.0f);
        MtxPosition(offset, &actor->eyePos);
    }
    BdkExe_copyVector(&actor->attention_info.position, &actor->eyePos); /* attention_info.position */
}

/* 02066A38 */
static BOOL daBdk_Execute(bdk_class *i_this) {
    /* true60: the whole frame on the tick30 step (the whole-frame form rule; end at the return) */
    if (!fork60::step()) return TRUE;
    bdkCommit.validate(i_this);
    const float dt=t60::dt();
    // These two statuses are deliberately ownerless in stock. Only paired
    // combat needs a live process to identify the detached parts.
    for (auto* st : {&i_this->mMaskPieceStts,&i_this->mEffStts}) {
        if (fork60::boss::paired() && !st->mp_actor.get()) st->Init(0xff,0xff,i_this);
        else if (!fork60::boss::paired() && st->mp_actor.get()==i_this) st->Init(0xff,0xff,nullptr);
    }
    if (fork60::boss::middle()) {
        if (!l_HIO.mStopMove) {
            bdkHits.mark(i_this);
            bdkHits.count(i_this,true);
            bdkDamage(i_this,true);
            i_this->mpMorf->play(&i_this->eyePos,0,0);
            if (bdkCommit.result!=BdkOutcome::Death) move(i_this);
            if (bdkHits.interrupt || bdkCommit.result!=BdkOutcome::None) i_this->mAttackPart=0;
            if (i_this->mAction!=ACTION_START && i_this->mAction<0x64) {
                if (i_this->mAction==ACTION_FLY_ATTACK && i_this->mState<10) {
                    i_this->mAcchCir.SetWall(REG0_F(17)+500.f,500.f);
                    BdkExe_setGroundUpY(&i_this->mAcch,REG0_F(18));
                }
                i_this->mAcch.CrrPos(dComIfG_Bgsp());
                if (i_this->mAcch.ChkGroundHit()) {
                    i_this->speed.y=-10.f;
                    i_this->mGroundTimer=2;
                }
                i_this->mAcchCir.SetWall(50.f,300.f);
                BdkExe_setGroundUpY(&i_this->mAcch,0);
            }
        }
        bdkBody(i_this,true);
        i_this->mLookAtPlayer=0;
        kamen_break_move(i_this);
        my_effect_move(i_this);
        obj_move(i_this);
        kankyo_cont(i_this);
        i_this->mAttackPart=0;
        return TRUE;
    }
    t60w::Guard<bdk_class> t60g(i_this, bdk_t60::ops());
    if (t60g.skip) /* a step before the tick30 step: the picture only (frame interpolation) */
        return TRUE;
    fopAc_ac_c *actor = i_this;
    auto player = (BdkExePlayer *)dComIfGp_getPlayer(0);
    BdkExe_copyVector(&i_this->mTakeoffSmokePos, &actor->current.pos);
    i_this->mTakeoffSmokePos.y = 9800.0f;
    i_this->mFrameCounter = i_this->mFrameCounter + 1;
    for (s32 i = 0; i < 5; i++) {
        // kuti_attack consumes exactly 1 on a closing action.
        if (i==2 && fork60::boss::paired() && bdkHits.follows(i_this) && bdkHits.holdPeck) continue;
        if (i_this->mTimers[i] != 0) {
            i_this->mTimers[i] = i_this->mTimers[i] - 1;
        }
    }
    bdkHits.count(i_this,false);
    if (!l_HIO.mStopMove) {
        // A stopped midpoint still calculates a pose, but did not play.
        const bool second=fork60::boss::paired() && bdkHits.follows(i_this);
        if (second) t60_set_dt(dt);
        i_this->mpMorf->play(&actor->eyePos, 0, 0);
        if (second) t60_set_dt(1.f);
        if (bdkCommit.result!=BdkOutcome::Death) move(i_this);
        if (i_this->mAction != ACTION_START && i_this->mAction < 0x64) {
            i_this->mAcch.CrrPos(dComIfG_Bgsp());
            if (i_this->mAcch.ChkGroundHit()) {
                actor->speed.y = -10.0f;
                i_this->mGroundTimer = 2; /* HD: 2 (GameCube 3) */
            } else if (i_this->mGroundTimer != 0) {
                i_this->mGroundTimer = i_this->mGroundTimer - 1;
            }
            i_this->mAcchCir.SetWall(50.0f, 300.0f);
            BdkExe_setGroundUpY(&i_this->mAcch, 0.0f); /* SetGroundUpY */
        }
        if (second && bdkHits.interrupt) i_this->mAttackPart=0;
        if (bdkCommit.result!=BdkOutcome::None) {
            const auto result=bdkCommit.result;
            bdkCommit.result=BdkOutcome::None;
            i_this->mAttackPart=0;
            bdkProgress(i_this,result);
            i_this->mStts.Move();
        } else {
            bdkDamage(i_this,false);
        }
    }
    t60g.model = true;
    bdkBody(i_this,false);
    s16 angle = 0;
    if (i_this->mLookAtPlayer != 0) {
        gabi::Local<cXyz> d;
        {
            gabi::Local<cXyz> tmp;
            cXyz_mi(&player->current.pos, tmp, &actor->current.pos);
            BdkExe_copyVector(d.get(), tmp.get());
        }
        s16 a = cM_atan2s(d->x, d->z);
        angle = (s16)(a - actor->shape_angle.y);
        if (angle > 7000) {
            angle = 7000;
        } else if (angle < -7000) {
            angle = -7000;
        }
    }
    i_this->mLookAtPlayer = 0;
    cLib_addCalcAngleS2(&i_this->mNeckAngleX, angle, 4, 0x800); /* HD: no mF14 */

    kamen_break_move(i_this);
    my_effect_move(i_this); /* my_effect_move */
    obj_move(i_this);       /* obj_move */
    demo_camera(i_this);    /* demo_camera */
    kankyo_cont(i_this);    /* kankyo_cont */
    for (s32 i = 0; i < 4; i++) {
        if (i_this->mSmokeWaitTimer[i] != 0) {
            i_this->mSmokeWaitTimer[i] = i_this->mSmokeWaitTimer[i] - 1;
        }
    }
    if (i_this->mTakeoffSmokeTimer != 0) {
        s8 n = (s8)(i_this->mTakeoffSmokeTimer - 1);
        i_this->mTakeoffSmokeTimer = n;
        if (n == 0) {
            bdk_particle_setToon(ID_IT_ST_DK_TOBITATI_SMOKE00, &i_this->mTakeoffSmokePos, &actor->shape_angle, nullptr,
                                 0xB9, &i_this->mTakeoffSmokeCb, (s8)fopAcM_GetRoomNo(actor));
        }
    }
    if (i_this->mClawSparkOn != 0) {
        BdkExe_seStartCurrent(actor, JA_SE_CM_DK_NAIL, 0); /* fopAcM_seStartCurrent */
        f32 dy = fadds_ppc(REG0_F(9), 200.0f);
        for (s32 i = 0; i < 2; i++) {
            cXyz *fp = &BdkExe_feet().foot_eff_pos[i];
            BdkExe_copyFloat(fp->x, i_this->mFootPos[i].x);
            f32 y = fsubs_ppc(i_this->mFootPos[i].y, dy);
            BdkExe_copyFloat(fp->z, i_this->mFootPos[i].z);
            if (y < 9800.0f) {
                y = 9800.0f;
            }
            fp->y = y;
        }
        if (BdkExe_feet().foot_eff_pos[0].y > 9810.0f || i_this->mAttackPart == 0) {
            i_this->mClawSparkOn = 0;
            for (s32 i = 0; i < 4; i++) {
                JPABaseEmitter *e = i_this->mp6214[i];
                if (e != nullptr) {
                    reinterpret_cast<BdkExeEmitter *>(e)->mMaxFrame = -1;
                    BdkExe_setEmitterStatus(e, 1); /* JPABaseEmitter_setStatus */
                    i_this->mp6214[i] = nullptr;
                }
            }
        } else {
            for (s32 i = 0; i < 4; i++) {
                JPABaseEmitter *e = i_this->mp6214[i];
                if (e != nullptr) {
                    cXyz *fp = &BdkExe_feet().foot_eff_pos[i & 1];
                    f32 y = fp->y;
                    f32 x = fp->x;
                    f32 z = fp->z;
                    if (reinterpret_cast<BdkExeEmitter *>(e)->mTranslationMode >= 7) { /* HD */
                        y = -y;
                    }
                    BdkExe_setTranslation(&reinterpret_cast<BdkExeEmitter *>(e)->mGlobalTranslation, x, y,
                                          z); /* TVec3_set (setGlobalTranslation) */
                }
            }
        }
    }
    i_this->mAttackPart = 0;
    return TRUE;
}

/* WWHD glue
ext 02008B4C void BdkExe_linChkDestroy(dBgS_LinChk*, s32)
ext 02008DAC void BdkExe_gndChkDestroy(dBgS_GndChk*, s32)
ext 024F12A8 void BdkExe_setGroundUpY(dBgS_Acch*, f32)
ext 0206A590 void BdkExe_seStartCurrent(fopAc_ac_c*, u32, u32)
ext 0206BA98 void BdkExe_setEmitterStatus(JPABaseEmitter*, u32)
ext 020725FC void BdkExe_setTranslation(cXyz*, f32, f32, f32)
ext 02518DB0 u32 at_power_check_bdk(CcAtInfo_bdk* info)
ext 025192A8 u32 cc_at_check_bdk(fopAc_ac_c* a, CcAtInfo_bdk* info)
ext 02518CC8 void def_se_set_bdk(fopAc_ac_c* a, u32 obj, u32 se)
ext 0255F554 void dKy_SordFlush_set_bdk(cXyz* pos, s32 v)
ext 025E1904 void mDoAud_bgmStop_bdk(u32 t)
ext 02018C8C void cM3dGSph_SetR_bdk(void* sph, f32 r)
ext 02018D40 void cM3dGSph_SetC_bdk(void* sph, cXyz* c)
ext 02008974 f32 BdkExe_groundCross(dBgS*, void*)
ext 02008860 BOOL BdkExe_lineCross(dBgS*, void*)
*/
