# Paired validation for Hybrid 60

Apply the [Hybrid policy](../../docs/hybrid-ground-truth.md) to captures of the same scripted inputs and initial conditions. A is a 30 Hz
motion reference. B is experimental Hybrid 60 at a fixed output cap.

```sh
python -B decomp/tools/true60/compare60.py A B 10 --hybrid --diagnostics-only
python -B decomp/tools/true60/compare60.py A B 10 --hybrid --uninterrupted
python -B decomp/tools/true60/compare60.py A B 10 --hybrid --hybrid-spec fixture.json
```

END is elapsed seconds in whole 30 Hz intervals from each scenario origin. Omitting it uses the shorter completed run rounded to a frame. Both runs need `log`, `test_done`, `steps.txt`, `trace.txt` and `cam.txt`. B also needs `passes.txt`. Supply one full sample in A and both actor executes in B for each interval. Use a dedicated fixture for held actors, loads or mode switches.

- `--diagnostics-only` checks integrity and prints differences, allowing unavailable A actor traces. No acceptance verdict.
- `--uninterrupted` requires preserved common-time motion and state for an identical route without a changed interaction. The parent `--baseline` defaults to this check. It cannot certify what happened between samples.
- `--hybrid-spec FILE` checks the same anchors plus the declared evidence. A change requires an independently predicted consequence of an intervening interaction. No blanket exceptions after a contact.

Exit 0 means the requested checks completed successfully, 1 means a violation and 2 means incomplete or unsupported evidence. Bare `--hybrid` returns 2. Stock and legacy True comparisons keep their own contracts. Legacy parity options cannot certify Hybrid.

Shared fields are Link's `procedure x y z speedF vx vy vz yaw direction animation rate normal` and the camera's `follow x y z centerX centerY centerZ fov`. Discrete values are exact. Continuous values allow one last printed unit for two rounded samples (0.0001 for speeds through `vz`, 0.001 otherwise). Require independent path checks for intermediate positions, such as the parent's level-hop test. Compare the same timed inputs and initial state before attributing a mismatch to the simulation.

## Acceptance evidence

Start from the original uninterrupted trajectory, rates and timing. The zero-error 1000 Hz ideal subdivides those mechanics. Derive crossings from geometry and bound responses using actual polling opportunities and measurement precision. Extra samples alone are different. Resolving an otherwise missed valid contact on the same path and delivering it correctly is better. A changed path before contact fails.

For a predicted change to a shared field, add a `responses` array to the contract. For example, if a measured strike selects recovery procedure 21 during the first interval, use `{"cause":["contact","strike"],"actor":"link","frame":1,"field":"procedure","stock":20,"hybrid":21,"basis":"Strike selects recovery 21 for one interval."}`. Each prediction covers exactly one actor, one field and one 1-based frame. Account separately for each subsequent consequence. The measured cause must be a declared `contact`, `input` or `crossing` inside a window strictly between two original polls, before the changed sample. Record the producer and consumer, independent derivation and negative controls. Missing, incorrect or unexplained responses block acceptance.

The checker validates supplied measurements and predictions. It cannot establish their independence or derive geometry from a label. Review the fixture and extractor. If the cause cannot be isolated or the downstream path cannot be predicted, use a tighter scenario and leave the outcome unresolved.

Supply one predicted XYZ at the middle of every interval for Link and the camera eye in `midpoints`. Derive these independently from the reference, including any predicted contact. Never copy them from B. Use a straight line only for known linear motion. If either run supplies `input.txt`, supply identical script records in both.

A three-frame crossing can use this `fixture.json` contract.

```json
{
  "schema": 1,
  "scenario": "short crossing",
  "frames": 3,
  "reference_hz": 1000,
  "reference": "Link moves at 120 units/s from x=0 with camera one unit above. Entry at x=1.44, consume once.",
  "midpoints": {
    "link": [[2,0,0], [6,0,0], [10,0,0]],
    "camera": [[2,1,0], [6,1,0], [10,1,0]]
  },
  "metrics": {
    "hold_duration_s": [0.029, 0.031],
    "speed_world_units_per_s": [119, 121],
    "trajectory_error_world_units": [0, 0.001]
  },
  "events": {
    "contact": {"strike": {"time_s": [0.012, 0.017]}},
    "damage": {"strike": {"time_s": [0.012, 0.034], "value": [2, 2], "after": [["contact", "strike"]]}},
    "script": {"unlock": {"time_s": [0.012, 0.034], "after": [["damage", "strike"]]}},
    "effect": {"spark": {"time_s": [0.012, 0.034]}},
    "false_hit": {}
  }
}
```

The capture's observations go in `B/hybrid-evidence.json`.

```json
{
  "schema": 1,
  "scenario": "short crossing",
  "frames": 3,
  "origin_step": 20,
  "source": "B impact, health, trigger, effect and trajectory traces",
  "metrics": {
    "hold_duration_s": 0.030,
    "speed_world_units_per_s": 120,
    "trajectory_error_world_units": 0.0005
  },
  "events": {
    "contact": [{"id": "strike", "time_s": 0.016667, "seq": 1}],
    "damage": [{"id": "strike", "time_s": 0.016667, "value": 2, "seq": 2}],
    "script": [{"id": "unlock", "time_s": 0.033333}],
    "effect": [{"id": "spark", "time_s": 0.016667}],
    "false_hit": []
  }
}
```

- Metrics and event channels must each have the same names in both files.
  Metric bounds, event time windows and optional event value bounds are inclusive.
  Times are seconds since B's origin. Use a zero bound for a count that must stay
  zero. Use independently measured error for convergence where feasible.
- A channel enumerates all its observed events for the window. Use stable
  occurrence IDs that distinguish participants and legitimate repeats. List an
  unexpected event even when the reference expects an empty channel. Missing,
  unexpected and duplicate occurrences fail. An absent channel is incomplete.
- Use `after` for required causal order. Each reference is a `[channel, id]`
  pair. If the events have the same recorded time, supply unique `seq` ordinals
  from the capture's emission order for both. The arrays' positions carry no
  ordering meaning.
- The verdict covers the declared checks. For a hit-and-trigger fixture, capture
  contact, delivery, victim and damage, the trigger commit, and one-shot effects.
  Include withheld or cancelled events where the fixture exercises them.
  Existing cadence, position and camera traces cannot certify those observations.

## Shell runner and tests

The zsh wrapper accepts `--hybrid` immediately after END, followed by an optional
`--hybrid-spec FILE`, `--uninterrupted` or `--diagnostics-only`. The default is the EXE checkout's
generic `tools/gametest/run_scenario.sh`. To override it, set `RUNNER` to a
Hybrid-capable runner that takes `EXE GAME SAVE OUT END [VAR=value ...]` and
applies the supplied environment. The wrapper passes `WWHD_T60_STEPLOG=steps.txt`,
`WWHD_T60_TRACE=passes.txt`, `WWHD_TEST_STEP_CLOCK=1` and the mode for each run.
`T60_HYBRID_FPS` sets B's output cap (120 by default). A goes to `OUT/a30` and
B goes to `OUT/bHybrid`. A runner can write B's evidence with its traces, or
extract it afterwards and call the comparator directly. The Windows runner
produces the inputs for direct comparison.

Run `python -B decomp/tools/true60/hybrid_pair_test.py` without the game.
Add `--shell` on a host with zsh and python3 to also test the wrapper with a
stand-in runner. `compare60_test.py` retains the legacy comparator tests.

Legacy timing and outcome decisions remain in `compare60.py` `main`,
`hit_cut_check` and `crane_window`. Production decisions worth reviewing
against the Hybrid reference include the mixed-rate collision handoff in
`wwhd_src/d/d_s_play_8.cpp` `dScnPly_Draw` and the once-per-frame trigger poll in
`wwhd_src/d/actor/d_a_tag_event.cpp` `daTag_Event_Execute`. Exercise contacts
or trigger crossings that start and end before the full step, then check the
consumer and one-shot effects. See the [gameplay review register](../../docs/hybrid-review.md).
