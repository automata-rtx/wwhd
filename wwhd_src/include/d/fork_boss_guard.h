// FORK: the two native shield queries (damage and feedback) use the
// same view. These units have private statics in the fast build.
#pragma once
namespace fork60::boss {
struct GuardView {
    unsigned source, target;
    float delta[3];
    short yaw;
    bool applies(unsigned a, unsigned b) const {
        return target && a==source && b==target;
    }
};
extern "C" {
__attribute__((visibility("default"))) inline GuardView wwhd_fork_boss_guard{};
}
} // namespace fork60::boss
