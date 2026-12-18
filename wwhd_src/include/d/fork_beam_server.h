// FORK: private to c_cc_s.cpp. Sample both sides after the actor line.
#pragma once
#include "d/fork_beam.h"
#include "d/fork_blade_server.h"
#include "d/actor/d_a_bpw_hybrid.h"

namespace fork60::beam {
// Temporary per-Move data, bounded by the 0x500 registrations in mpObj.
// A midpoint probe must leave the native attack's feedback geometry intact.
struct Face {
    unsigned target, restore;
    float normal[3];
    unsigned segment[9];
    static unsigned wordOffset(unsigned i) {
        // Six coordinates of cM3dGCps, then the attack vector.
        return i < 6 ? 0x118+4*i : 0x7c+4*(i-6);
    }
    void save(unsigned ray) {
        restore = ray;
        if (ray) for (unsigned i=0; i<9; ++i)
            segment[i] = gabi::load<unsigned>(ray+wordOffset(i));
    }
    void finish() {
        if (restore) for (unsigned i=0; i<9; ++i)
            gabi::store<unsigned>(restore+wordOffset(i),segment[i]);
        restore = 0;
    }
};
static Face faces[0x500];
static unsigned faceCount;

template<class Scene>
inline void prepare(Scene* scene) {
    faceCount = 0;
#if defined(GABI_GAME_BUILD) && GABI_T60
    if (!split()) return;
    // Avoid probing the player outside an active puzzle, or into another
    // collision space. Only the main scene owns these registered actors.
    if (!t60::tick30()) for (int i=0; i<scene->mObjCount; ++i) {
        auto* body = scene->mpObj[i].get();
        if (!body) continue;
        const auto src = blade::owner(body);
        if (!src.actor || gabi::load<unsigned>(src.actor+4) != src.process) continue;
        const short profile = gabi::load<short>(src.actor+14);
        if (profile == 0x110 || profile == 0x16f || profile == 0x1e || profile == 0x1d5 ||
            (profile == 0xd3 && gabi::ea(body)-src.actor == jalhalla::body)) {
            receiver();
            break;
        }
    }
    for (int i=0; i<scene->mObjCount; ++i) {
        auto* body = scene->mpObj[i].get();
        if (!body) continue;
        const auto src = blade::owner(body);
        if (!src.actor || gabi::load<unsigned>(src.actor+4) != src.process) continue;
        const unsigned target = gabi::ea(body), offset = target-src.actor;
        const short profile = gabi::load<short>(src.actor+14);
        if (profile == 0x110 && offset == 0x4a4) {
            wwhd_fork_room_light(src.actor);
            continue;
        }
        const bool link = profile == 0xa8 && offset == 0x79ec;
        if (!link && !(profile == 0x16f && offset == 0xaac)) continue;
        bool seen = false;
        for (unsigned j=0; j<faceCount; ++j) seen |= faces[j].target == target;
        if (seen) continue;
        Face& f = faces[faceCount++];
        f.target = target;
        f.normal[0] = f.normal[1] = f.normal[2] = 0.f;
        f.save(!t60::tick30() && (!link || t60_held(src.process)) ?
               src.actor+(link ? capsule : harp) : 0);
        if (link) wwhd_fork_link_light(src.actor,f.normal);
        else wwhd_fork_harp_light(src.actor,f.normal);
    }
#endif
}

inline bool front(unsigned ray, unsigned tri) {
    float dot = 0.f;
    for (unsigned i=0; i<12; i+=4)
        dot += gabi::load<float>(ray+0x7c+i) * gabi::load<float>(tri+0x118+i);
    return dot < 0.f;
}

// A back-facing second hit cannot erase the first valid reflection.
// Native AT/TG records, damage and callbacks still belong to the game.
inline void observe(unsigned ray, unsigned target, blade::Id lamp, short kind) {
    if (kind == 0xa8 || kind == 0x16f) {
        mark(target+1,lamp.process);
        for (unsigned i=0; i<faceCount; ++i) if (faces[i].target == target) {
            float dot = 0.f;
            for (unsigned j=0; j<3; ++j)
                dot += faces[i].normal[j]*gabi::load<float>(ray+0x7c+4*j);
            if (dot < 0.f) mark(target+9,lamp.process);
            break;
        }
    } else if (kind != 0x110 || front(ray,target)) {
        illuminate(lamp.actor,lamp.process);
    }
}
inline void accepted(cCcD_Obj* ray, cCcD_Obj* tg) {
    if (!split() || !(ray->mObjAt.mType & 0x800000)) return;
    const auto lamp = blade::owner(tg);
    if (!lamp.actor || gabi::load<unsigned>(lamp.actor+4) != lamp.process) return;
    const short kind = gabi::load<short>(lamp.actor+14);
    const unsigned target = gabi::ea(tg), field = target-lamp.actor;
    if (kind == 0xd3 && field == jalhalla::body && ray->mObjAt.mType == 0x800000)
        jalhalla::illuminate(target,lamp.process);
    if (!t60::tick30()) return;
    if ((kind == 0xa8 && field == 0x79ec) || (kind == 0x16f && field == 0xaac) ||
        kind == 0x110 || kind == 0x1e || (kind == 0x1d5 && field == 0x464))
        observe(gabi::ea(ray),target,lamp,kind);
}

template<class Scene, class Cross>
inline void sample(Scene* scene, Cross cross) {
    if (!blade::active() || t60::tick30()) return;
    for (int i = 0; i < scene->mObjCount; ++i) {
        auto* body = scene->mpObj[i].get();
        if (!body) continue;
        auto source = blade::owner(body);
        if (!source.actor) continue;
        const unsigned offset = gabi::ea(body)-source.actor;
        const short profile = gabi::load<short>(source.actor+14);
        unsigned shape;
        if (profile == 0xa8 && (offset == 0x765c || offset == 0x79ec)) {
            if ((offset == 0x79ec) != t60_held(source.process)) continue;
            shape = capsule;
        } else if (profile == 0x110 && offset == 0x4a4) shape = mirror;
        else if (profile == 0x16f && offset == 0xaac) shape = harp;
        else continue;
        const unsigned address = source.actor+shape;
        if (gabi::load<unsigned>(source.actor+4) != source.process ||
            !stamped(address+1,source.process)) continue;
        auto* ray = gabi::at<cCcD_Obj>(address);
        if (!blade::owner(ray).same(source) ||
            (shape == capsule && !t60_held(source.process) && !(ray->mObjAt.mSPrm & 1))) continue;
        for (int j = 0; j < scene->mObjCount; ++j) {
            auto* tri = scene->mpObj[j].get();
            if (!tri || !(tri->mObjTg.mSPrm & 1)) continue;
            auto lamp = blade::owner(tri);
            if (!lamp.actor || source.same(lamp) ||
                gabi::load<unsigned>(lamp.actor+4) != lamp.process) continue;
            const short kind = gabi::load<short>(lamp.actor+14);
            const unsigned target = gabi::ea(tri), field = target-lamp.actor;
            if (kind == 0xd3 && field == jalhalla::body) {
                // dCcS::ChkAtTgHitAfterCross consecutive-hit veto, without
                // mutating either party's APIDs or spending a callback.
                const unsigned flags = gabi::load<unsigned>(address+0x50);
                if ((flags & 1) && !(tri->mObjTg.mSPrm & 16) &&
                    gabi::load<unsigned>(gabi::ea(ray->mStts.get())+0x2c)==lamp.process) continue;
                if (!(flags & 4) && (gabi::load<unsigned>(target+0x94) & 2) &&
                    gabi::load<unsigned>(gabi::ea(tri->mStts.get())+0x34)==source.process) continue;
                if (ray->mObjAt.mType == 0x800000 &&
                    stamped(target+jalhalla::sample,lamp.process) &&
                    !(ray->mObjAt.mSPrm & cCcD_AtSPrm_NoTgHitInfSet_e) &&
                    !scene->ChkNoHitAtTg(ray,tri) &&
                    cross(ray,tri))
                    jalhalla::illuminate(target,lamp.process);
                continue;
            }
            const bool cylinder = (kind == 0xa8 && field == 0x79ec) ||
                                  (kind == 0x16f && field == 0xaac);
            if (!cylinder && kind != 0x1e && kind != 0x110 &&
                !(kind == 0x1d5 && field == 0x464)) continue;
            if ((ray->mObjAt.mSPrm & cCcD_AtSPrm_NoTgHitInfSet_e) ||
                scene->ChkNoHitAtTg(ray,tri) || !cross(ray,tri)) continue;
            observe(address,target,lamp,kind);
        }
    }
    for (unsigned i=0; i<faceCount; ++i) faces[i].finish();
}
} // namespace fork60::beam
