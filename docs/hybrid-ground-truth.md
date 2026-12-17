# Hybrid 60 validation policy

**Ground truth is the same game with all interacting systems scaled perfectly to 1000 Hz with zero error.** Experimental Hybrid runs at 60 Hz. The reference subdivides the original 30 Hz mechanics, including input, dynamics, collisions, timers, triggers and scripts. Stock, legacy True logic and binary fidelity tests retain their own contracts.

## Different, better or broken

- **Preserved.** For the same initial state and inputs, uninterrupted motion follows the original path at the same speed. Check position, velocity, timing and rules at common elapsed times. Verify real intermediate simulation on that path. A rendered midpoint alone cannot show that collision or input was evaluated.
- **Different.** A half-step may sample closer to a jump's peak. A higher *recorded maximum* on the same arc is extra information. It proves no gameplay improvement.
- **Better.** Geometry shows that Link reached a moving deck between old polls. His approach is unchanged. Hybrid catches the landing sooner, carries him correctly and delivers the entry once. The same standard applies when an enemy benefits.
- **Broken.** A different free arc, drift before contact, faster timer, premature landing, skipped switch or duplicate damage is a failure. A recorded contact cannot excuse unrelated changes. Unexplained differences block acceptance until investigated.

## Construct the motion reference

Use the original update order and units. For signed constant gravity `g`, measure `t` in 30 Hz intervals. If the game adds gravity before moving, sum the original moves to obtain `y(t) = y0 + v*t + g*t*(t+1)/2`. If it moves first, use `t*(t-1)` in the gravity term. Stored speed is `v + g*t`. The raw formula `y0 + v*t + g*t*t/2` incorrectly treats a discrete speed as the initial slope. With a backflip speed of 19 and gravity of -3, the first full rise must be 16, with 8.375 at the halfway point. The raw formula would give 17.5 at the full step.

These equations cover uninterrupted constant acceleration only. Split at speed limits, force changes and real contacts. Check both sides of each boundary against the corresponding original rule. Preserve the response from a genuine intermediate interaction. Never snap back to a precomputed endpoint after contact. Derive other paths from their actual mechanics. Endpoints alone cannot determine every intermediate path.

## Decide what to check

| Question | Evidence |
|---|---|
| Did something touch? | Sweep both participants over the active interval. Use an analytic crossing, an independently scaled fine-step reference or a controlled fixture. Include a near miss and a boundary case. |
| Was the response timely? | Measure from input or contact in simulation time. Use the intended duration, documented rounding and the consumer's actual opportunities to respond. Check both phases of a 30 Hz interval. |
| Was the response correct? | Verify victim, damage, invulnerability, blocking, recovery, one-shot or multi-hit rules, and any dependent script, switch, reward or save transition. Test the reverse interaction too. |
| Did presentation alter gameplay? | Repeat the same timed inputs at different output caps. Check for missed input, duplicate simulation, drifting speed and display-only side effects. |

Trace the first divergence from the common starting state. Establish independent geometry or input timing, event eligibility and a predicted response before accepting changed results. Verify subsequent motion from the changed state. A hit can legitimately alter a later action, but it cannot explain earlier drift or a change to damage per hit. A difference alone proves no benefit.

## Landing and a slower trigger

Suppose Link lands inside a zone at 12 ms and leaves at 26 ms. An ideal check sees the landing. A 60 Hz check can see it around 16.7 ms. A 30 Hz poll at 33.3 ms sees an empty zone. Earlier detection is more precise if the path and overlap are confirmed. A lost landing event still fails the scenario.

For a trigger defined by entry, detect crossings even between samples and deliver the valid event once. Update the consumer or carry the event across the gap with actor and zone identity. Test exit before polling, re-entry, actor reuse, cancellation and scene changes. A switch that requires continued pressure must still check occupancy and its intended hold duration. Never invent an activation to force a match.

## Report the evidence

1. State the rule, units, input, initial state and independent reference. Bound numerical tolerances using floating-point precision, quantization and log resolution. Never widen them to absorb a systematic integration error. A high-rate reference must scale gravity, damping, randomness and timers consistently. Compare at common elapsed times where meaningful.
2. Keep hard failures for violated rules, invalid measurements, nonfinite state, lost or repeated events, broken progression and unsafe execution. Use negative controls that would expose the failure. Keep exact assertions for quantities that really are exact.
3. Block acceptance on unexplained divergence. Report insufficient evidence separately from a proven defect. A cadence check or clean log cannot establish gameplay correctness. Identify missing evidence explicitly.
4. Track unresolved 30 Hz behavior by file and symbol in the [review register](hybrid-review.md). Record why it remains, its consumer and the test needed to remove it. Historical comments describe prior decisions. They do not prescribe acceptance.
