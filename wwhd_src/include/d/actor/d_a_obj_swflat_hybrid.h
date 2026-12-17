#pragma once
#include "d/actor/fork_puzzle.h"
#include "d/actor/fork_pressure_rider.h"

namespace hybridPuzzle {
struct Flat {
    Rider slow;
    bool player, pressed, animHalf, eventHalf, lockHalf;
    unsigned state;

    // A tick30-only weight has no new shape in the next Move. Its
    // preceding observation lasts two reads. Never extend a physical hit.
    template<class Actor> void note(Actor* a, bool link) {
        if (t60::first_step() && (!t60_converted(a->mProfName) || t60_held(a->mBsPcId)))
            slow.record(a,1,false);
        player = link;
    }
    template<class Flag> void read(Flag& contact, Flag& statue) {
        contact = t60::tick30() && slow.valid(1);
        statue = contact && player;
        slow = {};
    }
    bool animation(bool current) {
        if (pressed != current) animHalf = false;
        pressed = current;
        animHalf = !animHalf;
        return !animHalf;
    }
    bool event(unsigned current) {
        if (state != current) eventHalf = false;
        state = current;
        if (!current) return true;
        eventHalf = !eventHalf;
        return !eventHalf;
    }
    bool lock() {
        lockHalf = !lockHalf;
        return !lockHalf;
    }
};
}
