#pragma once
// Both attack entry points use the same return, path and roost decisions.
// A paired flight runs this after separation and background correction.
/* true60: the end of ki_atack_move (after the frame's motion: tick30 step), also run by a held tick30 step
 * whose frame's dispatch was this function (d_a_ki_t60.h) */
static void ki_t60_atk_end(ki_class* i_this, bool blocked = false) {
    fopAc_ac_c* a_this = &i_this->actor;
    kiHIO_c& hio = l_kiHIO;
    if (i_this->mParameters != 3) {
        if (fork60::mode() == 1 && t60::steps() == 2 && t60::tick30())
            a_this->eyePos.copy(a_this->current.pos);
        /* true60 (the first-step input rule addendum): the wall between Link and the Keese is a Link read: tick30 step */
        if (t60c::end() && (blocked || ki_player_bg_check(i_this))) {
            i_this->mTimers[0] = 0;
        }

        /* true60: the return timer comes after the frame's motion in A's call: tick30 step (A's order) */
        if (t60c::end() && i_this->mTimers[0] == 0) {
            i_this->mAction = i_this->mParameters;
            i_this->mTimers[2] = 0;

            if (i_this->mKiPathIndex != 0xFF) {
                i_this->mCurrKiPathIndex = i_this->mKiPathIndex + 1;
                i_this->mBehaviorType = -1;
            } else if (i_this->mAction == ki_class::ACT_FIRE_SET_MOVE_e) {
                i_this->mBehaviorType = 10;
            } else if (i_this->mAction == ki_class::ACT_WAIT_MOVE_e) {
                gabi::Local<KiLineCheck> linChk; /* (guest stack: the line check reads / writes it) */
                ki_LinChk_ct(linChk);
                gabi::Local<cXyz> sp18;
                sp18->x = a_this->current.pos.x;
                sp18->y = a_this->current.pos.y;
                sp18->z = a_this->current.pos.z;
                sp18->y += 5000.0f;
                dBgS_LinChk_Set(linChk, &a_this->current.pos, sp18, a_this);
                if (cBgS_LineCross(dComIfG_Bgsp(), linChk)) {
                    cXyz* cross = kiLineCross(linChk); /* linChk.GetCross() */
                    a_this->home.pos.x = cross->x;
                    a_this->home.pos.y = cross->y;
                    a_this->home.pos.z = cross->z;
                    a_this->home.pos.y -= 30.0f;
                    i_this->mBehaviorType = 10;
                    anm_init(i_this, dRes_INDEX_KI_BCK_FLY1_e, 5.0f, 2, hio.mFly1AnmSpeed, dRes_INDEX_KI_BAS_FLY1_e);
                } else {
                    i_this->mTimers[0] = 50;
                    i_this->mBehaviorType = 1;
                    i_this->mAction = ki_class::ACT_ATTACK_MOVE_INDEX_e;
                }
                ki_LinChk_dt(linChk);
            } else {
                i_this->mBehaviorType = 0;
                i_this->mTimers[0] = (s16)gabi::ftoi(cM_rndF(50.0f) + 100.0f);
            }
        }
    }
}
