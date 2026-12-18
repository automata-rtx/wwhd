// Host history for the saved-vertex worlds. Keep the old triangle, not
// a cached point: the rider can also walk before Acch asks for correction.
#pragma once
#include <cmath>
#include <cstring>

namespace fork60::passengers {
struct Triangle {
    using Bytes = unsigned char* (*)(u32);
    struct Vertex { unsigned char data[12]; };
    u32 table, index, back, vertex[3];
    Vertex point[3];

    // dBgWSv and Sk2::dBgWDeform share the saved table at +0xC0.
    // The bridge collapses unused planks and parks a broken mesh at y=10000.
    static bool owner(s16 profile, u32 actor, u32 mesh) {
        // bwdg_class::mpBgW, dBgWHf. Its saved vertices use dBgWSv
        // correction, with a fixed XZ grid and a changing Y coordinate.
        if (profile == 0xdb)
            return gabi::load<u32>(actor + 0x3dc) == mesh &&
                   gabi::load<u32>(mesh + 4) == 0x10044560;
        if (profile == 0x59)
            return gabi::load<u32>(actor + 0x550) == mesh && gabi::load<s16>(actor + 0x3b4) < 4 &&
                   gabi::load<u32>(mesh + 4) == 0x100445D0;
        return profile == 0x66 && gabi::load<u32>(actor + 0x438) == mesh &&
               gabi::load<u32>(mesh + 4) == 0x1003CF54;
    }
    bool read(Bytes bytes, s16 profile, u32 actor, u32 id, u32 mesh, u32 poly) {
        if (!owner(profile, actor, mesh) || gabi::load<u32>(actor + 4) != id ||
            (gabi::load<unsigned char>(mesh + 0x6c) & 0x83) != 3 ||
            (gabi::load<u32>(mesh + 0xbc) & 1) || gabi::load<u32>(poly + 4) != mesh ||
            gabi::load<u32>(poly + 8) != id || gabi::load<unsigned short>(poly + 2) != gabi::load<u32>(mesh))
            return false;
        const u32 data = gabi::load<u32>(mesh + 0x94);
        const u32 current = gabi::load<u32>(mesh + 0x90);
        back = gabi::load<u32>(mesh + 0xc0);
        index = gabi::load<unsigned short>(poly);
        if (!data || !current || !back || current == back || index == 0xffff ||
            int(index) >= gabi::load<int>(data + 8))
            return false;
        table = gabi::load<u32>(data + 12);
        if (!table) return false;
        const int count = gabi::load<int>(data);
        double x[3], z[3];
        for (int i = 0; i < 3; ++i) {
            const u32 v = gabi::load<unsigned short>(table + index * 10 + 2 * i);
            if (int(v) >= count || (profile == 0x59 && int(v / 4) >= gabi::load<signed char>(actor + 0x545)))
                return false;
            vertex[i] = v;
            const u32 p = current + v * 12;
            x[i] = gabi::load<float>(p);
            z[i] = gabi::load<float>(p + 8);
            if (!std::isfinite(x[i]) || !std::isfinite(z[i]) || !std::isfinite(gabi::load<float>(p + 4)))
                return false;
            std::memcpy(point[i].data, bytes(p), 12);
        }
        // Native CrrPosWork / TransPosWork solve in the XZ projection.
        return (x[1]-x[0]) * (z[2]-z[0]) != (x[2]-x[0]) * (z[1]-z[0]);
    }
    bool sameFace(const Triangle& next) const {
        return table == next.table && index == next.index && back == next.back &&
               std::memcmp(vertex, next.vertex, sizeof vertex) == 0;
    }
    template<class Apply>
    void correct(Bytes bytes, const Triangle& next, Apply apply) const {
        if (!std::memcmp(point, next.point, sizeof point)) return;
        // The checked virtuals only read these three back vertices. Retain
        // their original PPC rounding, cyclic retry and distinct Y policies.
        Vertex saved[3];
        for (int i = 0; i < 3; ++i) {
            auto* dest = bytes(back + vertex[i] * 12);
            std::memcpy(saved[i].data, dest, 12);
            std::memcpy(dest, point[i].data, 12);
        }
        apply();
        for (int i = 0; i < 3; ++i)
            std::memcpy(bytes(back + vertex[i] * 12), saved[i].data, 12);
    }
};
} // namespace fork60::passengers
