// Inside Stalfos::parts. Share speed_pos_calc's closing path.
#pragma once
inline void waypoint(st_class* i_this, u32 player) {
    gabi::Local<VectorLocal> direction, rotated, target;
    u32 matrix = stCalcMatrix().v.get();
    s16 angle = player_angle(i_this);
    f64 random = cM_rndFX<f64>(10000.0f);
    angle = (s16)(angle + 0x8000 + (s16)gabi::ftoi(random));
    mDoMtx_YrotS(at<void>(matrix), angle);
    direction->value.x = 0.0f;
    direction->value.y = 0.0f;
    direction->value.z = 500.0f;
    MtxPosition(&direction->value, &rotated->value);
    cXyz___pl(at<void>(gabi::ea(&stActor(player).current.pos)), &target->value,
              &rotated->value);
    copyVectorWords(gabi::ea(i_this) + 0x3EC, gabi::ea(&target->value));
}
inline void launch(st_class* a, int mode) {
    if (mode == -1) {
        a->speed.y = 30.f;
    } else {
        a->current.angle.y = (s16)(player_angle(a) + 0x8000);
        a->speed.y = 40.f;
        a->speedF = 20.f;
        a->mTargetSpeed = 20.f;
    }
}
inline bool prepared(st_class* a) {
    const auto* p = current(a);
    return p && p->prepared;
}
inline void kick(st_class* a, hybrid::Motion& m, const hybrid::Pose& pose) {
    auto& s = a->mWeaponSph;
    if (a->mMode != 7 || a->mTgMode || !s.mStts || a->mNunMode ||
        gabi::ftoi(stMorf(gabi::ea(a->mpMorf.get())).mFrame) >= 10) return;
    pose.joint(a, ST_JNT_ASIR_e);
    const auto& mat = *stCalcMatrix().get();
    gabi::Local<VectorLocal> center;
    center->value.set(mat.m[0][3], mat.m[1][3], mat.m[2][3]);
    m.swung = true;
    m.weaponOrigin.read(s.mSph.mCenter);
    s.mSph.mRadius = 30.f;
    s.mGObjAt.mSpl = 0;
    if (a->mAtStarted) {
        dCcD_Sph_MoveCAt(&s, &center->value);
        s.mGObjAt.mVec.x *= 2.f;
        s.mGObjAt.mVec.y *= 2.f;
        s.mGObjAt.mVec.z *= 2.f;
    } else {
        dCcD_Sph_StartCAt(&s, &center->value);
    }
    s.mObjAt.mSPrm |= 1;
    fork60::stalfos::weapon(gabi::ea(&s));
    collision_register(gabi::ea(&s));
}
inline void splitBody(st_class* a, Pair& pair, const StCollisionJoints& joints, bool lower,
                      hybrid::Pose& pose) {
    const int mode = a->mMode;
    const bool broken = a->mActionState == ST_ACTION_BREAK_WAIT;
    const bool stunned = a->mActionState == ST_ACTION_HEAD_DAMAGE;
    if (a->mKnockbackSpeed != 0.f || a->mMoveAngleOffset ||
        (a->speed.y < -45.f && a->speed.y != -50.f)) return;
    float targetSpeed = a->mTargetSpeed;
    short turn = a->mTurnStep;
    const cXyz* goal = &a->mPlayerPos;
    if (broken || stunned) {
        targetSpeed = 0.f;
    } else if (lower) {
        if (mode >= 0 && mode <= 3) {
            turn = 0x800;
            goal = &stActor(player_pointer()).current.pos;
            targetSpeed = REG8_F(1) + 10.f;
        } else if (mode == 5) {
            turn = 0x2000;
            goal = &stActor(player_pointer()).current.pos;
        } else if (mode == 6 || mode == 7) {
            targetSpeed = REG8_F(1) + (mode == 6 ? 5.f : 0.f);
        } else return;
    } else {
        if (a->mAcch.m_ground_h == -1000000000.f) return;
        if (mode == 3 || mode == 4) {
            turn = 0x1000;
            targetSpeed = REG8_F(1) + 10.f;
        } else if (mode == 5) {
            turn = 0x2000;
            goal = &stActor(player_pointer()).current.pos;
            targetSpeed = 0.f;
        } else if (mode < -1 || mode > 2) return;
    }
    auto* bg = at<StGameInfoView>(stGetGameInfoWithLinkage<u32>())->mBgS;
    auto* poly = static_cast<cBgS_PolyInfo*>(&a->mAcch.m_gnd);
    if (poly->mpBgW && (!gabi::call<BOOL>(0x02008254, bg, poly) ||
                        gabi::call<BOOL>(0x024EEABC, bg, poly))) return;
    if (!poly->mpBgW && (a->mAcch.m_flags & 0x20)) return;
    hybrid::Motion* slot = nullptr;
    for (auto& x : hybrid::moves) {
        if (!x.actor || x.step != pair.step) {
            if (!slot) slot = &x;
        } else if (x.actor == a) return;
    }
    if (!slot) return;
    if (!lower && !broken && !stunned && (mode == 3 || mode <= 0)) {
        if (mode == 3) waypoint(a, player_pointer());
        else {
            launch(a, mode);
            targetSpeed = a->mTargetSpeed;
        }
        pair.prepared = true;
    }
    auto& m = *slot;
    // The shared pool may last have held an intact mace swing. Clear
    // swung, weaponOrigin and all other per-pair data before reuse.
    m = {};
    m.actor = a;
    m.process = pair.process;
    m.step = pair.step;
    m.start.read(a->current.pos);
    m.forward = a->speedF;
    m.vy = a->speed.y;
    m.yaw = a->current.angle.y;
    m.grounded = (a->mAcch.m_flags & 0x20) != 0;
    const float dt = t60_set_dt(1.f);
    if (m.grounded && turn) {
        const short yaw = cM_atan2s<s16>(goal->x - m.start.x, goal->z - m.start.z);
        cLib_addCalcAngleS2(&a->current.angle.y, yaw, 2, turn);
    }
    cLib_addCalc2(&a->speedF, targetSpeed, 1.f, (f32)a->mSpeedStep);
    t60_set_dt(dt);
    const float dv = a->speedF - m.forward;
    m.midForward = m.forward + .5f * dv;
    a->speedF = m.midForward;
    const short facing = a->current.angle.y;
    mDoMtx_YrotS(stCalcMatrix().get(), facing);
    a->current.angle.y = m.yaw;
    const auto& mat = *stCalcMatrix().get();
    a->speed.x = mat.m[0][2] * m.midForward;
    a->speed.z = mat.m[2][2] * m.midForward;
    const float travel = .5f * m.forward - .125f * dv;
    a->speed.y = m.vy == -50.f ? -50.f : m.vy - 2.5f;
    m.intended.x = m.start.x + mat.m[0][2] * travel;
    m.intended.z = m.start.z + mat.m[2][2] * travel;
    m.intended.y = m.start.y + (m.grounded && !m.vy ? 0.f :
                               .5f * m.vy + (m.vy == -50.f ? 0.f : .625f));
    m.intended.write(a->current.pos);
    dBgS_Acch_CrrPos(&a->mAcch, bg);
    m.middle.read(a->current.pos);
    m.midVy = a->speed.y;
    m.landed = (a->mAcch.m_flags & 0x20) != 0;
    pose.sample(a, m, facing);
    sampled = &pose;
    if (broken) return;
    if (lower) {
        m.middle.write(a->eyePos);
        a->eyePos.y += 70.f;
        a->attention_info.position.copy(a->eyePos);
    }
    if (lower && mode && a->mTimers[1] < 5) return;
    if (lower) kick(a, m, pose);
    const bool submit = canPublish(a);
    for (unsigned i = lower ? 5 : 0; i < (lower ? 7u : 5u); ++i) {
        pose.joint(a, joints.values[i]);
        const auto& j = *stCalcMatrix().get();
        target(a, i, {j.m[0][3], j.m[1][3], j.m[2][3]}, submit);
    }
}
