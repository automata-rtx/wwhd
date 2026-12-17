// A slow actor supplies one physical observation for two adjacent reads.
// Only extend it while the same live weight still occupies that position.
#pragma once
namespace hybridPuzzle {
struct Rider {
    fopAc_ac_c* actor;
    unsigned id, step;
    int profile, room;
    float x, y, z;
    unsigned mode;
    bool boots;

    void record(fopAc_ac_c* a, unsigned riding, bool heavy) {
        actor = a;
        id = a->mBsPcId;
        step = t60_step_counter();
        profile = a->mProfName;
        room = a->current.roomNo;
        x = a->current.pos.x;
        y = a->current.pos.y;
        z = a->current.pos.z;
        mode = riding;
        boots = heavy;
    }
    bool valid(unsigned age) const {
        if (!actor || t60_step_counter() - step != age || fopAcM_SearchByID(id) != actor)
            return false;
        return actor->mBsPcId == id && actor->mProfName == profile &&
               (actor->actor_status & 0x400) && actor->current.roomNo == room &&
               actor->current.pos.x == x && actor->current.pos.y == y && actor->current.pos.z == z;
    }
};
}
