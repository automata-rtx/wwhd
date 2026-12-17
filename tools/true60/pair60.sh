#!/bin/zsh
# pair60.sh EXE GAME SAVE OUT END [--hybrid [--hybrid-spec FILE | --uninterrupted | --diagnostics-only]] [VAR=value ...]
# True60 paired-run: the same scripted scenario twice on one true60 decomp build, at 30 Hz logic (OUT/a30) and at N steps per
# 30 Hz frame (OUT/bN), then compare60.py with its "equivalent" gates. Each run is the port's run_scenario.sh (headless,
# muted, hidden windows, no host input, a copy of SAVE, traces trace.txt cam.txt se.txt rng.txt digest.txt si.bin log),
# plus WWHD_T60_STEPLOG=steps.txt (one line per logic step `step full dt`, when the build writes it).
# Inputs are scenario-time based (WWHD_TEST_STICK / WWHD_TEST_PRESS / WWHD_TEST_LOAD seconds after the origin; game
# time, not frames), so both runs see the same inputs; pass them as VAR=value arguments.
#
# Environment:
#   T60_STEPS     N of the B run (2: 60 Hz, default; 4: 120 Hz)
#   T60_ENV_A     the A run's step switch (default WWHD_T60_STEPS=1)
#   T60_ENV_B     the B run's step switch (default WWHD_T60_STEPS=$T60_STEPS; set it to what runtime reads, e.g.
#                 add WWHD_T60_AT_STEP=k to switch to 60 Hz k logic steps after the origin)
#   RUNNER        scenario runner (default: the EXE checkout's tools/gametest/run_scenario.sh,
#                 found by walking up from EXE).
#   SERIAL=1      the two runs one after the other (default: both at once, 2 game sessions)
#   T60_SYNC_LOADS  WWHD_TEST_SYNC_LOADS of both runs (default 1: async boot loads can leave
#                 one run's world a frame behind at the origin; compare60's origin-clock gate refuses such a pair)
#   CMP_ARGS      extra compare60.py arguments (e.g. "--tol pos=4 --admp-spec link.spec")
#   T60_HYBRID_FPS  output cap for --hybrid (default 120, range 60..240)
# Legacy exits: 0 equivalent, 3 equivalent with time slack, 1 different, 2 no origin.
# Hybrid exits: 0 checks complete, 1 contract violation, 2 incomplete evidence.
# --diagnostics-only cannot certify scenario behavior.
# In Hybrid mode the candidate is OUT/bHybrid and uses passes.txt as well as steps.txt.
# A runner or offline extractor supplies bHybrid/hybrid-evidence.json. See HYBRID.md.
set -u
[ "$#" -ge 5 ] || { echo "usage: pair60.sh EXE GAME SAVE OUT END [--hybrid [--hybrid-spec FILE | --uninterrupted | --diagnostics-only]] [VAR=value ...]"; exit 2; }
exe=${1:A} game=${2:A} save=${3:A} out=${4:A} end=$5; shift 5
here=${0:A:h}
N=${T60_STEPS:-2}
envA=(${=T60_ENV_A:-WWHD_T60_STEPS=1})
envB=(${=T60_ENV_B:-WWHD_T60_STEPS=$N})
mode_args=()
trace_args=(WWHD_T60_STEPLOG=steps.txt)
candidate=b$N
label="true60 pair (N=$N, $end s)"
if [ "${1:-}" = --hybrid ]; then
  shift
  mode_args+=(--hybrid)
  if [ "${1:-}" = --hybrid-spec ]; then
    [ "$#" -ge 2 ] && [ -f "$2" ] || { echo "pair60: --hybrid-spec needs an existing FILE"; exit 2; }
    mode_args+=(--hybrid-spec "${2:A}")
    shift 2
  elif [ "${1:-}" = --diagnostics-only ] || [ "${1:-}" = --uninterrupted ]; then
    mode_args+=("$1")
    shift
  fi
  cap=${T60_HYBRID_FPS:-120}
  if [[ $cap != <60-240> ]]; then
    echo "pair60: T60_HYBRID_FPS must be in 60..240"
    exit 2
  fi
  envA=(WWHD_T60_STEPS=1 WWHD_T60_AT_STEP=0 WWHD_TEST_STEP_CLOCK=1 WWHD_FORK_HYBRID_FPS=0)
  envB=(WWHD_T60_STEPS=1 WWHD_T60_AT_STEP=0 WWHD_TEST_STEP_CLOCK=1 WWHD_FORK_HYBRID_FPS=$cap)
  trace_args+=(WWHD_T60_TRACE=passes.txt)
  candidate=bHybrid
  label="Hybrid 60 pair (cap=$cap, $end s)"
  for setting in "$@"; do
    case $setting in
      WWHD_T60_STEPS=*|WWHD_T60_AT_STEP=*|WWHD_TEST_STEP_CLOCK=*|WWHD_FORK_HYBRID_FPS=*|WWHD_TEST_HYBRID_SWITCH=*|WWHD_T60_STEPLOG=*|WWHD_T60_TRACE=*)
        echo "pair60: Hybrid mode owns ${setting%%=*}"
        exit 2 ;;
      *=*) ;;
      *) echo "pair60: expected VAR=value, got $setting"; exit 2 ;;
    esac
  done
elif [[ " ${CMP_ARGS:-} " == *" --hybrid "* ]]; then
  echo "pair60: put --hybrid immediately after END"
  exit 2
fi
runner=${RUNNER:-}
if [ -z "$runner" ]; then
  d=${exe:h}
  while [ "$d" != / ] && [ ! -f $d/tools/gametest/run_scenario.sh ]; do d=${d:h}; done
  runner=$d/tools/gametest/run_scenario.sh
fi
[ -f "$runner" ] || { echo "pair60: no run_scenario.sh (set RUNNER)"; exit 2; }
mkdir -p $out
a=$out/a30 b=$out/$candidate
# never leave a game behind: the runners kill their own game; this kills the runners
pids=()
trap 'for p in $pids; do kill $p 2>/dev/null; done' EXIT INT TERM HUP
run_failed=0
if [ "${SERIAL:-0}" = 1 ]; then
  zsh $runner $exe $game $save $a $end $trace_args WWHD_TEST_SYNC_LOADS=${T60_SYNC_LOADS:-1} $envA "$@" || run_failed=1
  zsh $runner $exe $game $save $b $end $trace_args WWHD_TEST_SYNC_LOADS=${T60_SYNC_LOADS:-1} $envB "$@" || run_failed=1
else
  zsh $runner $exe $game $save $a $end $trace_args WWHD_TEST_SYNC_LOADS=${T60_SYNC_LOADS:-1} $envA "$@" & pids+=($!)
  zsh $runner $exe $game $save $b $end $trace_args WWHD_TEST_SYNC_LOADS=${T60_SYNC_LOADS:-1} $envB "$@" & pids+=($!)
  for p in $pids; do wait $p || run_failed=1; done
fi
if (( ${#mode_args} && run_failed )); then
  echo "pair60: Hybrid capture runner failed"
  exit 2
fi
echo "== $label: A ${envA[*]}  B ${envB[*]}"
python3 -B $here/compare60.py $a $b $end "${mode_args[@]}" ${=CMP_ARGS:-}
