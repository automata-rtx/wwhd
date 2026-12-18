// FORK: BITA and DR2 leave their collision in the world between script
// updates. Verify the installed transform before allowing a second rider step.
#pragma once
#include "d/actor/fork_surface_rate.h"

namespace fork60::gohma {
inline bool paired() { return mode() == 1 && t60::steps() == 2; }

// d_bg_s.cpp BgSystemHD::dBgW. The actor headers expose only the id.
inline bool installed(dBgW* mesh, const Mtx34& base) {
    if (!mesh || !mesh->ChkUsed()) return false;
    const u32 w = gabi::ea(mesh);
    if (gabi::load<u32>(w + 8) != gabi::ea(&base) ||
        gabi::load<u8>(w + 0x6c) != 1 ||
        gabi::load<u32>(w + 0xa8) != 0x024ee658) return false;
    const Mtx34& current = *gabi::at<Mtx34>(w + 0x3c);
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 4; ++j)
            if (current.m[i][j] != base.m[i][j]) return false;
    return true;
}

template<class Board>
inline void board(Board* a, bool removing = false) {
    if (mode() != 1) return;
    const auto& m = a->mMtx.m;
    // Create only initializes the model. The first closing execute copies
    // the actual board transform. Neither variant moves while burning.
    const bool live = paired() && !removing &&
        (m[0][0] != 0.f || m[2][0] != 0.f) &&
        m[0][3] == a->current.pos.x && m[1][3] == a->current.pos.y &&
        m[2][3] == a->current.pos.z && installed(a->mpBgW, a->mMtx);
    surface_rate::publish(gabi::ea(a), live);
}

template<class Dragon>
inline void floor(Dragon* a) {
    if (mode() != 1) return;
    const bool broken = a->mFloorBroken != 0;
    const auto& base = broken ? a->mBrokenFloorMtx : a->mFloorMtx;
    dBgW* mesh = broken ? a->mpBgW2.get() : a->mpBgW1.get();
    const bool live = paired() && base.m[1][3] == 0.f && base.m[1][1] > 0.f &&
                      installed(mesh, base);
    surface_rate::publish(gabi::ea(a), live);
}
} // namespace fork60::gohma
