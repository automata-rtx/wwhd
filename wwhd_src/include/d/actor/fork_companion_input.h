#pragma once
#include "d/fork_hybrid.h"

namespace hybridCompanion {
// Only the active player's dispatch may see this sample. The fast build
// localizes other globals separately in execute, action and event units.
struct Command {
    const void* actor;
    double stick;
    short angle;
    bool launch, cancel, back, touch;
    float height;
};
#if defined(GABI_GAME_BUILD) && GABI_T60
extern "C" __attribute__((visibility("default"))) Command** wwhd_fork_companion_input();
inline Command*& current() { return *wwhd_fork_companion_input(); }
#else
inline Command*& current() { static Command* empty; return empty; }
#endif
inline const Command* input(const void* actor) {
    const auto* c = current();
    return c && c->actor == actor ? c : nullptr;
}
inline bool touched(const void* actor) {
    const auto* c = input(actor);
    return c && c->touch;
}
inline bool pressed(const void* actor, bool native, bool cancel = false) {
    const auto* c = input(actor);
    return c ? (cancel ? c->cancel : c->launch) : native;
}
} // namespace hybridCompanion
