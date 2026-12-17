# Instructions for this fork

## Hybrid 60 Hz (experimental)

Read [the Hybrid validation policy](docs/hybrid-ground-truth.md) before changing simulation, tests or guidance. Ground truth is the same game with every interacting system scaled perfectly to 1000 Hz with zero error. Hybrid runs at 60 Hz.

- With identical inputs and no intervening interaction, preserve the original 30 Hz trajectory, velocity progression and timing at shared elapsed times. Check genuine intermediate gameplay updates on that path. Reject rate-induced drift, including a higher jump or earlier timer expiry. Justify small numerical tolerances from measured precision.
- Distinguish different from better. A newly sampled point is extra information. A changed outcome is better only with evidence of an interaction resolved more accurately on the preserved path, such as an earlier valid landing. Verify both participants, the first divergence and its specific consequences. Unexplained differences block acceptance. Never excuse an entire trace after one contact.
- Preserve intended rates, durations, attack windows, damage, progression and one-shot effects. Test both sides of a contact, including enemies. Account for missed, stale, duplicate and out-of-order responses.
- If a slower consumer misses a brief valid contact, fix the handoff. Keep the more precise contact. Exercise both tick phases, short crossings, cancellation and re-entry.
- Use independent timing or geometry and negative controls. Separate measured violations from differences needing investigation. Missing evidence cannot establish success. Document a concrete risk and a test for every retained 30 Hz restriction.
- Keep implementation history intact. Flag potential conflicts by file and symbol. Never enforce legacy identical outcomes through a shared verifier, golden output, source-pattern check or CI path for Hybrid.
- Keep original, legacy True logic and binary fidelity tests scoped to their own modes. Preserve exact checks for real contracts such as event counts and scheduler arithmetic.

See [review leads](docs/hybrid-review.md) for original-rate decisions to investigate. Keep the original decomp verification harness available for compatibility work.

## Workspace

Keep fork changes small and easy to merge. Update the relevant fork notes. Use offline tests. Get explicit permission before any game run, including hidden or scripted runs. Keep one dev installation, reuse its caches and never copy the game archive.
