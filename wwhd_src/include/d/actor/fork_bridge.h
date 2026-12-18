// FORK: private to d_a_bridge_exec. The controls form a nonlinear chain.
// Resolve the endpoint from the original seed at each sample. Never feed
// the midpoint back through both 75-unit constraint passes as a new frame.
#pragma once

namespace hybridBridge {
struct Point {
    float x, y, z;
    void read(const cXyz& v) { x = v.x; y = v.y; z = v.z; }
    void write(cXyz& v) const { v.x = x; v.y = y; v.z = z; }
};
struct Seed {
    Point control, position;
    s16 pitch, yaw, roll, ride, cut;
    float sag, droop;
    u8 groundHits;
    void read(const br_s& p) {
        control.read(p.mCtrlPos);
        position.read(p.mPosition);
        pitch = p.mRotation.x;
        yaw = p.mRotation.y;
        roll = p.mRotation.z;
        ride = p.mRideRoll;
        cut = p.mCutRoll;
        sag = p.mSagY;
        droop = p.mDroopY;
        groundHits = p.mGroundHitCount;
    }
    void restore(br_s& p) const {
        control.write(p.mCtrlPos);
        position.write(p.mPosition);
        p.mRotation.x = pitch;
        p.mRotation.y = yaw;
        p.mRotation.z = roll;
        p.mRideRoll = ride;
        p.mCutRoll = cut;
        p.mSagY = sag;
        p.mDroopY = droop;
        p.mGroundHitCount = groundHits;
    }
};

// Timers set by an intermediate contact count down on that same phase.
// A hit whose cooldown just fell below ten must wait the last half tick.
struct Rope {
    bool fireMid, hitMid;
    bool ready(int timer, bool mid) const {
        return timer < 9 || (timer == 9 && hitMid == mid);
    }
};
struct Frame {
    u32 id, mesh, stamp;
    int count, mode;
    bool pending;
    s16 waveH, waveV, phase;
    Seed seed[50];
    Rope clocks[50][2];

    void restore(bridge_class* b) {
        b->mWavePhaseH = waveH;
        b->mWavePhaseV = waveV;
        b->mAnmPhase = phase;
        for (int i = 0; i < count; ++i) seed[i].restore(b->mBr[i]);
        // Live input (ride sag/target, wave and swing power, rope flags,
        // hits and burns) belongs to the interval and remains untouched.
    }
};

inline Frame* begin(bridge_class* b, bool mid) {
    static std::unordered_map<u32, Frame> states;
    auto& f = states[gabi::ea(b)];
    const unsigned now = t60_step_counter();
    if (f.id != b->mBsPcId || f.mesh != gabi::ea(b->mpBgW.get()) ||
        f.count != b->mBrCount || f.stamp + 1 != now) {
        f = {};
        f.id = b->mBsPcId;
        f.mesh = gabi::ea(b->mpBgW.get());
        f.count = b->mBrCount;
    }
    f.stamp = now;
    if (!mid) {
        if (!f.pending || f.mode != b->mMoveProcMode) {
            f.pending = false;
            return nullptr;
        }
        f.restore(b);
    }
    f.pending = mid;
    return &f;
}

inline s16 halfAngle(s16 from, s16 to) { return s16(from + s16(to - from) / 2); }

inline void midpoint(Frame& f, bridge_class* b, fopAc_ac_c* player) {
    f.waveH = b->mWavePhaseH;
    f.waveV = b->mWavePhaseV;
    f.phase = b->mAnmPhase;
    f.mode = b->mMoveProcMode;
    const int last = f.count - 1;
    br_s* p = b->mBr;
    for (int i = 0; i <= last; ++i) f.seed[i].read(p[i]);

    const bool broken = f.mode >= 4;
    if (!broken) {
        bridge_move_normal(b, player, true);
    } else {
        // Mode 4's debris, sound and transition stay at the decision.
        if (f.mode == 4)
            for (int i = 0; i <= last; ++i) p[i].mDroopY = 0.f;
        copy_floats(&p[0].mCtrlPos, &b->home.pos);
        cut_control1(b,p);
        copy_floats(&p[last].mCtrlPos, &b->mEndPos);
        cut_control2(b,p);
        b->mAnmPhase = s16(f.phase + 4000);
    }
    b->mAnmPhase = halfAngle(f.phase,b->mAnmPhase);
    b->mWavePhaseH = halfAngle(f.waveH,b->mWavePhaseH);
    b->mWavePhaseV = halfAngle(f.waveV,b->mWavePhaseV);
    for (int i = 0; i <= last; ++i) {
        const Seed& s = f.seed[i];
        auto& a = p[i].mRotation;
        a.x = halfAngle(s.pitch,a.x);
        a.y = halfAngle(s.yaw,a.y);
        a.z = halfAngle(s.roll,a.z);
        p[i].mRideRoll = halfAngle(s.ride,p[i].mRideRoll);
        p[i].mCutRoll = halfAngle(s.cut,p[i].mCutRoll);
        p[i].mSagY = .5f * (s.sag + p[i].mSagY);
        p[i].mGroundHitCount = s.groundHits;
    }

    // Interpolate joint angles, then rebuild from the pinned end. A chord
    // between vertex positions would shorten every link during a turn.
    auto& end = p[last].mCtrlPos;
    const auto& start = f.seed[last].control;
    end.x = .5f * (start.x + end.x);
    end.y = .5f * (start.y + end.y);
    end.z = .5f * (start.z + end.z);
    gabi::Local<cXyz> axis, offset;
    axis->x = axis->y = 0.f;
    auto link = [&](int from, int to, float length) {
        axis->z = length;
        cMtx_YrotS(calc_mtx(),p[from].mRotation.y);
        cMtx_XrotM(calc_mtx(),p[from].mRotation.x);
        MtxPosition(axis,offset);
        PSVECAdd(&p[from].mCtrlPos,offset,&p[to].mCtrlPos);
    };
    const int split = broken ? int(b->mBreakBrNo) : 0;
    for (int i = last; i > split; --i) link(i,i-1,75.f);
    for (int i = 1; i < split; ++i) link(i-1,i,-75.f);

    // Apply the same end correction as bridge_move_normal, including
    // joined spans where only the leading subset has a collision surface.
    const auto& root = p[0].mCtrlPos;
    if (!broken) {
        copy_floats(&b->current.pos,&root);
        b->current.angle.x = p[0].mRotation.x;
        b->current.angle.y = p[0].mRotation.y;
    }
    for (int i = 0; i <= last; ++i) {
        auto& v = p[i].mPosition;
        const auto& c = p[i].mCtrlPos;
        const float k = broken ? 0.f : float(f.count - i) / f.count * .75f;
        v.x = gabi::fmadds(b->home.pos.x - root.x,k,c.x);
        v.y = gabi::fmadds(b->home.pos.y - root.y,k,c.y);
        v.z = gabi::fmadds(b->home.pos.z - root.z,k,c.z);
    }
}
} // namespace hybridBridge
