#!/usr/bin/env python3
"""Offline positive and negative controls for compare60's Hybrid CLI."""

import json
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
import tempfile
import unittest


HERE = Path(__file__).resolve().parent
COMPARE = HERE / "compare60.py"
SCENARIO = "short crossing and one-shot trigger"


def capture(run, hybrid=False, cap=120):
    run.mkdir()
    origin = 20 if hybrid else 10
    mode = f"[hybrid] fixed 60, output cap {cap}\n" if hybrid else ""
    (run / "log").write_text(f"{mode}[test] origin at logic step {origin}\n[test] t=0.100 s: end\n")
    (run / "test_done").touch()
    steps, passes, link, camera = [], [], [], []
    serial = 0
    for frame in range(1, 4):
        k = origin + frame
        dt = .5 if hybrid else 1
        proc = 20
        for full in ((0, 1) if hybrid else (1,)):
            serial += 1
            x = frame * 4 - (0 if full else 2)
            steps.append(f"{k} {full} {dt}\n")
            passes.append(f"{serial} {k-1+full} {full} {full if hybrid else 0} {2 if hybrid else 1} 1\n")
            link.append(f"{serial} {k} 1 {full} {dt} {proc} {x} 0 0 4 4 0 0 0 0 0 1 4\n")
            camera.append(f"{serial} {k} {full} {dt} 0 {x} 1 0 0 1 0 60\n    m100 0\n")
    for name, lines in (("steps.txt", steps), ("passes.txt", passes), ("trace.txt", link), ("cam.txt", camera)):
        (run / name).write_text("".join(lines))


class HybridPairTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.a, self.b = self.root / "control", self.root / "hybrid"
        capture(self.a)
        capture(self.b, hybrid=True)
        self.spec = self.root / "fixture.json"
        self.observed = self.b / "hybrid-evidence.json"
        self.rules = {
            "schema": 1, "scenario": SCENARIO, "frames": 3, "reference_hz": 1000,
            "reference": "Linear x=120*t, camera one unit above. Overlap at 12 ms, consume once.",
            "midpoints": {"link": [[2,0,0], [6,0,0], [10,0,0]], "camera": [[2,1,0], [6,1,0], [10,1,0]]},
            "metrics": {"hold_s": [.029, .031], "speed_units_s": [119, 121], "position_error_units": [0, .001]},
            "events": {
                "contact": {"strike": {"time_s": [.012, .017]}},
                "damage": {"strike": {"time_s": [.012, .034], "value": [2, 2], "after": [["contact", "strike"]]}},
                "script": {"unlock": {"time_s": [.012, .034], "after": [["damage", "strike"]]}},
                "effect": {"spark": {"time_s": [.012, .034]}},
                "miss": {},
            },
        }
        self.measurements = {
            "schema": 1, "scenario": SCENARIO, "frames": 3, "origin_step": 20, "source": "synthetic trace",
            "metrics": {"hold_s": .030, "speed_units_s": 120, "position_error_units": .0005},
            "events": {
                "contact": [{"id": "strike", "time_s": .016667, "seq": 1}],
                "damage": [{"id": "strike", "time_s": .016667, "value": 2, "seq": 2}],
                "script": [{"id": "unlock", "time_s": .033333}],
                "effect": [{"id": "spark", "time_s": .016667}],
                "miss": [],
            },
        }

    def write_evidence(self):
        self.spec.write_text(json.dumps(self.rules))
        self.observed.write_text(json.dumps(self.measurements))

    def compare(self, *args, code, contains=(), end=".1"):
        cmd = [sys.executable, "-B", str(COMPARE), str(self.a), str(self.b)]
        if end is not None:
            cmd.append(end)
        result = subprocess.run(cmd + list(args), capture_output=True, text=True)
        output = result.stdout + result.stderr
        self.assertEqual(result.returncode, code, output)
        for part in contains:
            self.assertIn(part, output)
        return output

    def acceptance(self, *, code, contains):
        self.write_evidence()
        return self.compare("--hybrid", "--hybrid-spec", str(self.spec), code=code, contains=contains)

    def change(self, line, column, value, name="trace.txt"):
        path = self.b / name
        data = path.read_text().splitlines()
        row = data[line].split()
        row[column] = str(value)
        data[line] = " ".join(row)
        path.write_text("\n".join(data) + "\n")

    def test_early_contact_on_preserved_path(self):
        self.acceptance(code=0, contains=("Hybrid acceptance: PASS", "max position delta 0"))
        self.compare("--hybrid", "--uninterrupted", code=0, contains=("PASS common-time",))

    def test_contact_does_not_excuse_tenfold_speed(self):
        for i in range(6):
            self.change(i, 6, (i + 1) * 20)
        self.acceptance(code=1, contains=("unexplained divergence",))
        self.compare("--hybrid", "--uninterrupted", code=1, contains=("unexplained divergence",))
        self.compare("--hybrid", "--diagnostics-only", code=0, contains=("no scenario acceptance",))

    def test_bad_midpoint_between_correct_endpoints(self):
        self.change(2, 6, 6.1)
        self.acceptance(code=1, contains=("link: midpoint 2 x",))
        self.rules["midpoints"]["link"].pop()
        self.acceptance(code=2, contains=("one predicted midpoint",))

    def test_changed_inputs_prevent_attribution(self):
        (self.a / "input.txt").write_text("0.01 0 1 0 0 0\n")
        (self.b / "input.txt").write_text("0.02 0 1 0 0 0\n")
        self.acceptance(code=2, contains=("different scripted inputs",))

    def test_changed_velocity_procedure_or_camera(self):
        for name, line, column in (("trace.txt", 1, 11), ("trace.txt", 3, 5), ("cam.txt", 2, 9)):
            path = self.b / name
            original = path.read_text()
            self.change(line, column, 33, name)
            self.acceptance(code=1, contains=("unexplained divergence",))
            path.write_text(original)

    def response(self):
        self.rules["responses"] = [dict(cause=["contact", "strike"], frame=1, actor="link",
                                        field="procedure", stock=20, hybrid=21,
                                        basis="Confirmed strike selects recovery 21 for one interval.")]

    def test_specific_consequence_only(self):
        self.response()
        self.acceptance(code=1, contains=("absent response",))
        self.change(1, 5, 21)
        self.acceptance(code=0, contains=("Hybrid acceptance: PASS",))
        self.change(5, 6, 13)
        self.acceptance(code=1, contains=("unexplained divergence",))
        self.change(1, 5, 23)
        self.acceptance(code=1, contains=("wrong or absent response",))

    def test_response_requires_intervening_cause(self):
        self.response()
        self.change(1, 5, 21)
        cause = self.rules["responses"][0]["cause"]
        cause[:] = ["effect", "spark"]
        self.acceptance(code=2, contains=("measured contact",))
        cause[:] = ["contact", "late"]
        self.measurements["events"]["contact"].append({"id": "late", "time_s": .05})
        self.rules["events"]["contact"]["late"] = {"time_s": [.04, .051]}
        self.acceptance(code=1, contains=("precedes its cause",))
        self.rules["events"]["contact"]["late"]["time_s"] = [0, .1]
        self.acceptance(code=2, contains=("inside one stock interval",))

    def test_missing_control_and_half_step(self):
        (self.a / "trace.txt").unlink()
        self.acceptance(code=2, contains=("invalid 30 Hz",))
        self.compare("--hybrid", "--diagnostics-only", code=0, contains=("unavailable",))
        path = self.b / "trace.txt"
        path.write_text(path.read_text().split("\n", 1)[1])
        self.compare("--hybrid", "--diagnostics-only", code=2, contains=("missing half-step",))

    def test_path_import(self):
        comparator = runpy.run_path(str(COMPARE))
        self.assertTrue(callable(comparator["main"]))
        self.assertTrue(callable(comparator["load_hybrid_pair"]().main))

    def test_material_regressions(self):
        events = self.measurements["events"]
        events["effect"] *= 2
        events["script"].clear()
        events["contact"][0]["time_s"] = .034
        events["damage"][0]["value"] = 1
        events["miss"].append({"id": "ghost", "time_s": .04})
        self.measurements["metrics"].update(hold_s=.06, speed_units_s=60, position_error_units=2)
        self.acceptance(code=1, contains=("hold_s: observed", "speed_units_s: observed", "position_error_units: observed",
                                          "contact/strike time_s", "damage/strike value", "script/unlock: missing",
                                          "effect/spark: duplicate", "miss/ghost: unexpected"))

    def test_dropped_hit_fails(self):
        self.measurements["events"]["damage"].clear()
        self.acceptance(code=1, contains=("damage/strike: missing expected event",))

    def test_wrong_event_order_at_same_tick_fails(self):
        self.measurements["events"]["contact"][0]["seq"] = 3
        self.acceptance(code=1, contains=("damage/strike after contact/strike: wrong event order",))

    def test_wrong_event_order_across_ticks_fails(self):
        self.measurements["events"]["script"][0]["time_s"] = .013
        self.acceptance(code=1, contains=("script/unlock after damage/strike: wrong event order",))

    def test_event_order_needs_tie_evidence(self):
        del self.measurements["events"]["damage"][0]["seq"]
        self.acceptance(code=2, contains=("tied timestamps need emission seq",))

    def test_contract_rejects_order_cycle(self):
        self.rules["events"]["contact"]["strike"]["after"] = [["script", "unlock"]]
        self.acceptance(code=2, contains=("cyclic event order",))

    def test_diagnostics_only_checks_capture_and_does_not_accept_scenario(self):
        self.compare("--hybrid", code=2, contains=("Hybrid acceptance: INCOMPLETE",))
        output = self.compare("--hybrid", "--diagnostics-only", code=0,
                              contains=("two half steps", "no scenario acceptance verdict"))
        self.assertNotIn("Hybrid acceptance:", output)
        self.compare("--hybrid", "--diagnostics-only", "--hybrid-spec", str(self.spec), code=2,
                     contains=("not allowed",))

    def test_legacy_flags_and_implicit_hybrid_are_rejected(self):
        for extra in ((), ("--admp-spec", "spec"), ("--admp-require-spec", "all"),
                      ("--state-word", "foo"), ("--admp-exact", "link")):
            with self.subTest(extra=extra):
                if extra:
                    self.compare("--hybrid", *extra, code=2, contains=("unrecognized arguments:", extra[0]))
                else:
                    self.compare(code=2, contains=("Select --hybrid",))
        self.compare("--hybrid-spec", "foo", code=2, contains=("require --hybrid",))

    def test_windows_metadata_prevents_legacy_fallback_without_mode_log(self):
        log = self.b / "log"
        log.write_text(log.read_text().split("\n", 1)[1])
        (self.b / "options.json").write_text('{"WWHD_FORK_HYBRID_FPS": "144"}')
        self.compare(code=2, contains=("Select --hybrid",))
        self.compare("--hybrid", code=2, contains=("expected fixed Hybrid 60 mode",))

    def test_hop_and_switch_receipts_block_legacy_comparison(self):
        (self.b / "log").write_text("")
        for name, marker in (("perf.json", '{"mode":"hopshybrid120"}'),
                             ("options.json", '{"WWHD_TEST_HYBRID_SWITCH":"1"}')):
            path = self.b / name
            path.write_text(marker, encoding="utf-8-sig")
            self.compare(code=2, contains=("Select --hybrid",))
            path.unlink()

    def test_legacy_half_steps_cannot_establish_hybrid(self):
        log = self.b / "log"
        log.write_text(log.read_text().split("\n", 1)[1])
        self.compare("--hybrid", code=2, contains=("expected fixed Hybrid 60 mode",))

    def test_missing_measurement_and_event_channel(self):
        del self.measurements["metrics"]["hold_s"]
        self.acceptance(code=2, contains=("observed metrics: missing ['hold_s']",))
        self.measurements["metrics"]["hold_s"] = .03
        del self.measurements["events"]["miss"]
        self.acceptance(code=2, contains=("observed events: missing ['miss']",))

    def test_nonfinite_value_and_duplicate_key(self):
        self.measurements["metrics"]["hold_s"] = float("inf")
        self.acceptance(code=2, contains=("hold_s: expected a finite number",))
        self.observed.write_text('{"metrics": {}, "metrics": {}}')
        self.compare("--hybrid", "--hybrid-spec", str(self.spec), code=2, contains=("duplicate JSON key 'metrics'",))
        self.spec.write_text('{"schema": 1, "schema": 1}')
        self.compare("--hybrid", "--hybrid-spec", str(self.spec), code=2, contains=("duplicate JSON key 'schema'",))

    def test_missing_evidence_file(self):
        self.write_evidence()
        self.observed.unlink()
        self.compare("--hybrid", "--hybrid-spec", str(self.spec), code=2, contains=("hybrid-evidence.json",))

    def test_origin_validation(self):
        self.measurements["origin_step"] = 21
        self.acceptance(code=2, contains=("origin_step=21, expected 20",))
        log = self.b / "log"
        with log.open("a") as stream:
            stream.write("[test] origin at logic step 21\n")
        self.acceptance(code=2, contains=("require one origin",))

    def test_complete_capture_required(self):
        (self.b / "test_done").unlink()
        self.compare("--hybrid", "--diagnostics-only", code=2, contains=("test_done",))

    def test_inferred_end_and_excess_window(self):
        self.write_evidence()
        self.compare("--hybrid", "--hybrid-spec", str(self.spec), code=0, end=None,
                     contains=("Hybrid acceptance: PASS", "3 frames"))
        self.compare("--hybrid", "--diagnostics-only", code=2, end=".2",
                     contains=("requested window exceeds the completed scenario",))

    def test_nonzero_exit_after_end_fails(self):
        (self.b / "perf.json").write_text('{"done": true, "timeout": false, "exitCode": 14}')
        self.compare("--hybrid", "--diagnostics-only", code=1, contains=("exitCode=14",))

    def test_gap_missing_pass_and_missing_actor_sample(self):
        for filename, missing, message in (("steps.txt", "22 ", "missing logic ID 22"),
                                           ("passes.txt", "3 ", "missing or out-of-order pass serial"),
                                           ("trace.txt", "6 ", "missing full actor sample")):
            with self.subTest(filename=filename):
                path = self.b / filename
                original = path.read_text()
                path.write_text("".join(line for line in original.splitlines(keepends=True) if not line.startswith(missing)))
                self.compare("--hybrid", "--diagnostics-only", code=2, contains=(message,))
                path.write_text(original)

    def test_nonfinite_dt_and_fallback(self):
        path = self.b / "steps.txt"
        original = path.read_text()
        path.write_text(original.replace("22 0 0.5", "22 0 nan"))
        self.compare("--hybrid", "--diagnostics-only", code=1, contains=("nonfinite dt",))
        path.write_text(original.replace("22 0 0.5\n22 1 0.5", "22 1 1"))
        self.compare("--hybrid", "--diagnostics-only", code=1, contains=("logic ID 22, expected",))

    def test_nonfinite_actor_state_and_duplicate_execute(self):
        path = self.b / "trace.txt"
        original = path.read_text()
        path.write_text(original.replace("20 4 0", "20 inf 0"))
        self.compare("--hybrid", code=1, contains=("nonfinite actor state",))
        path.write_text(original + original.splitlines(keepends=True)[-1])
        self.compare("--hybrid", code=1, contains=("repeated actor execute",))


class HybridShellTest(unittest.TestCase):
    def test_runner_switches_and_trace_arguments(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            runner = root / "fixture.zsh"
            runner.write_text(
                'out=$4; shift 5\n'
                'for kv in "$@"; do export "$kv"; done\n'
                '[[ $WWHD_T60_STEPS == 1 && $WWHD_TEST_STEP_CLOCK == 1 ]] || exit 9\n'
                '[[ $WWHD_T60_STEPLOG == steps.txt && $WWHD_T60_TRACE == passes.txt ]] || exit 9\n'
                '[[ $WWHD_FORK_HYBRID_FPS == 0 || $WWHD_FORK_HYBRID_FPS == 144 ]] || exit 9\n'
                'exec python3 -B "$FIXTURE" --capture "$out" "$WWHD_FORK_HYBRID_FPS"\n')
            env = dict(os.environ, RUNNER=str(runner), FIXTURE=str(Path(__file__).resolve()), T60_HYBRID_FPS="144")
            for serial in ("0", "1"):
                with self.subTest(serial=serial):
                    cmd = ["zsh", str(HERE / "pair60.sh"), "/bin/true", tmp, tmp, str(root / serial),
                           ".1", "--hybrid", "--diagnostics-only"]
                    result = subprocess.run(cmd, env=dict(env, SERIAL=serial), capture_output=True, text=True)
                    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                    self.assertIn("no scenario acceptance verdict", result.stdout)
                    self.assertTrue((root / serial / "bHybrid" / "passes.txt").is_file())


if __name__ == "__main__":
    if len(sys.argv) == 4 and sys.argv[1] == "--capture":
        cap = int(sys.argv[3])
        capture(Path(sys.argv[2]), hybrid=bool(cap), cap=cap)
    else:
        suites = [unittest.defaultTestLoader.loadTestsFromTestCase(HybridPairTest)]
        if "--shell" in sys.argv:
            if shutil.which("zsh") is None:
                sys.exit("--shell requires zsh")
            suites.append(unittest.defaultTestLoader.loadTestsFromTestCase(HybridShellTest))
        sys.exit(not unittest.TextTestRunner(verbosity=2).run(unittest.TestSuite(suites)).wasSuccessful())
