// FORK: follow an embedded arrow's tip through the transform between
// contact and resolution, then between successive physical samples.
#pragma once
#include "d/fork_passengers.h"

namespace hybridArrow {
inline void carry(daArrow_c* a, void* poly) {
    dBgS_MoveBgTransPos(dComIfG_Bgsp(), poly, true, &a->mImpactPos,
                        &a->current.angle, &a->shape_angle);
    // Shake rebuilds orientation from mHitAngle on the next execute.
    a->mHitAngle.y = a->shape_angle.y;
    const float xCos = cM_scos(a->shape_angle.x);
    a->current.pos.x = gabi::fnmsubs(50.f * cM_ssin(a->shape_angle.y), xCos, a->mImpactPos.x);
    a->current.pos.y = gabi::fmadds(50.f, cM_ssin(a->shape_angle.x), a->mImpactPos.y);
    a->current.pos.z = gabi::fnmsubs(50.f * cM_scos(a->shape_angle.y), xCos, a->mImpactPos.z);
}
inline bool follow(daArrow_c* a) {
    if (!hybridProjectile::split()) return false;
    void* poly = static_cast<cBgS_PolyInfo*>(&a->mLinChk);
    if (!cBgS_ChkPolySafe(dComIfG_Bgsp(), poly) || !dBgS_ChkMoveBG(dComIfG_Bgsp(), poly))
        return false;
    carry(a, poly);
    return true;
}
}
