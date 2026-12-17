#pragma once
#include "d/actor/fork_puzzle.h"
#include "d/fork_beam.h"

namespace hybridPuzzle {
// Preserve the native rounded chase at common times. A reversal starts
// immediately from the measured half-step, including at either clamp.
struct Mirror {
    float start, mid;
    bool pending, up;
    float advance(float x, bool lit) {
        bool finish = pending && up == lit && x == mid;
        if (!finish) start = x;
        up = lit;
        float change = finish ? .2f : .1f;
        mid = start + (lit ? change : -change);
        pending = !finish && mid > 0.f && mid < 1.f;
        return mid <= 0.f ? 0.f : mid >= 1.f ? 1.f : mid;
    }
};

struct Detector {
    bool half;
    template<class Count> bool advance(Count& count, bool lit) {
        int units = 2*int(count) + int(half) + (lit ? 1 : -1);
        units = units < 0 ? 0 : units > 40 ? 40 : units;
        half = units & 1;
        count = units/2;
        return units >= 22;
    }
};
}
