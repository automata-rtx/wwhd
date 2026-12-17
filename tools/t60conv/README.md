# Legacy True60 conversion tooling

Use `t60conv.py` for legacy actor conversions. `check` and `run` combine T-01 original-binary equivalence at
`dt = 1` with T-02 comparisons of N candidate steps against one `dt = 1` candidate step. `whole` checks the
legacy whole-frame form, including selected call counts and a negative control. `draw` uses T-01 on the affected
draw functions. Coverage is limited to the rows, paths and observations exercised by each run.

Review these legacy production decisions when evaluating a Hybrid change in the same path:

- `wwhd_src/d/actor/d_a_arrow.cpp` `daArrow_c::procMove` does the authoritative flight sweep and attack registration
  at `tick30`. The earlier step provides a visual position. The shot and effect counts in `tools/verify/units/_t60/d_a_arrow.txt`
  cover the legacy cadence.
- `wwhd_src/d/actor/d_a_bomb.cpp` `daBomb_c::execute` uses `bomb_t60::head` for the whole-frame form. The matching
  `_t60/d_a_bomb.txt` spec expects the one-step final state and selected call counts.
- `wwhd_src/include/d/t60conv.h` `t60c::procBegin` and `t60c::procEnd` hold new procedure bodies to legacy frame
  boundaries. `t60conv.py` `Converter.logic_gate` also places gated attack registration on `tick30`.

For [Hybrid 60 validation](../verify/README.md#hybrid-60-experimental-validation), verify real intermediate
updates on the stock path. A visual preview or a matching final state alone cannot establish this.
Check uninterrupted speed and timing, then trace any changed outcome to a proven, more precise interaction.
