// FORK: private to d_bg_s. A mesh has one old matrix, but a rider may
// execute before its carrier, or miss a midpoint entirely.
#pragma once
#include "d/actor/fork_lift_carrier.h"

namespace fork60::passengers {
struct Motion {
    struct Sample {
        u32 rider, process, poly, actor, id, mesh, slot, stamp, attachment;
        s16 yaw;
        bool closing;
        float matrix[3][4];
    } samples[256]{};
    u32 probeActor = 0, probePoly = 0, probeStamp = 0;

    // Bound the lookup on the common path (an unrelated floor).
    static u32 bucket(u32 poly) { return (poly * 2654435761u) >> 24; }

    // Acch corrects its own current position before GroundCheck calls
    // RideCallBack. A custom attachment need not follow this convention.
    void probe(u32 poly, u32 pos) {
        const u32 actor = wwhd_t60_exec_proc;
        if (actor && pos == actor + 0x314) {
            probeActor = actor;
            probePoly = poly;
            probeStamp = t60_step_counter();
        }
    }
    void reset(u32 slot) {
        for (auto& s : samples)
            if (s.slot == slot)
                s.rider = 0;
    }
    template<class Mesh>
    bool board(u32 actor, u32 id, Mesh* bg, u32 rider, u32 poly) {
        if (rider != wwhd_t60_exec_proc || rider != probeActor || poly != probePoly ||
            t60_step_counter() != probeStamp)
            return false;
        return remember(actor, id, bg, rider, poly, 0);
    }
    template<class Mesh>
    static bool rigid(u32 actor, Mesh* bg) {
        if (!actor || !bg || !bg->pm_base || (bg->m_flags & 0x81) != 1)
            return false;
        const s16 profile = gabi::load<s16>(actor + 0x0E);
        // Mflft / Klft use Trans. Ilift uses TypicalRotY. All three
        // publish a physical mesh before the original decision boundary.
        if (!lift::physicalProfile(profile) && !lift::supported(actor))
            return false;
        // Only the three rigid correction routines in d_bg_s. In particular,
        // a deforming background cannot be recovered from a matrix.
        const u32 fn = bg->m_crr_func;
        return fn == 0x024EE658 || fn == 0x024EE708 || fn == 0x024EE76C;
    }
    void release(u32 rider, u32 poly, u32 pos) {
        for (u32 n = 0; n < 8; ++n) {
            auto& s = samples[(bucket(poly) + n) & 255];
            if (s.rider == rider && s.poly == poly && s.attachment == pos)
                s.rider = 0;
        }
    }
    template<class Mesh>
    bool remember(u32 actor, u32 id, Mesh* bg, u32 rider, u32 poly, u32 attachment) {
        const u32 stamp = t60_step_counter();
        if (!rider || !rigid(actor, bg)) return false;
        Sample* free = nullptr;
        for (u32 n = 0; n < 8; ++n) {
            auto& s = samples[(bucket(poly) + n) & 255];
            if (s.rider == rider && s.poly == poly && s.attachment == attachment) {
                free = &s;
                break;
            }
            if (!free && (!s.rider || stamp - s.stamp > 2))
                free = &s;
        }
        if (!free)
            return false;
        auto& s = *free;
        s.rider = rider;
        s.process = gabi::load<u32>(rider + 4);
        s.poly = poly;
        s.attachment = attachment;
        s.actor = actor;
        s.id = id;
        s.mesh = gabi::ea(bg);
        s.slot = bg->m_id;
        s.stamp = stamp;
        s.closing = t60::tick30();
        s.yaw = gabi::load<s16>(actor + 0x32A);
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 4; ++j)
                s.matrix[i][j] = bg->mCurMtx.m[i][j];
        return true;
    }

    const Sample* previous(u32 actor, u32 id, u32 mesh, u32 slot, u32 poly, u32 pos,
                           bool attached = false) const {
        const u32 rider = wwhd_t60_exec_proc;
        if (!rider || (!attached && pos != rider + 0x314 && pos != rider + 0x300))
            return nullptr;
        for (u32 n = 0; n < 8; ++n) {
            const auto& s = samples[(bucket(poly) + n) & 255];
            if (s.rider != rider || s.poly != poly || s.actor != actor ||
                s.id != id || s.mesh != mesh || s.slot != slot || s.attachment != (attached ? pos : 0))
                continue;
            const u32 age = t60_step_counter() - s.stamp;
            if (((attached && age == 0) || age == 1 || (age == 2 && s.closing && t60::tick30())) &&
                s.process == gabi::load<u32>(rider + 4))
                return &s;
        }
        return nullptr;
    }

    // Supply the rider's starting transform only to the original correction
    // callback. Preserve the mesh's own history for all subsequent callers.
    template<class Mesh, class Apply>
    static void correct(const Sample& s, Mesh* bg, Apply apply) {
        float saved[3][4];
        const s16 diff = bg->m_diff_shape_angle_y;
        const s16 yaw = s16(gabi::load<s16>(s.actor + 0x32A) - s.yaw);
        bool moved = yaw != 0;
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 4; ++j) {
                saved[i][j] = bg->mOldMtx.m[i][j];
                moved |= s.matrix[i][j] != bg->mCurMtx.m[i][j];
                bg->mOldMtx.m[i][j] = s.matrix[i][j];
            }
        bg->m_diff_shape_angle_y = yaw;
        if (moved)
            apply();
        bg->m_diff_shape_angle_y = diff;
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 4; ++j)
                bg->mOldMtx.m[i][j] = saved[i][j];
    }
};
} // namespace fork60::passengers
