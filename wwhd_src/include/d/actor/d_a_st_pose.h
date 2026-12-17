// FORK: sample the callback-free body morph created by Stalfos::createHeap.
// Included in Stalfos::hybrid after Motion. Model calc evaluates the HD
// animation and joint hierarchy. Never run play, audio or the action here.
#pragma once
template<unsigned Size> struct Saved {
    unsigned char bytes[Size];
    void take(unsigned addr) { __builtin_memcpy(bytes, gabi::at<void>(addr), Size); }
    void put(unsigned addr) const { __builtin_memcpy(gabi::at<void>(addr), bytes, Size); }
};

struct Pose {
    static constexpr unsigned count = ST_JNT_ASIR_e + 1;
    Saved<48> world[count];
    Point origin, middle;
    short turn;
    bool calculated;

    void sample(st_class* a, const Motion& m, short endYaw, short spin = 0) {
        calculated = false;
        origin = m.start;
        middle = m.middle;
        const unsigned o = gabi::ea(a->mpMorf.get());
        auto& anim = stMorf(o);
        const unsigned model = anim.mpModel.v.get();
        const unsigned ref = stModel(model).mpNodeData.v.get();
        const unsigned matrices = stNodeData(ref).mpAnmMtx.v.get();
        const float dt = t60_set_dt(1.f);
        const short facing = a->shape_angle.y;
        cLib_addCalcAngleS2(&a->shape_angle.y, endYaw, 2, 0x1000);
        turn = short(short(a->shape_angle.y - facing) / 2 + spin);
        a->shape_angle.y = facing;
        t60_set_dt(dt);
        // m_Do_ext_morf2_calc.h Morf, Reference, Joints and Record.
        // Refuse unrelated rigs or a callback with gameplay side effects.
        const unsigned clip = anim.mpAnm, rig = word(ref);
        if (!clip || !rig || gabi::load<u16>(rig + 8) != count ||
            word(o + 0xc0) || word(o + 0xc4)) return;
        const unsigned transforms = word(o + 0xa8), quats = word(o + 0xac);
        const unsigned records = word(o + 0x78), control = word(o + 4);
        const unsigned data = word(model + 0xac);
        const unsigned root = data ? word(data + 8) : 0;
        if (!transforms || !quats || !records || !control || !root || !matrices) return;
        Saved<0xc8> morph;
        Saved<60> base;
        Saved<0x34> reference;
        Saved<32 * count> info;
        Saved<16 * count> rotations;
        Saved<56 * count> buffer;
        Saved<48 * count> previous, local;
        const unsigned localMatrices = word(o + 0x30);
        Saved<24> controller;
        morph.take(o);
        base.take(model + 0xbc);
        reference.take(ref);
        info.take(transforms);
        rotations.take(quats);
        buffer.take(records);
        previous.take(matrices);
        if (localMatrices) local.take(localMatrices);
        controller.take(control);
        const unsigned oldFrame = word(clip), oldCalc = word(root + 0x14);
        const unsigned oldCurrent = word(0x104b4628);
        // FrameCtrl::update owns looping, clamping and reverse playback.
        // Already scaled here. dt 1 keeps midpoint data out of the engine's
        // running morph blend history and the closing frame's snap.
        t60_set_dt(1.f);
        anim.mRate *= .5f;
        callWithLinkage<void>(0x027F2FC4, at<void>(o + 0x98));
        auto& cur = *at<be<float>>(o + 0xb0);
        if (cur < 1.f) {
            *at<be<float>>(o + 0xb4) = float(cur);
            const float next = cur + .5f * gabi::load<float>(o + 0xb8);
            cur = next > 1.f ? 1.f : next;
        }
        mDoMtx_YrotS(stCalcMatrix().get(), short(facing + a->mSpinAngleY + turn));
        auto& mat = *stCalcMatrix().get();
        mat.m[0][3] = middle.x;
        mat.m[1][3] = middle.y;
        mat.m[2][3] = middle.z;
        copy_model_matrix(model, gabi::ea(&mat));
        stModel(model).mBaseScale.copy(a->scale);
        mDoExt_McaMorf_calc(a->mpMorf.get());
        for (unsigned i = 0; i < count; ++i) world[i].take(matrices + 48*i);
        previous.put(matrices);
        if (localMatrices) local.put(localMatrices);
        buffer.put(records);
        rotations.put(quats);
        info.put(transforms);
        controller.put(control);
        reference.put(ref);
        base.put(model + 0xbc);
        morph.put(o);
        gabi::store<unsigned>(clip, oldFrame);
        gabi::store<unsigned>(root + 0x14, oldCalc);
        gabi::store<unsigned>(0x104b4628, oldCurrent);
        t60_set_dt(dt);
        calculated = true;
    }

    void joint(st_class* a, unsigned index) const {
        if (calculated) {
            world[index].put(stCalcMatrix().v.get());
            return;
        }
        // Static pose. Rotate the whole basis and translate about the root.
        joint_matrix(a, index);
        auto& b = *stCalcMatrix().get();
        const float sn = turn ? angle_sine(turn) : 0.f;
        const float cs = turn ? angle_cosine(turn) : 1.f;
        for (int i = 0; i < 4; ++i) {
            const float x = b.m[0][i] - (i == 3 ? origin.x : 0.f);
            const float z = b.m[2][i] - (i == 3 ? origin.z : 0.f);
            b.m[0][i] = cs*x + sn*z + (i == 3 ? middle.x : 0.f);
            b.m[2][i] = cs*z - sn*x + (i == 3 ? middle.z : 0.f);
        }
        b.m[1][3] += middle.y - origin.y;
    }
};
