/**
 * d_a_bmd_exec.cpp (WWHD)
 * Boss - Kalle Demos: daBmd_Execute (020AEBCC) with its inlined helpers (core_move,
 * core_damage_check, bmd_kankyo, eff_cont, mk_move).
 *
 * Ported from the GameCube decompilation
 * (zeldaret/tww src/d/actor/d_a_bmd.cpp) to the WWHD layout and code, verified against
 * cking.rpx. "HD:" marks where WWHD's code differs from the GameCube source.
 */
#include "d/actor/d_a_bmd.h"
#include "d/actor/d_a_bmd_t60.h" /* true60: the whole frame on the tick30 step (the whole-frame form rule) */
#include "d/actor/d_a_bmd_btd_hybrid.h"
#include <cmath>
#include "d/actor/d_a_bmd_hybrid.h"
#include "d/actor/fork_surface.h"
#include "d/actor/fork_surface_rate.h"

static const u16 eff_joint[] = {0x8, 0x9, 0x4};

static const u16 eff_name[] = {0x80EE, 0x80EF, 0x80F5};

/* dComIfGp_particle_setToon (HD: dPa_control_c::set group 2); the room is read before the play object */
static inline JPABaseEmitter* particle_setToon(u16 id, cXyz* pos, u8 alpha, dPa_smokeEcallBack* cb, s8 room) {
    dPa_control_c* pa = dComIfGp_getParticle();
    return dPa_control_set(pa, 2, id, pos, nullptr, nullptr, alpha, (dPa_levelEcallBack*)cb, room, nullptr,
                           nullptr, nullptr);
}
/* emitter->setGlobalRTMatrix(mtx): JPASetRMtxTVecfromMtx(mtx, mGlobalRot (+0x1F0), mGlobalTrs (+0x22C)) */
static inline void emitter_setGlobalRTMatrix(JPABaseEmitter* e, Mtx34* m) {
    ((BmdEmitterView*)e)->setGlobalRTMatrix(m);
}
/* fopAcM_seStartCurrent (HD inline: null checks on the actor and its position) */
static inline void fopAcM_seStartCurrent(fopAc_ac_c* a, u32 id, u32 param) {
    if (a != nullptr && gabi::ea(&a->current.pos) != 0)
        mDoAud_seStart(id, &a->current.pos, param, dComIfGp_getReverb(fopAcM_GetRoomNo(a)));
}
/* fopAcM_monsSeStart, with the inline's actor check folded */
static inline void monsSeStart_e(fopAc_ac_c* a, u32 id) {
    if (gabi::ea(&a->eyePos) != 0) {
        s8 room = fopAcM_GetRoomNo(a);
        u32 pid = fopAcM_GetID(a);
        s32 reverb = dComIfGp_getReverb(room);
        mDoAudioApi::monsSeStart(id, &a->eyePos, pid, 0, reverb);
    }
}
/* the morf pointer is read after the resource lookup */
static inline void morf_setAnm(gptr<mDoExt_McaMorf>& mp, const char* arc, s32 idx, s32 mode, f32 morf) {
    J3DAnmTransform* anm = (J3DAnmTransform*)dComIfG_getObjectRes(arc, idx, SAFESTRING_VTBL);
    mDoExt_McaMorf* m = mp;
    m->setAnm(anm, mode, morf, 1.0f, 0.0f, -1.0f, nullptr);
}
/* model->setBaseTRMtx(mDoMtx_stack_c::get()) */
static inline void setBaseTRMtx_now(J3DModel* model) { model->setBaseTRMtx(mDoMtx_stack_c::get()); }
static inline s32 frame_int(mDoExt_McaMorf* m) { return gabi::ftoi(m->getFrame()); }

// HD: two identical archive strings in this function have distinct guest copies.
#define ARC_CORE STR(0x10009A90) /* "Bmd" */
#define ARC_MK STR(0x10009A94)   /* "Bmd" */

// FORK: damage is consumed before the next core registration. Story
// changes, including a lethal hit or forest water, belong to the boss turn.
static fork60::forest::Protection coreProtection{};
static bool finishCore;
static unsigned finishOwner;

static inline void core_damage_check(bmd_class* i_this, fopAc_ac_c* player) {
    fopAc_ac_c* actor = i_this;
    const bool half = fork60::forest::middle();
    const bool due = finishCore && finishOwner == actor->mBsPcId && fork60::mode() == 1;
    s8 bVar2 = due;
    if (!half) finishCore = false;
    /* HD: no damage while the flower is open */
    if (!due && i_this->mFlowerState == 0) {
        if (!half) i_this->mDamageTimer = 4;
        return;
    }
    if (!due && i_this->mDamageTimer != 0) {
        return;
    }
    gabi::Local<cXyz> local_38;
    if (!due && i_this->mCoreSph.ChkTgHit() != 0) {
        i_this->mDamageTimer = 8;
        if (half) coreProtection.start(actor->mBsPcId, i_this->mDamageTimer);
        fopAcM_monsSeStart(actor, JA_SE_CV_BKM_DAMAGE, 0);
        i_this->mCoreMode = 1;
        gabi::Local<CcAtInfo> atInfo;
        atInfo->pParticlePos = nullptr;
        atInfo->mpObj = (dCcD_GObjInf*)i_this->mCoreSph.GetTgHitObj();
        atInfo->pParticlePos = i_this->mCoreSph.GetTgHitPosP();
        fopAc_ac_c* pfVar4 = cc_at_check(actor, atInfo);
        if (pfVar4 != nullptr) {
            f32 x = actor->eyePos.x - pfVar4->current.pos.x;
            local_38->x = x;
            f32 z = actor->eyePos.z - pfVar4->current.pos.z;
            local_38->z = z;
            i_this->mCoreSway[0].y = cM_atan2s(-x, -z);
        }
        i_this->mCoreEffTimers[1] = 10;
        if (actor->health <= 0) {
            bVar2 = true;
        }
    }
    {
        gabi::Local<cXyz> tmp;
        cXyz_mi(&player->current.pos, tmp, &actor->current.pos);
        BmdVectorWords* dst = (BmdVectorWords*)local_38.get();
        const BmdVectorWords* src = (const BmdVectorWords*)tmp.get();
        dst->x = src->x;
        dst->z = src->z;
        local_38->y = 0.0f;
    }
    /* daPy_py_c::checkForestWaterUse(): a player flag */
    if (!((((daPy_py_c*)player)->mNoResetFlg1 & 0x20000) && i_this->mFlowerState != 0 &&
          std_sqrtf(PSVECSquareMag(local_38)) < 300.0f) &&
        !bVar2) {
        return;
    }
    if (half) {
        finishOwner = actor->mBsPcId;
        finishCore = true;
        return;
    }
    if (!bVar2 || (due && actor->health > 0)) {
        fopAcM_seStartCurrent(actor, JA_SE_LK_LAST_HIT, 0);
    }
    ((dComIfG_inf_c*)dComIfGp_get())->play.mItemLifeCount = 0.0f; // HD: clear pending life.
    i_this->mBlurRate = 1;                                             /* HD */
    i_this->mCoreMode = 100;
    i_this->mMode = 0xB;
    i_this->mSubMode = 0;
    i_this->mDemoMode = 100;
    dScnPly_setPauseTimer(8);
    i_this->mDamageTimer = 20000;
    i_this->mKankyoMode = 2;
    i_this->mColBlend = 1.0f;
    mDoAudioApi::bgmStop(30);
}

/* inlined into core_move: shared motion of the dying core */
static inline void core_dead_move(bmd_class* i_this) {
    PSVECAdd(&i_this->mCoreDeadPos, &i_this->mCoreDeadSpeed, &i_this->mCoreDeadPos); /* mCoreDeadPos += mCoreDeadSpeed */
    if ((i_this->mTimers[1] & 0xF) == 0) {
        i_this->mCoreDeadSpeed.x = -i_this->mCoreDeadSpeed.x;
        i_this->mCoreDeadSpeed.z = -i_this->mCoreDeadSpeed.z;
    }
    cLib_addCalcAngleS2(&i_this->mCoreAngleY, 0, 2, 0x800);
    cLib_addCalcAngleS2(&i_this->mCoreAngleX, 0, 2, 0x800);
}

// Keep the dead core physical until the disappearance script hides it.
struct CoreFlight : fork60::forest::Pair {
    fork60::forest::Flight path;
    s16 yaw, pitch;
    int mode;
    bool landed;
};
static CoreFlight looseCore{};

static inline void core_move(bmd_class* i_this) {
    fopAc_ac_c* actor = i_this;
    gabi::Local<cXyz> local_40;
    gabi::Local<cXyz> local_4c;
    bool bVar5 = false;
    dComIfGp_get(); /* HD: an unused player fetch */
    fopAc_ac_c* player = dComIfGp_getPlayer(0);
    core_damage_check(i_this, player);
    const bool half = fork60::forest::middle();
    if (half && i_this->mCoreMode >= 100) {
        auto& part = looseCore;
        part.begin(actor->mBsPcId);
        part.yaw = i_this->mCoreAngleY;
        part.pitch = i_this->mCoreAngleX;
        part.mode = i_this->mCoreMode;
        const bool airborne = part.mode == 101;
        const float g = airborne ? -(REG0_F(12)+1.f) : 0.f;
        auto& pos = i_this->mCoreDeadPos;
        auto& speed = i_this->mCoreDeadSpeed;
        part.path.advance(pos, speed, g, false);
        const float ground = i_this->mGroundY - 10.f + REG0_F(13);
        part.landed = airborne && pos.y <= ground;
        if (part.landed) {
            pos.y = ground;
            speed.set(0,0,0);
        }
        if (airborne) {
            i_this->mCoreAngleY += 0x400;
            i_this->mCoreAngleX += 0x280;
        } else if (part.mode <= 105) {
            i_this->mCoreAngleY = fork60::forest::turn(part.yaw, 0, 2, 0x800);
            i_this->mCoreAngleX = fork60::forest::turn(part.pitch, 0, 2, 0x800);
        }
        auto* model = i_this->mpHeadDeadMorf->getModel();
        mDoMtx_stack_c::transS(pos.x, pos.y, pos.z);
        mDoMtx_stack_c::YrotM(i_this->mCoreAngleY);
        mDoMtx_XrotM(mDoMtx_stack_c::get(), i_this->mCoreAngleX);
        setBaseTRMtx_now(model);
        fork60::forest::pose(i_this->mpHeadDeadMorf.get(), &actor->eyePos);
        PSMTXCopy(model->getAnmMtx(REG0_S(4)+1), calc_mtx());
        local_40->set(0,0,0);
        MtxPosition(local_40, &actor->eyePos);
        if (part.mode >= 111) actor->eyePos.y += 20000.f;
        i_this->mCoreSph.SetC(&actor->eyePos);
        i_this->mCoreSph.SetR(50.f);
        dComIfG_Ccsp_Set(&i_this->mCoreSph);
        return;
    }
    if (!half && fork60::mode() == 1 && looseCore.finish(actor->mBsPcId) &&
        looseCore.mode == i_this->mCoreMode) {
        if (!looseCore.landed) {
            looseCore.path.start.write(i_this->mCoreDeadPos);
            i_this->mCoreDeadSpeed.y = looseCore.path.vy;
        }
        i_this->mCoreAngleY = looseCore.yaw;
        i_this->mCoreAngleX = looseCore.pitch;
    }
    const bool enteringDamage = i_this->mCoreMode == 1;
    switch (i_this->mCoreMode) {
    case 0:
        break;
    case 1:
        morf_setAnm(i_this->mpHeadMorf, ARC_CORE, dRes_INDEX_BMD_BCK_COA_DAMAGE_e, J3DFrameCtrl::EMode_NONE,
                    1.0f);
        i_this->mCoreSwayPhase = 0;
        i_this->mCoreMode = 2;
        i_this->mCoreSwayAmp = REG0_F(9) + 6000.0f;
        i_this->mCoreSwayAmp2 = 9000.0f;
        break;
    case 2:
        if (!half && std::fabs((f32)i_this->mCoreSwayAmp) < 200.0f) {
            i_this->mCoreMode = 0;
            morf_setAnm(i_this->mpHeadMorf, ARC_CORE, dRes_INDEX_BMD_BCK_COA_WAIT_e, J3DFrameCtrl::EMode_LOOP,
                        5.0f);
        }
        break;
    case 100:
        morf_setAnm(i_this->mpHeadDeadMorf, ARC_CORE, dRes_INDEX_BMD_BCK_COA_DEAD1_e,
                    J3DFrameCtrl::EMode_NONE, 5.0f);
        i_this->mCoreMode = 0x65;
        i_this->mCoreDeadPos.copy(actor->current.pos);
        cMtx_YrotS(calc_mtx(), (actor->shape_angle.y + REG0_S(4)) + 3000);
        local_40->y = 0.0f;
        local_40->x = 0.0f;
        local_40->z = REG0_F(15) + 5.5f; /* HD: 5.5 (GameCube 7.0) */
        MtxPosition(local_40, &i_this->mCoreDeadSpeed);
        i_this->mCoreAngleX = 0;
        i_this->mCoreAngleY = 0;
        i_this->mCoreDeadSpeed.y = REG0_F(11) + 50.0f;
        i_this->mTimers[2] = 0;
        monsSeStart_e(actor, JA_SE_CV_BKM_LAST_DAMAGE);
        break;
    case 101:
        i_this->mCoreEffTimers[2] = 3;
        i_this->mCoreAngleY = i_this->mCoreAngleY + 0x800;
        i_this->mCoreAngleX = i_this->mCoreAngleX + 0x500;
        PSVECAdd(&i_this->mCoreDeadPos, &i_this->mCoreDeadSpeed, &i_this->mCoreDeadPos); /* mCoreDeadPos += mCoreDeadSpeed */
        i_this->mCoreDeadSpeed.y = i_this->mCoreDeadSpeed.y - (REG0_F(12) + 1.0f);
        if (!(i_this->mCoreDeadPos.y > (i_this->mGroundY - 10.0f) + REG0_F(13))) {
            i_this->mCoreDeadPos.y = (i_this->mGroundY - 10.0f) + REG0_F(13);
            i_this->mCoreMode = 0x66;
            mDoAudioApi::bgmStreamPlay();
            morf_setAnm(i_this->mpHeadDeadMorf, ARC_CORE, dRes_INDEX_BMD_BCK_COA_DEAD2_e,
                        J3DFrameCtrl::EMode_NONE, 1.0f);
            i_this->mCoreDeadSpeed.y = 0.0f;
            i_this->mCoreDeadSpeed.z = 0.0f;
            i_this->mCoreDeadSpeed.x = 0.0f;
            bVar5 = true;
            fopAcM_monsSeStart(actor, JA_SE_CV_BKM_FALLDOWN, 0);
            fopAcM_seStart(actor, JA_SE_CM_BKM_END_CORE_DROP, 0);
        }
        break;
    case 102:
        if (frame_int(i_this->mpHeadDeadMorf) == 14) {
            bVar5 = true;
            fopAcM_monsSeStart(actor, JA_SE_CV_BKM_JITABATA, 0);
        }
        i_this->mCoreEffTimers[2] = 3;
        if (i_this->mpHeadDeadMorf->isStop()) {
            morf_setAnm(i_this->mpHeadDeadMorf, ARC_CORE, dRes_INDEX_BMD_BCK_COA_NDEAD1_e,
                        J3DFrameCtrl::EMode_NONE, 1.0f);
            i_this->mCoreMode = 0x67;
            i_this->mCoreDeadSpeed.z = 10.0f;
            i_this->mCoreDeadSpeed.x = 10.0f;
            i_this->mTimers[1] = REG0_S(6) + 0xC3;
        }
        core_dead_move(i_this);
        break;
    case 103:
        if (frame_int(i_this->mpHeadDeadMorf) == 18) {
            bVar5 = true;
            fopAcM_monsSeStart(actor, JA_SE_CV_BKM_JITABATA, 0);
        }
        i_this->mCoreEffTimers[2] = 3;
        if (!i_this->mpHeadDeadMorf->isStop()) {
            core_dead_move(i_this);
            break;
        }
        morf_setAnm(i_this->mpHeadDeadMorf, ARC_CORE, dRes_INDEX_BMD_BCK_COA_NDEAD2_e,
                    J3DFrameCtrl::EMode_NONE, 1.0f);
        i_this->mCoreMode = 0x68;
        core_dead_move(i_this);
        break;
    case 104:
        if (frame_int(i_this->mpHeadDeadMorf) == 17 || frame_int(i_this->mpHeadDeadMorf) == 37) {
            bVar5 = true;
            fopAcM_monsSeStart(actor, JA_SE_CV_BKM_JITABATA, 0);
        }
        i_this->mCoreEffTimers[2] = 10;
        if (!i_this->mpHeadDeadMorf->isStop()) {
            core_dead_move(i_this);
            break;
        }
        morf_setAnm(i_this->mpHeadDeadMorf, ARC_CORE, dRes_INDEX_BMD_BCK_COA_LDEAD_e,
                    J3DFrameCtrl::EMode_NONE, 1.0f);
        i_this->mCoreDeadSpeed.z = 0.0f;
        i_this->mCoreDeadSpeed.x = 0.0f;
        i_this->mCoreMode = 0x69;
        core_dead_move(i_this);
        break;
    case 105:
        if (frame_int(i_this->mpHeadDeadMorf) == 37) {
            JPABaseEmitter* pJVar7 =
                dComIfGp_particle_set(dPa_name::ID_AK_SN_BKMCORESIGH00, &actor->current.pos);
            if (pJVar7 != nullptr) {
                emitter_setGlobalRTMatrix(
                    pJVar7, i_this->mpHeadDeadMorf->getModel()->getAnmMtx(BKM_COA_DEADMODEL_JNT_UWAAGO_e));
            }
            fopAcM_monsSeStart(actor, JA_SE_CV_BKM_DIE, 0);
        }
        if (i_this->mpHeadDeadMorf->isStop()) {
            gabi::Local<cXyz> local_58;
            local_58->x = i_this->mCoreDeadPos.x;
            local_58->z = i_this->mCoreDeadPos.z;
            local_58->y = i_this->mCoreDeadPos.y + (REG0_F(2) + 80.0f);
            /* HD: createDisappear(actor, pos, 8, 2, 0xFF) */
            fopAcM_createDisappear(actor, local_58, 8, 2, 0xFF);
            i_this->mCoreMode = 0x6E;
            i_this->mTimers[2] = 0xAA;
        }
        core_dead_move(i_this);
        break;
    case 110:
        if (i_this->mTimers[2] == 1) {
            i_this->mCoreMode = 0x6F;
            i_this->mDemoMode = 0x66; /* HD (GameCube: mDemoMode++) */
            i_this->mDemoSubCount = 0;
        }
        break;
    case 111:
        break;
    }

    if (i_this->mCoreMode < 100) {
        cMtx_YrotS(calc_mtx(), (s16)((i_this->mCoreAngleY + 0x8000) - i_this->mCoreSway[0].y));
        local_40->x = 0.0f;
        local_40->y = 0.0f;
        // Sway uses the phase BEFORE increment. Evaluate between the
        // preceding and next phases rather than leading by half a turn.
        const s16 phase = i_this->mCoreSwayPhase - (half && !enteringDamage ? (REG0_S(5) + 6000) / 2 : 0);
        local_40->z = i_this->mCoreSwayAmp * cM_ssin(phase);
        MtxPosition(local_40, local_4c);
        i_this->mCoreSway[0].x = (s16)gabi::ftoi(local_4c->z);
        i_this->mCoreSway[0].z = (s16)gabi::ftoi(local_4c->x);
        local_40->z = i_this->mCoreSwayAmp2 * cM_ssin((phase - 20000) + REG0_S(6));
        MtxPosition(local_40, local_4c);
        i_this->mCoreSway[1].x = (s16)gabi::ftoi(local_4c->z);
        i_this->mCoreSway[1].z = (s16)gabi::ftoi(local_4c->x);
        if (!half) {
            i_this->mCoreSwayPhase = i_this->mCoreSwayPhase + (REG0_S(5) + 6000);
            cLib_addCalc0(&i_this->mCoreSwayAmp, 1.0f, REG0_F(10) + 250.0f);
            cLib_addCalc0(&i_this->mCoreSwayAmp2, 1.0f, REG0_F(10) + 200.0f);
        }
        J3DModel* pJVar11 = i_this->mpHeadMorf->getModel();
        mDoMtx_stack_c::transS(actor->current.pos.x, actor->current.pos.y, actor->current.pos.z);
        mDoMtx_stack_c::YrotM(i_this->mCoreAngleY);
        setBaseTRMtx_now(pJVar11);
        if (half) fork60::forest::pose(i_this->mpHeadMorf.get(), &actor->eyePos);
        else {
            i_this->mpHeadMorf->play(&actor->eyePos, 0, 0);
            i_this->mpHeadMorf->calc();
        }
        PSMTXCopy(pJVar11->getAnmMtx(6 /* BKM_COA_JNT_UWAAGO_e */), calc_mtx());
        local_40->x = 0.0f;
        local_40->y = -20.0f;
        local_40->z = 30.0f;
        MtxPosition(local_40, &actor->eyePos);
        cXyz* attn = &actor->attention_info.position;
        cXyz_fcopy(attn, &actor->eyePos);
        attn->y = actor->eyePos.y + 50.0f;
        if (i_this->mFlowerState != 0 && i_this->mPetalAngle == 0 && i_this->mMode != 10) {
            actor->attention_info.flags = fopAc_Attn_LOCKON_BATTLE_e;
        }
    } else {
        mDoMtx_stack_c::transS(i_this->mCoreDeadPos.x, i_this->mCoreDeadPos.y, i_this->mCoreDeadPos.z);
        mDoMtx_stack_c::YrotM(i_this->mCoreAngleY);
        mDoMtx_XrotM(mDoMtx_stack_c::get(), i_this->mCoreAngleX);
        J3DModel* pJVar11 = i_this->mpHeadDeadMorf->getModel();
        setBaseTRMtx_now(pJVar11);
        i_this->mpHeadDeadMorf->play(&actor->eyePos, 0, 0);
        i_this->mpHeadDeadMorf->calc();
        PSMTXCopy(pJVar11->getAnmMtx(REG0_S(4) + 1 /* BKM_COA_DEADMODEL_JNT_KOUTOUBU_e */), calc_mtx());
        local_40->z = 0.0f;
        local_40->y = 0.0f;
        local_40->x = 0.0f;
        MtxPosition(local_40, &actor->eyePos);
        if (i_this->mCoreMode >= 0x6F) {
            actor->eyePos.y = actor->eyePos.y + 20000.0f;
        }
    }
    i_this->mCoreSph.SetC(&actor->eyePos);
    i_this->mCoreSph.SetR(50.0f);
    if (!half || !finishCore) dComIfG_Ccsp_Set(&i_this->mCoreSph);
    if (half) return;
    if (bVar5) {
        s8 room = fopAcM_GetRoomNo(actor);
        particle_setToon(dPa_name::ID_AK_ST_BKMCOREDEADSMOKE00, &i_this->mCoreDeadPos, 0xB9, &i_this->mSmokeCb[6],
                         room);
        fopAcM_seStart(actor, JA_SE_CM_BKM_END_CORE_LEAP, 0);
    }
}

static inline void bmd_kankyo(bmd_class* i_this) {
    dKy_custom_timeset((f32)l_HIO().mCustomTime);
    switch (i_this->mKankyoMode) {
    case 0:
        dKy_custom_colset(0, 6, (f32)i_this->mColBlend); /* dKy_custom_colset */
        cLib_addCalc0(&i_this->mColBlend, 1.0f, 0.025f);
        i_this->mR00EfBrkFrame = 11.0f * (1.0f - i_this->mColBlend);
        break;
    case 1:
        dKy_custom_colset(0, 4, (f32)i_this->mColBlend);
        cLib_addCalc0(&i_this->mColBlend, 1.0f, 0.025f);
        i_this->mR00EfBrkFrame = 11.0f * (1.0f - i_this->mColBlend);
        break;
    case 2:
        dKy_custom_colset(5, 6, (f32)i_this->mColBlend);
        cLib_addCalc0(&i_this->mColBlend, 1.0f, 0.02f);
        i_this->mR00EfBrkFrame = 11.0f * i_this->mColBlend;
        break;
    }
}

static inline void eff_cont(bmd_class* i_this) {
    fopAc_ac_c* actor = i_this;
    for (s32 i = 0; i < 3; i++) {
        if (i_this->mCoreEmitters[i] != nullptr) {
            JPABaseEmitter* e = i_this->mCoreEmitters[i];
            u16 jnt = eff_joint[i];
            if (i >= 2) {
                emitter_setGlobalRTMatrix(e, i_this->mpHeadDeadMorf->getModel()->getAnmMtx(jnt));
            } else {
                emitter_setGlobalRTMatrix(e, i_this->mpHeadMorf->getModel()->getAnmMtx(jnt));
            }
            if (i_this->mCoreEffTimers[i] != 0) {
                i_this->mCoreEffTimers[i] = i_this->mCoreEffTimers[i] - 1;
                if (i_this->mCoreEffTimers[i] == 0) {
                    /* becomeInvalidEmitter(): stopCreateParticle(); mMaxFrame = -1 */
                    ((BmdEmitterView*)i_this->mCoreEmitters[i].get())->becomeInvalidEmitter();
                    i_this->mCoreEmitters[i] = nullptr;
                }
            }
        } else if (i_this->mCoreEffTimers[i] != 0) {
            u16 name = eff_name[i];
            i_this->mCoreEmitters[i] = dComIfGp_particle_set(name, &actor->current.pos);
        }
    }
}

static inline void mk_move(bmd_class* i_this) {
    fopAc_ac_c* actor = i_this;
    if (i_this->mMakarMode != 0) {
        switch ((u32)(s32)i_this->mMakarMode) {
        case 0:
            i_this->mTimers[3] = 0x96;
            break;
        case 1:
            if (i_this->mTimers[3] == 0) {
                morf_setAnm(i_this->mpMakarMorf, ARC_MK, dRes_INDEX_BMD_BCK_CALL_01_e,
                            J3DFrameCtrl::EMode_LOOP, 5.0f);
                i_this->mTimers[3] = (s16)gabi::ftoi(cM_rndF(90.0f) + 60.0f);
                i_this->mMakarMode = 2;
                mk_voice_set(i_this, JA_SE_CV_CB_HELP);
            }
            break;
        case 2:
            if (i_this->mTimers[3] == 0) {
                morf_setAnm(i_this->mpMakarMorf, ARC_MK, dRes_INDEX_BMD_BCK_CALL_02_e,
                            J3DFrameCtrl::EMode_LOOP, 5.0f);
                i_this->mTimers[3] = (s16)gabi::ftoi(cM_rndF(90.0f) + 60.0f);
                i_this->mMakarMode = 1;
                mk_voice_set(i_this, JA_SE_CV_CB_HELP);
            }
            break;
        case 3:
            morf_setAnm(i_this->mpMakarMorf, ARC_MK, dRes_INDEX_BMD_BCK_CALL_01_e, J3DFrameCtrl::EMode_LOOP,
                        5.0f);
            i_this->mMakarMode = 10;
            mk_voice_set(i_this, JA_SE_CV_CB_HELP);
            break;
        case 4:
            morf_setAnm(i_this->mpMakarMorf, ARC_MK, dRes_INDEX_BMD_BCK_CALL_03_e, J3DFrameCtrl::EMode_LOOP,
                        5.0f);
            i_this->mMakarMode = 10;
            mk_voice_set(i_this, JA_SE_CV_CB_HELP);
            break;
        case 5:
            morf_setAnm(i_this->mpMakarMorf, ARC_MK, dRes_INDEX_BMD_BCK_DROP_e, J3DFrameCtrl::EMode_NONE,
                        1.0f);
            i_this->mMakarMode = 6;
            break;
        case 6:
            if (frame_int(i_this->mpMakarMorf) == 6) {
                gabi::Local<cXyz> local_28;
                local_28->x = i_this->mMakarPos.x;
                f32 y = i_this->mMakarPos.y;
                local_28->z = i_this->mMakarPos.z;
                local_28->y = y + 10.0f;
                s8 room = fopAcM_GetRoomNo(actor);
                JPABaseEmitter* emitter = particle_setToon(dPa_name::ID_AK_ST_BKMCOREDEADSMOKE00, local_28,
                                                           0xB9, &i_this->mSmokeCb[6], room);
                if (emitter != nullptr) {
                    /* setGlobalScale(0.5): HD stores the 3D and 2D scales */
                    ((BmdEmitterView*)emitter)->setGlobalScale(0.5f);
                }
                mk_voice_set(i_this, JA_SE_CV_CB_SAVED);
            }
            break;
        }
        mDoMtx_stack_c::transS(i_this->mMakarPos.x, i_this->mMakarPos.y, i_this->mMakarPos.z);
        mDoMtx_stack_c::YrotM(i_this->mMakarAngleY);
        setBaseTRMtx_now(i_this->mpMakarMorf->getModel());
        i_this->mpMakarMorf->play(nullptr, 0, 0);
        i_this->mpMakarMorf->calc();
    }
}

static inline void flowerBackground(bmd_class* i_this, s16 angle) {
    PSMTXCopy(mDoMtx_stack_c::get(), calc_mtx());
    if ((0 < angle) || (i_this->mBgOffTimer != 0)) {
        MtxScale(0.0f, 0.0f, 0.0f, true);
    }
    PSMTXCopy(calc_mtx(), &i_this->mBodyBgMtx);
    dBgW_Move(i_this->pm_bgw[5]);
    for (s32 i = 0; i < 5; i++) {
        PSMTXCopy(mDoMtx_stack_c::get(), calc_mtx());
        cMtx_YrotM(calc_mtx(), (s16)gabi::ftoi(gabi::fmadds(13107.2f, (f32)i, REG0_F(11))));
        MtxTrans(REG0_F(4) - 200.0f, 0.0f, 0.0f, true);
        cMtx_ZrotM(calc_mtx(), angle);
        MtxTrans(-(REG0_F(4) - 200.0f), REG0_F(5) + 15.0f, REG0_F(6), true);
        if ((0 < angle) || (i_this->mBgOffTimer != 0)) {
            MtxScale(0.0f, 0.0f, 0.0f, true);
        }
        PSMTXCopy(calc_mtx(), &i_this->mPetalBgMtx[i]);
        dBgW_Move(i_this->pm_bgw[i]);
    }
}

// A catch exits damage() before its closing hinge stroke. Retain only
// motion already spent at the physical midpoint in that case.
static inline s16 flowerHalf(bmd_class* a) {
    if (a->mSubMode != 4 || (a->mRideCaught && a->mFlowerState == 3 && !REG0_S(9)))
        return a->mPetalAngle;
    const s16 frame = (s16)gabi::ftoi(a->mpBodyMorf->getFrame());
    const int cap = frame < (s16)(REG0_S(5) + 20) ? REG0_S(3) + 200 : REG0_S(4) + 656;
    return fork60::flower::hinge(a->mPetalAngle, cap);
}

static void flowerShapes(bmd_class* i_this, bool half) {
    fopAc_ac_c* actor = i_this;
    gabi::Local<cXyz> local_88;
    local_88->x = actor->current.pos.x;
    f32 y = actor->current.pos.y;
    local_88->y = y;
    local_88->z = actor->current.pos.z;
    y = y + (REG0_F(7) + 200.0f);
    if (i_this->mFlowerState != 0) {
        y = y + 10000.0f;
    }
    local_88->y = y;
    i_this->mBodySph.SetC(local_88);
    i_this->mBodySph.SetR(REG0_F(8) + 300.0f);
    dComIfG_Ccsp_Set(&i_this->mBodySph);
    if (i_this->mPushTimer != 0) {
        if (!half) i_this->mPushTimer = i_this->mPushTimer - 1;
        local_88->copy(actor->current.pos);
        local_88->y = 0.0f;
        if (!half) cLib_addCalc2(&i_this->mPushRadius, REG0_F(4) + 800.0f, 1.0f, REG0_F(5) + 50.0f);
    } else {
        i_this->mPushRadius = 0.0f;
        local_88->x = -20000.0f;
        local_88->y = 10000.0f;
        local_88->z = -10000.0f;
    }
    i_this->mCoCyl.SetC(local_88);
    i_this->mCoCyl.SetR(half && i_this->mPushTimer ?
        fork60::forest::ease(i_this->mPushRadius, REG0_F(4) + 800.f, 1.f, REG0_F(5) + 50.f)
        : float(i_this->mPushRadius));
    i_this->mCoCyl.SetH(REG0_F(3) + 3000.0f);
    dComIfG_Ccsp_Set(&i_this->mCoCyl);
}

// Motion anchors contain only integration state. A terrain correction
// survives the closing solve, as does any subsequent external displacement.
struct FlowerMotion : fork60::forest::Pair {
    fork60::forest::Point start, travel, velocity, halfSpeed;
    float halfForward;
    float speed, height;
    s16 yaw, pitch, roll, facing;
    bool landed;

    void advance(bmd_class* a) {
        using namespace fork60::forest;
        begin(a->mBsPcId);
        start.read(a->current.pos);
        velocity.read(a->speed);
        yaw = a->current.angle.y;
        pitch = a->shape_angle.x;
        roll = a->shape_angle.z;
        facing = a->shape_angle.y;
        speed = a->speedF;
        height = a->mBobHeight;
        landed = false;
        const int mode = a->mMode, sub = a->mSubMode;
        const bool falling = mode == 3;
        const bool flying = (mode == 0 && sub >= 0) || mode == 1 || mode == 2;
        if (flying || falling) {
            s16 axis = yaw;
            float distance = .5f * speed;
            if (flying) {
                const bool chase = mode == 0 && sub == 1;
                const float goal = chase ? float(a->mVineCount) * .15f : 0.f;
                const float dv = goal - speed > .1f ? .1f : goal - speed < -.1f ? -.1f : goal - speed;
                // move1 translates along the commanded axis after acceleration.
                a->speedF = speed + .5f * dv;
                distance += .375f * dv;
                if (chase) {
                    const s16 target = cM_atan2s(a->mTargetPos.x-start.x, a->mTargetPos.z-start.z);
                    axis = s16(yaw + s16(target-yaw)/16);
                    a->current.angle.y = turn(yaw, target, 16, 0x800);
                }
                const int frame = a->mFrameCounter;
                a->mBobHeight = ease(height, cM_ssin(frame*400 + 200)*20.f, .1f, 10.f);
                a->shape_angle.x = turn(pitch, s16(gabi::ftoi(cM_ssin(frame*500+250)*700.f)), 16, 128);
                a->shape_angle.z = turn(roll, s16(gabi::ftoi(cM_scos(frame*300+150)*700.f)), 16, 128);
                if (mode == 0)
                    a->shape_angle.y = turn(facing, a->mTurnTargetAngleY, 32, gabi::ftoi(a->mTurnSpeed));
            } else {
                a->shape_angle.x = fork60::flower::tilt(pitch);
                a->shape_angle.z = fork60::flower::tilt(roll);
            }
            gabi::Local<cXyz> local, step;
            local->set(0,0,distance);
            cMtx_YrotS(calc_mtx(), axis);
            MtxPosition(local, step);
            a->current.pos.x = start.x + step->x;
            a->current.pos.z = start.z + step->z;
            if (flying) {
                local->z = a->speedF;
                cMtx_YrotS(calc_mtx(), a->current.angle.y);
                MtxPosition(local, step);
                a->speed.copy(*step);
            }
            if (falling && sub > 0 && (start.y > a->mGroundY || velocity.y > 0)) {
                const float g = sub == 1 && a->mTimers[0] == 31 ? -3.f : float(a->gravity);
                const float y = halfY(start.y, velocity.y, g, false);
                a->speed.y = velocity.y + .5f*g;
                a->current.pos.y = y;
                if (y < a->mGroundY) {
                    a->current.pos.y = a->mGroundY;
                    a->speed.y = a->speed.y < -20.f ? 10.f : 0.f;
                    landed = true;
                }
            }
        }
        travel.read(a->current.pos);
        halfSpeed.read(a->speed);
        halfForward = a->speedF;
        a->mAcch.CrrPos(dComIfG_Bgsp());
        if (mode != 3) {
            float lift = a->mVineCount > 0 ?
                gabi::fmadds(float(a->mVineCount), REG0_F(17)+2.5f, 250.f)+REG0_F(18) : 0.f;
            if (mode == 10 && a->mVineCount > 0) lift += 100.f;
            const float y = a->current.pos.y;
            a->current.pos.y = ease(y, a->home.pos.y + a->mBobHeight + lift, .1f, 5.f);
            travel.y += a->current.pos.y - y;
        }
    }

    void resume(bmd_class* a) {
        if (!finish(a->mBsPcId)) return;
        auto& p = a->current.pos;
        p.x = start.x + (p.x-travel.x);
        p.z = start.z + (p.z-travel.z);
        if (!landed) {
            p.y = start.y + (p.y-travel.y);
            a->speed.x = velocity.x + (a->speed.x - halfSpeed.x);
            a->speed.y = velocity.y + (a->speed.y - halfSpeed.y);
            a->speed.z = velocity.z + (a->speed.z - halfSpeed.z);
        } else {
            // The other unit can be separately linked. Carry only the
            // contact token, not a pointer to this unit's interval.
            // damage() consumes this within the same raw execute.
            wwhd_t60_latch_set(gabi::ea(&a->mGroundY), t60_step_counter() ^ a->mBsPcId);
        }
        a->speedF = speed + (a->speedF - halfForward);
        a->current.angle.y = yaw;
        a->mBobHeight = height;
        a->shape_angle.x = pitch;
        a->shape_angle.z = roll;
        a->shape_angle.y = facing;
    }
};
static FlowerMotion flowerMotion{};

// A 20-tick ride hide expires on the phase that started it. A callback
// after the closing execute already has a full tick before the next count.
// Script writes and interrupted pairs return to the native countdown.
static void flowerBgTimer(bmd_class* a, bool middle, bool split) {
    static fork60::forest::Protection early{};
    static unsigned last;
    auto& timer = a->mBgOffTimer;
    const unsigned now = fork60::hit_clock::stamp();
    if (!split || now - last != 1) early.expected = 0;
    last = now;
    if (split && timer == 20) {
        const unsigned k = fork60::flower::hideKey(gabi::ea(&timer));
        if (!middle && wwhd_t60_latch_pending(k, now) && wwhd_t60_latch_pending(k+1, a->mBsPcId)) {
            early.expected = 0;
            if (wwhd_t60_latch_pending(k+2, now-1)) early.start(a->mBsPcId, timer);
            return;
        }
        // A clear and new ride can restore 20 before the first decrement.
        // Check the due close first so we never erase a newer start stamp.
        if (middle && early.expected && (wwhd_t60_latch_pending(k, now+1) ||
                                         !wwhd_t60_latch_pending(k+2, now-2)))
            early.expected = 0;
    }
    if (!early.count(a->mBsPcId, timer, middle) && !middle && timer != 0)
        timer = timer - 1;
}

static void flowerPhysical(bmd_class* a) {
    const bool closing = a->mMode == 3 && a->mSubMode == 4;
    flowerBgTimer(a, true, true);
    coreProtection.count(a->mBsPcId, a->mDamageTimer, true);
    flowerMotion.advance(a);
    core_move(a);
    mDoMtx_stack_c::transS(a->current.pos.x, a->current.pos.y, a->current.pos.z);
    mDoMtx_stack_c::YrotM(a->shape_angle.y);
    const bool stopped = closing && a->mFlowerState == 3 && a->mRideCaught && !REG0_S(9);
    if (stopped) {
        a->shape_angle.x = flowerMotion.pitch;
        a->shape_angle.z = flowerMotion.roll;
    }
    mDoMtx_XrotM(mDoMtx_stack_c::get(), a->shape_angle.x);
    mDoMtx_ZrotM(mDoMtx_stack_c::get(), a->shape_angle.z);
    setBaseTRMtx_now(a->mpBodyMorf->getModel());
    s16 angle = a->mPetalAngle;
    if (a->mMode == 3 && a->mSubMode == 4) angle = flowerHalf(a);
    if (a->mMode == 3 && a->mSubMode == 5) angle = fork60::flower::hinge(angle, 0x290);
    if (a->mMode == 5 && a->mSubMode <= 1) angle = fork60::flower::hinge(angle, 0x1000);
    fork60::flower::stroke = {a->mBsPcId, fork60::hit_clock::stamp(), a->mPetalAngle, angle,
                               a->shape_angle.x, a->shape_angle.z, closing};
    flowerBackground(a, angle);
    fork60::forest::pose(a->mpBodyMorf.get(), &a->eyePos);
    flowerShapes(a, true);
}

/* 020AEBCC */
static BOOL daBmd_Execute(bmd_class* i_this) {
    /* true60: the whole frame on the tick30 step (the whole-frame form rule; end at the return) */
    if (!fork60::step()) return TRUE;
    if (fork60::forest::middle()) {
        fork60::surface_rate::publish(gabi::ea(i_this), true);
        flowerPhysical(i_this);
        return TRUE;
    }
    auto physical = fork60::forest::Decision{};
    t60w::Guard<bmd_class> t60g(i_this, bmd_t60::ops());
    if (t60g.skip) /* a step before the tick30 step: the picture only (frame interpolation) */
        return TRUE;
    fopAc_ac_c* actor = i_this;
    dComIfGp_get(); /* HD: an unused fetch */
    if (bmd_startStageName0() == 'X') {
        i_this->mBlurRate = 0x32;
    }
    if (physical.split) flowerMotion.resume(i_this);
    else {
        flowerMotion.valid = false;
        coreProtection.expected = 0;
    }
    i_this->mFrameCounter = i_this->mFrameCounter + 1;
    i_this->mIsResting = 0;
    for (s32 i = 0; i < 4; i++) {
        if (i_this->mTimers[i] != 0) {
            i_this->mTimers[i] = i_this->mTimers[i] - 1;
        }
    }
    if (i_this->mDamageTimer != 0 && !(physical.split &&
        coreProtection.count(i_this->mBsPcId, i_this->mDamageTimer, false))) {
        i_this->mDamageTimer = i_this->mDamageTimer - 1;
    }
    flowerBgTimer(i_this, false, physical.split);
    if (i_this->mVineCutTimer != 0) {
        i_this->mVineCutTimer = i_this->mVineCutTimer - 1;
    }
    if (i_this->mAttackTimer != 0) {
        i_this->mAttackTimer = i_this->mAttackTimer - 1;
    }
    fork60::flower::stroke.stop(i_this, physical.split && !REG0_S(9));
    move(i_this);
    core_move(i_this);
    mDoMtx_stack_c::transS(actor->current.pos.x, actor->current.pos.y, actor->current.pos.z);
    mDoMtx_stack_c::YrotM(actor->shape_angle.y);
    mDoMtx_XrotM(mDoMtx_stack_c::get(), actor->shape_angle.x);
    mDoMtx_ZrotM(mDoMtx_stack_c::get(), actor->shape_angle.z);
    setBaseTRMtx_now(i_this->mpBodyMorf->getModel());
    t60g.model = true;
    flowerBackground(i_this, i_this->mPetalAngle);
    fork60::surface_rate::publish(gabi::ea(i_this), physical.split);
    i_this->mpBodyMorf->play(&actor->eyePos, 0, 0);
    i_this->mpBodyMorf->calc();
    if (i_this->mBodyTexAnmOn != 0) {
        i_this->mpBrkAnm->play();
        i_this->mpBtkAnm->play();
    }
    flowerShapes(i_this, false);
    demo_camera(i_this);
    bmd_kankyo(i_this);
    eff_cont(i_this);
    i_this->mWindInfluence.mPos.copy(actor->current.pos);
    i_this->mWindInfluence.mDir.x = 0.0f;
    i_this->mWindInfluence.mDir.y = 1.0f;
    i_this->mWindInfluence.mDir.z = 0.0f;
    cLib_addCalc0(&i_this->mWindRadiusDelta, 1.0f, 50.0f);
    i_this->mWindInfluence.mRadius = 2000.0f - i_this->mWindRadiusDelta;
    if (i_this->mWindRadiusDelta > 1.0f) {
        i_this->mWindInfluence.mStrength = 1.0f;
        f32 fVar2 = i_this->mWindInfluence.mRadius;
        if (fVar2 > 1500.0f) {
            i_this->mWindInfluence.mStrength = (2000.0f - fVar2) * 0.002f;
        }
    } else {
        i_this->mWindInfluence.mStrength = 0.0f;
    }
    dComIfGp_get(); /* HD: an unused fetch */
    mk_move(i_this);
    s8 b71 = i_this->mCamTypeMode;
    if (b71 != 0) {
        if (actor->current.pos.y > 100.0f) {
            dCamera_c* body = dCam_getBody();
            dCamera_SetTypeForce(body, "Boss02" /* "Boss02" */, 0);
        } else {
            dCamera_c* cam = &((BmdCameraProcessView*)dComIfGp_getCamera(0))->mCamera;
            if (b71 == 2) {
                dCamera_SetTypeForce(cam, "Field" /* "Field" */, 0);
                i_this->mCamTypeMode = 1;
            } else {
                dCamera_SetTypeForce(cam, "Dungeon" /* "Dungeon" */, 0);
            }
        }
    }
    mDoMtx_stack_c::transS(0.0f, 0.1f, 0.0f);
    setBaseTRMtx_now(i_this->mpR00_EFModel);
    i_this->mpR00_EFBrk->mFrameCtrl.setFrame(i_this->mR00EfBrkFrame); /* setFrame(mR00EfBrkFrame) */
    return TRUE;
}

// clang-format off
/* WWHD glue (tools/verify/autoglue.py): this translation unit's data
data eff_joint 101919B4
data eff_name 101919AC
str 10009C44
str 10009C4C
str 10009C54
*/
// clang-format on
