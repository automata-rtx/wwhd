// Standalone: clang++ -std=c++17 -Iwwhd_src/include -Itools/verify/include tools/verify/hybrid_carrier_motion_test.cpp
#include <cassert>
#include <cstdio>
#include <initializer_list>
#define GABI_GAME_BUILD 1
#define GABI_T60 1
#include "d/fork_passengers.h"
using u32 = unsigned;
using s16 = short;
extern "C" {
u32 wwhd_t60_step_counter = ~1u, wwhd_t60_tick30 = 1, wwhd_t60_exec_proc = 1000;
}
static s16 yaw = 32760;
static unsigned riderId = 20;
namespace gabi {
template<class T> T load(unsigned p) {
    if (p == 100 + 0x0E) return 0x7B;
    if (p == 100 + 0x32A) return yaw;
    assert(p == 1004 || p == 2004);
    return riderId;
}
template<class T> unsigned ea(T* p) { return p->address; }
}
#include "d/fork_passenger_motion.h"
struct Mesh {
    u32 address = 72, m_id = 5, pm_base = 1, m_flags = 1, m_crr_func = 0x024EE708;
    s16 m_diff_shape_angle_y = 3;
    struct Matrix { float m[3][4]{}; } mCurMtx, mOldMtx;
};
int main() {
    using namespace fork60::passengers;
    History history;
    history.board(100, 1, 1000, 20, ~0u);
    assert(history.riding(100, 1, 1000, 20, 0));
    assert(!history.riding(101, 1, 1000, 20, 0));
    assert(!history.riding(100, 2, 1000, 20, 0));
    assert(!history.riding(100, 1, 1000, 21, 0));
    history.board(100, 1, 1000, 20, 0);
    history.board(200, 2, 1000, 20, 0);
    assert(!history.riding(100, 1, 1000, 20, 1));
    assert(history.riding(200, 2, 1000, 20, 1));
    assert(!history.riding(200, 2, 1000, 20, 2));
    Motion motion;
    Mesh mesh;
    auto board = [&](u32 rider) {
        wwhd_t60_exec_proc = rider;
        motion.probe(rider + 10, rider + 0x314);
        return motion.board(100, 1, &mesh, rider, rider + 10);
    };
    auto prior = [&](u32 rider, u32 slot = 5) {
        wwhd_t60_exec_proc = rider;
        return motion.previous(100, 1, mesh.address, slot, rider + 10, rider + 0x314);
    };
    assert(!motion.board(100, 1, &mesh, 1000, 1010));
    mesh.mCurMtx.m[0][3] = 8;
    mesh.mCurMtx.m[0][0] = 1;
    assert(board(1000) && board(2000));
    ++wwhd_t60_step_counter;
    wwhd_t60_tick30 = 0;
    mesh.mCurMtx.m[0][3] = 13;
    yaw = 32766;
    assert(prior(1000) && board(2000));
    mesh.mOldMtx = mesh.mCurMtx;
    mesh.mCurMtx.m[0][3] = 16;
    mesh.mCurMtx.m[0][0] = 0;
    yaw = -32766;
    ++wwhd_t60_step_counter;
    wwhd_t60_tick30 = 1;
    int calls = 0;
    for (u32 rider : {1000u, 2000u}) {
        const auto* s = prior(rider);
        assert(s);
        motion.correct(*s, &mesh, [&] {
            ++calls;
            assert(mesh.mCurMtx.m[0][3] - mesh.mOldMtx.m[0][3] == (rider == 1000 ? 8 : 3));
            assert(mesh.m_diff_shape_angle_y == (rider == 1000 ? 10 : 4));
            assert(mesh.mOldMtx.m[0][0] == 1);
        });
        assert(mesh.mOldMtx.m[0][3] == 13 && mesh.m_diff_shape_angle_y == 3);
    }
    assert(calls == 2 && !prior(1000, 6));
    ++riderId;
    assert(!prior(1000));
    --riderId;
    mesh.address++;
    assert(!prior(1000));
    mesh.address--;
    motion.reset(5);
    assert(!prior(1000));
    assert(board(1000));
    wwhd_t60_step_counter += 3;
    assert(!prior(1000));
    mesh.m_crr_func = 0;
    assert(!board(1000));
    std::puts("PASS scoped holds, transfers, wrap, mixed rates, matrix and yaw recovery, stale samples");
}
