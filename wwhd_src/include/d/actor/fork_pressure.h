// FORK: shared half steps of the two sprung pressure plates.
#pragma once
#include "d/actor/fork_puzzle.h"
#include "d/actor/fork_pressure_rider.h"
#include "d/t60_whole_carrier.h"

namespace hybridPuzzle {
struct Pressure {
    bool half;

    // Guest timers and flags retain their original units. The flag returned
    // here also drives motion during the first half of the deciding tick.
    // A brief rider cannot commit the transition until the second half.
    template<class Timer, class Flag>
    bool sample(bool riding, int delay, Timer& timer, Flag& flag) {
        if (riding == bool(flag)) {
            timer = riding ? delay : 0;
            half = false;
            return riding;
        }
        half = !half;
        int next = int(timer) + (riding ? 1 : -1);
        bool reached = riding ? next >= delay : next <= 0;
        if (!half) {
            timer = next;
            if (reached) flag = riding;
        }
        return reached ? riding : bool(flag);
    }
};

struct Spring {
    Pressure mini, heavy;
    Rider pending[2], repeat[2];
    bool half;
    float x, v, goal, midX, midV;
    bool retry;
    int aimTimer;
    float aim;
    unsigned playerStep, playerId;
    bool reported;

    // Acch may report the same player on both sides of the plate's
    // execute. Once consumed it cannot pay for the following half too.
    bool duplicate(unsigned id) {
        const unsigned now = t60_step_counter();
        if (reported && playerStep == now && playerId == id) return true;
        reported = true;
        playerStep = now;
        playerId = id;
        return false;
    }

    bool ride(fopAc_ac_c* rider, unsigned mode, bool boots) {
        if (t60::dt() != 1.f) return false;
        pending[boots].record(rider,mode,boots);
        return true;
    }

    template<class Mode, class Heavy, class Equipped>
    void extend(Mode& mode, Heavy& heavy, Equipped equipped) {
        for (unsigned i=0; i<2; ++i) {
            auto apply = [&](const Rider& r) {
                if (!mode) mode = r.mode;
                if (r.boots && equipped(r.actor)) heavy = 1;
            };
            if (repeat[i].valid(1)) apply(repeat[i]);
            // A callback following execute is consumed one step later.
            // Its second read belongs to the next adjacent plate step.
            repeat[i] = {};
            const unsigned age = t60_step_counter()-pending[i].step;
            if (age <= 1 && pending[i].valid(age)) {
                apply(pending[i]);
                repeat[i] = pending[i];
                repeat[i].step = t60_step_counter();
            }
            pending[i] = {};
        }
    }

    // For offset x and speed v, v' = d*(v-k*x), x' = x+v'.
    // The positive square root (M + sqrt(det M) I)/sqrt(trace M +
    // 2 sqrt(det M)) advances both state variables by half a tick.
    template<class Actor, class Speed>
    void midpoint(Actor* a, Speed& speedField, float decay, float spring) {
        x = a->mCurHFrac;
        v = speedField;
        goal = a->mTargetHFrac;
        const double d = 1.0 - decay, k = spring;
        const double root = __builtin_sqrt(d);
        const double scale = __builtin_sqrt(1.0 + d - d*k + 2.0*root);
        const double offset = double(x) - goal;
        const double speed = d * (v - k*offset);
        midX = float(goal + ((1.0 + root)*offset + speed)/scale);
        midV = float((root*v + speed)/scale);
        a->mCurHFrac = midX;
        speedField = midV;
        half = true;
    }
};
} // namespace hybridPuzzle
