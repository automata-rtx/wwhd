// FORK: an equal-priority replacement is one lottery per contest in a
// design interval. Keep only the outcomes, never a collider for replay.
#pragma once
namespace fork60::mass {
struct Tie {
    const void *manager, *incoming, *incumbent;
    unsigned priority, slot;
    bool won, used;
};
template<class Roll>
inline bool replace(const void* manager, const void* incoming, const void* incumbent,
                    unsigned priority, unsigned slot, Roll roll) {
    if (!fork60::enabled() || t60::steps() != 2) return roll();
    // Allow five comparisons per collision-list entry. On exhaustion
    // keep the guest capacity and original arbitration for further ties.
    static Tie ties[5 * 0x300];
    static unsigned step, count;
    const unsigned now = t60_step_counter();
    if (!t60::tick30()) {
        if (step != now) { step = now; count = 0; }
        const bool won = roll();
        if (count < 5 * 0x300)
            ties[count++] = {manager, incoming, incumbent, priority, slot, won, false};
        return won;
    }
    if (now == step + 1) {
        for (unsigned i = 0; i < count; ++i) {
            auto& t = ties[i];
            if (!t.used && t.manager == manager && t.incoming == incoming &&
                t.incumbent == incumbent && t.priority == priority && t.slot == slot) {
                t.used = true;
                return t.won;
            }
        }
    }
    return roll();
}
} // namespace fork60::mass
