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
    if (p == 100 + 0x0E || p == 200 + 0x0E) return 0x7B;
    if (p == 100 + 0x32A || p == 200 + 0x32A) return yaw;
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

static void rigidCarry() {
    using fork60::passengers::Motion;
    Motion motion;
    Mesh mesh;
    constexpr u32 rider = 1000, poly = 1010;
    wwhd_t60_exec_proc = rider;
    wwhd_t60_step_counter = 20;
    yaw = 0;
    mesh.mCurMtx = {{{1,0,0,3}, {0,1,0,0}, {0,0,1,4}}};
    mesh.mOldMtx = {{{1,0,0,8}, {0,1,0,0}, {0,0,1,9}}};

    // A custom probe, a static mesh, and an expired probe must not attach.
    motion.probe(poly, rider + 0x318);
    assert(!motion.board(100, 1, &mesh, rider, poly));
    motion.probe(poly, rider + 0x314);
    mesh.m_flags = 0;
    assert(!motion.board(100, 1, &mesh, rider, poly));
    mesh.m_flags = 1;
    ++wwhd_t60_step_counter;
    assert(!motion.board(100, 1, &mesh, rider, poly));
    motion.probe(poly, rider + 0x314);
    assert(motion.board(100, 1, &mesh, rider, poly));
    ++wwhd_t60_step_counter;
    const auto previous = [&](u32 pos) {
        return motion.previous(100, 1, mesh.address, mesh.m_id, poly, pos);
    };
    assert(!previous(rider + 0x318));
    const auto* sample = previous(rider + 0x314);
    assert(sample);

    int calls = 0;
    motion.correct(*sample, &mesh, [&] { ++calls; });
    assert(calls == 0 && mesh.mOldMtx.m[0][3] == 8 && mesh.m_diff_shape_angle_y == 3);

    // Local point (2, 3) on the XZ plane. A +90 degree turn about the
    // fixture origin and a translation to (7, 14) put it at (4, 16).
    mesh.mCurMtx = {{{0,0,-1,7}, {0,1,0,0}, {1,0,0,14}}};
    yaw = 16384;
    float x = 5, z = 7;
    motion.correct(*sample, &mesh, [&] {
        ++calls;
        const auto& from = mesh.mOldMtx.m;
        const auto& to = mesh.mCurMtx.m;
        const float dx = x - from[0][3], dz = z - from[2][3];
        const float localX = from[0][0] * dx + from[2][0] * dz;
        const float localZ = from[0][2] * dx + from[2][2] * dz;
        x = to[0][0] * localX + to[0][2] * localZ + to[0][3];
        z = to[2][0] * localX + to[2][2] * localZ + to[2][3];
        assert(mesh.m_diff_shape_angle_y == 16384);
    });
    assert(calls == 1 && x == 4 && z == 16);
    assert(mesh.mOldMtx.m[0][3] == 8 && mesh.mOldMtx.m[2][3] == 9 && mesh.m_diff_shape_angle_y == 3);
}

// Two independent translated surfaces, one rider. A confirmed transfer
// supersedes the old sample even if that mesh moves again before correction.
static void transfer(bool atClose) {
    fork60::passengers::Motion motion;
    Mesh a, b;
    b.address=73;
    b.m_id=6;
    a.mCurMtx = b.mCurMtx = {{{1,0,0,0},{0,1,0,0},{0,0,1,0}}};
    constexpr u32 rider=1000, poly=1010;
    wwhd_t60_exec_proc=rider;
    wwhd_t60_step_counter=40;
    wwhd_t60_tick30=atClose;
    yaw=0;
    auto board = [&](Mesh& m, u32 id) {
        motion.probe(poly,rider+0x314);
        assert(motion.board(&m==&a ? 100 : 200,id,&m,rider,poly));
    };
    auto prior = [&](Mesh& m, u32 id) {
        return motion.previous(&m==&a ? 100 : 200,id,m.address,m.m_id,poly,rider+0x314);
    };
    auto step = [&] {
        ++wwhd_t60_step_counter;
        wwhd_t60_tick30=!wwhd_t60_tick30;
        a.mCurMtx.m[0][3]+=4;
        b.mCurMtx.m[0][3]-=2;
    };
    float x=10;
    auto carry = [&](Mesh& m,u32 id) {
        const auto* from=prior(m,id);
        assert(from);
        motion.correct(*from,&m,[&] { x+=m.mCurMtx.m[0][3]-m.mOldMtx.m[0][3]; });
    };
    board(a,1);
    step();
    carry(a,1);
    assert(x==14);
    board(b,2);
    step();
    assert(!prior(a,1) && !prior(b,1));
    carry(b,2);
    assert(x==12);
    // No further ground contact. Wait beyond even a whole rider's
    // two-step window, then reboard without inheriting missed travel.
    step();
    step();
    assert(!prior(b,2));
    board(a,1);
    step();
    carry(a,1);
    assert(x==16);
}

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
    rigidCarry();
    transfer(false);
    transfer(true);
    std::puts("Carrier fixtures passed: holds, transfers, rigid carry, wrapped yaw and stale samples");
}
