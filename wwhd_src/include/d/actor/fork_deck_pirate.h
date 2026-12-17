// FORK: private to the pirate ship unit.
#pragma once
namespace fork60::deck {
static inline bool attached(fopAc_ac_c* door, u32 id) {
    return door->mBsPcId == id && door->mProcName == fpcNm_KNOB00_e &&
           door->eventInfo.mCommand != dEvtCmd_INDEMO_e &&
           door->eventInfo.mCommand != dEvtCmd_INDOOR_e;
}

static inline void moveDoor(fopAc_ac_c* door) {
    // daKnob00_c::execute, getType2() == 1. Placement alone leaves the
    // old wall in the way. Don't run its action, event or registration.
    const u32 actor = gabi::ea(door);
    if ((u32(door->mParameters) >> 28) != 1 || !gabi::load<u32>(actor + 0x500))
        return;
    gabi::call(0x021A3434, door); // daKnob00_c::calcMtx
    const u32 mesh = gabi::load<u32>(actor + 0x594);
    if (mesh && gabi::load<u32>(mesh) < 256)
        gabi::call(0x024F43DC, gabi::at<dBgW>(mesh));
}

static inline void pirateMidpoint(Ship* ship, const daObjPirateShipHIO_c& hio) {
    // Follow dLib_pathMove's active segment without advancing the waypoint.
    auto* path = reinterpret_cast<path_layout::dPath*>(ship->mpPath.get());
    const int i = ship->mPathPntNo;
    if (i < 0 || i >= path->m_num || !path->m_points)
        return;
    auto* points = path->m_points.get();
    const int next = i + 1 < path->m_num ? i + 1 : 0;
    pirateChase(&ship->current.pos, &points[i].m_position, &points[next].m_position, ship, true);

    // Sway is speed-first, in signed angle units. Sample the sine at
    // half time, including acceleration across the rising/falling change.
    const s16 bob = ship->mSwayAngle, speed = ship->mSwaySpeed;
    const s16 target = u32(bob + 0x4000) >= 0x8001 ? hio.mSwaySpeedFalling : hio.mSwaySpeedRising;
    gabi::Local<be<s16>> end;
    *end = speed;
    cLib_addCalcAngleS2(end.get(), target, 0x10, 0x300);
    const s16 angle = s16(bob + (4 * speed + 3 * (s16(*end) - speed)) / 8);
    ship->current.pos.y = gabi::fmadds(f32(hio.mSwayHeight) + 10.f, cM_ssin(angle), f32(ship->home.pos.y));
    ship->setDeckMtx(true);
    pirateshipMoveBGExecute(ship);
}
} // namespace fork60::deck
