// FORK: private to Ikada. No extra mode dispatch, crane commands, target
// consumption, random draws, sound or particle work on the intervening step.
#pragma once
namespace fork60::deck {

// Read the movement decision without committing its timers or side effects.
// In particular StopTerry can return *without* advancing the path.
static inline bool raftTarget(daObj_Ikada_c* a, const daObj_Ikada_HIO_c& h, float& target) {
    using Raft = daObj_Ikada_c;
    if (!a->mpPath || a->mPathId == 255)
        return false;
    target = 0.f;
    if (a->mPlayerNearby && a->mCurMode != Raft::MODE_STOP_e)
        return a->mCurMode == Raft::MODE_PATH_MOVE_e;
    switch (s32(a->mCurMode)) {
    case Raft::MODE_STOP_e:
        return a->mPrevMode == Raft::MODE_PATH_MOVE_e;
    case Raft::MODE_PATH_MOVE_e: {
        if (h.mDebugNoPathMove) return false;
        const float dx = f32(a->mCurPathP1.x) - a->current.pos.x;
        const float dz = f32(a->mCurPathP1.z) - a->current.pos.z;
        target = a->mbCraneMode && dx * dx + dz * dz < 2500.f ? 1.f : 8.f;
        return true;
    }
    case Raft::MODE_STOP_BOMB_TERRY_e:
        return true;
    case Raft::MODE_PATH_MOVE_TERRY_e:
    case Raft::MODE_STOP_TERRY_e: {
        const float distance = searchPlayerDistance(a);
        auto* game = reinterpret_cast<dComIfG_inf_c*>(dComIfGp_get());
        const bool sailing = u32(game->play.mPlayerStatus[0][0]) & 0x10000;
        const s16 range = a->mType == 3 ? h.mTerry3StopDistance :
            (sailing ? h.mTerry1StopDistanceShip : h.mTerry1StopDistance);
        if (a->mCurMode == Raft::MODE_STOP_TERRY_e)
            return distance < range && (!a->mbIsLinkRiding || a->mTimer > 1);
        if (!a->mbIsLinkRiding && a->mTimer <= 1 && distance < range)
            return false;
        target = a->mType == 1 ? h.mVelocityTargetTerry1 :
            (distance < h.mPlayerStopDistance ? h.mVelocityTargetTerry3Near : h.mVelocityTargetTerry3);
        return true;
    }
    default:
        return false;
    }
}

// One stock update first eases speed v, then advances the path target q
// along the chosen segment, then chases q with the hull p. Split the three
// coupled recurrences together. With b=1-sqrt(1-rate), two half updates
// p += b*(q-p) + k*v reproduce p += rate*(q+v-p) for constant speed.
// Solve the residual coefficient separately for a capped or eased ramp.
static inline float follower(float rate, float v, float goal, bool capped) {
    const float b = t60_ratio(rate, .5f), r = 1.f - b;
    const float k = (rate - .5f*b) / (1.f + r);
    if (capped) {
        const float dv = goal > v ? 2.f : -2.f;
        return k*v + dv*(rate - .375f*b - .5f*k)/(1.f + r);
    }
    const float s = __builtin_sqrtf(.9f);
    return k*goal + (v-goal) * (.9f * (rate - b/(1.f+s)) / (r+s));
}

static inline void raftTravel(daObj_Ikada_c* a, float goal) {
    auto* path = a->mpPath.get();
    const int i = a->mCurPathPoint;
    if (i < 0 || i >= path->m_num || !path->m_points) return;
    const int j = i+1 < path->m_num ? i+1 : 0;
    auto* points = path->m_points.get();
    auto& q = a->mPathPosTarget;
    auto& p = a->current.pos;
    const float v = a->speedF;
    const bool capped = __builtin_fabsf(goal - v) >= 20.f;
    const float half = ease(v, goal, .1f, 2.f);
    const float travel = capped ? v*.5f + (half-v)*.75f :
        goal*.5f + (v-goal)*(.9f / (1.f + __builtin_sqrtf(.9f)));
    cLib_addCalc2(&a->speedF, goal, .1f, 2.f);
    const float end = a->speedF;
    gabi::Local<cXyz> direction, dest, next;
    dest->copy(points[j].m_position);
    dest->y = p.y;
    next->copy(q);
    ikadaApi_subtractVector(dest.get(), direction.get(), &points[i].m_position);
    direction->y = 0.f;
    if (ikadaApi_cXyz_normalizeRS(direction.get())) {
        const s16 heading = a->current.angle.y;
        const s16 angle = ikadaApi_cM_atan2s(direction->x, direction->z);
        const u16 diff = ikadaApi_cLib_addCalcAngleS(&a->current.angle.y, angle, 8, 0x200, 8);
        a->current.angle.y = turn(heading, a->current.angle.y);
        ikadaApi_cLib_chasePosXZ(next.get(), dest.get(), end * __builtin_fabsf(cM_scos(diff)));
    }
    const float rate = REG_F(12, 0) + .01f;
    const float x = p.x, z = p.z, dx = f32(next->x) - x, dz = f32(next->z) - z;
    ikadaApi_cLib_addCalcPosXZ2(&p, next.get(), rate, end);
    if (end != 0.f && goal != 0.f) {
        const s16 yaw = a->shape_angle.y;
        cLib_addCalcAngleS2(&a->shape_angle.y, ikadaApi_cLib_targetAngleY(&p, next.get()), 8, 0x100);
        a->shape_angle.y = turn(yaw, a->shape_angle.y);
    }
    if (end > 0.f && (p.x != x || p.z != z)) {
        if ((dx*dx + dz*dz)*rate*rate > end*end) {
            p.x = x + (f32(p.x)-x)*(travel/end);
            p.z = z + (f32(p.z)-z)*(travel/end);
        } else {
            const float b = t60_ratio(rate, .5f);
            const float k = follower(rate, v, goal, capped)/end;
            p.x = x + (b*(f32(q.x)-x) + k*(f32(next->x)-q.x));
            p.z = z + (b*(f32(q.z)-z) + k*(f32(next->z)-q.z));
        }
    }
    a->speedF = half;
}

static inline void raftMidpoint(daObj_Ikada_c* a, const daObj_Ikada_HIO_c& h) {
    const s16 timer = a->mWaveAnimTimer;
    const float water = REG_F(8, 5) + (a->mCurMode == 10 && a->speedF > 1.f ? 20.f : 5.f);
    const float height = ease(a->mHDWaterOffset, water, .1f, 1.f);
    float target;
    if (raftTarget(a, h, target))
        raftTravel(a, target);
    a->mWaveAnimTimer = s16(timer + (REG_S(8, 4) + 0x200) / 2);
    a->current.pos.y = ikadaApi_getWaterY(&a->current.pos, &a->mObjAcch) +
        cM_ssin(a->mWaveAnimTimer) * height;

    // dLib_waveRot samples four sea heights and advances phases by 400/430.
    // Offset its private sample so the trigonometry uses the true half phase.
    auto& wave = a->mWave;
    gabi::Local<IkadaWave> mid;
    mid->mAngX = wave.mAngX;
    mid->mAngZ = wave.mAngZ;
    mid->mAnimX = s16(wave.mAnimX - 200);
    mid->mAnimZ = s16(wave.mAnimZ - 215);
    ikadaApi_dLib_waveRot(&a->current.pos, mid.get(), 0.f);
    const s16 x = wave.mRotX, z = wave.mRotZ;
    wave.mRotX = s16(mid->mRotX - s16(mid->mAngX - wave.mAngX)/2);
    wave.mRotZ = s16(mid->mRotZ - s16(mid->mAngZ - wave.mAngZ)/2);
    const s16 pitch = a->mHDPitch, roll = a->mHDRoll, rock = a->mLinkRideRockAmpl;
    const u8 motion = a->mHDMotionMode;
    a->setDeckMtx(true);
    wave.mRotX = x;
    wave.mRotZ = z;
    a->mHDPitch = pitch;
    a->mHDRoll = roll;
    a->mLinkRideRockAmpl = rock;
    a->mHDMotionMode = motion;
    a->mWaveAnimTimer = timer;
    // The salvage crane reads the last full joint pose for its rope anchor.
    // Its hull and child placements use mMtx independently of that skeleton.
    if (a->mType != 4) a->mpModel->calc();
    ikadaApi_dBgW_Move(u32(a->mpBgW.v));
    // Occupancy must be renewed by the following Acch pass, in either order.
    a->mbIsLinkRiding = 0;
}
} // namespace fork60::deck
