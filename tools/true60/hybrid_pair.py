"""Hybrid 60 acceptance and 30 Hz motion references for compare60.py."""

import argparse
from collections import defaultdict
from fractions import Fraction
import json
import math
from pathlib import Path
import re


MODE = re.compile(r"\[hybrid\] (fixed 60|off), output cap (\d+)\b")
HYBRID_MARKER = re.compile(r"\[hybrid\] fixed 60\b|\[hybrid-test\]")
ORIGIN = re.compile(r"\[test\] origin[^\n]*logic step (\d+)")
END = re.compile(r"\[test\] t=(\d+(?:\.\d+)?) s: end\b")
BAD_LOG = re.compile(r"\b(?:halt(?:ed)?|crash(?:ed)?|assert(?:ion)?|fatal)\b", re.I)
NONFINITE = re.compile(r"\b(?:nan|inf(?:inity)?)\b", re.I)
HALF_PAIR = [(0, 0.5), (1, 0.5)]


class FailedCheck(Exception):
    """A measured violation."""


def hybrid_capture(run, log=None):
    """Recognize Hybrid before the legacy comparator can interpret its dt."""
    run = Path(run)
    if log is None and (run / "log").is_file():
        log = (run / "log").read_text(errors="replace")
    if HYBRID_MARKER.search(log or ""):
        return True
    for name, key in (("options.json", "WWHD_FORK_HYBRID_FPS"), ("perf.json", "mode")):
        try:
            value = json.loads((run / name).read_text(encoding="utf-8-sig"))
        except (OSError, ValueError):
            continue
        if isinstance(value, dict):
            marker = str(value.get(key, "")).lower()
            if name == "options.json" and ("WWHD_TEST_HYBRID_SWITCH" in value or
                                           re.match(r"^\s*\+?0*[1-9]", marker)):
                return True
            if name == "perf.json" and marker.startswith(("hybrid", "hopshybrid", "switch")):
                return True
    return False


def run_info(run, *, hybrid):
    log = (run / "log").read_text(errors="replace")
    if hybrid:
        modes = MODE.findall(log)
        if not modes or any(mode != "fixed 60" or not 60 <= int(cap) <= 240 for mode, cap in modes):
            raise ValueError(f"{run}: expected fixed Hybrid 60 mode throughout the capture")
        if "[hybrid-test]" in log or len(set(modes)) != 1:
            raise ValueError(f"{run}: use a fixed-mode, fixed-cap capture")
    elif hybrid_capture(run, log):
        raise ValueError(f"{run}: A must be a 30 Hz motion reference")
    for line in log.splitlines():
        if BAD_LOG.search(line):
            message = f"{run}/log: {line.strip()[:160]}"
            if hybrid:
                raise FailedCheck(message)
            raise ValueError(message)
    origins, stops = ORIGIN.findall(log), END.findall(log)
    if len(origins) != 1 or len(stops) != 1 or not (run / "test_done").is_file():
        raise ValueError(f"{run}: require one origin, one scenario end and test_done")
    receipt = run / "perf.json"
    if receipt.is_file():
        status = load_json(receipt)
        if (not isinstance(status, dict) or status.get("done") is not True
                or type(status.get("timeout")) is not bool or type(status.get("exitCode")) is not int):
            raise ValueError(f"{receipt}: incomplete process completion receipt")
        if status["timeout"] or status["exitCode"] != 0:
            error = FailedCheck if hybrid else ValueError
            raise error(f"{receipt}: timeout={status['timeout']}, exitCode={status['exitCode']}")
    return int(origins[0]), Fraction(stops[0])


def rows(run, name):
    with (run / name).open(encoding="ascii") as stream:
        for line, raw in enumerate(stream, 1):
            fields = raw.split()
            if fields:
                yield f"{run}/{name}:{line}", fields


def steps(run, first, last, *, hybrid):
    groups = defaultdict(list)
    previous = 0
    for where, fields in rows(run, "steps.txt"):
        try:
            step, full = map(int, fields[:2])
            dt = float(fields[2])
            if len(fields) != 3 or full not in (0, 1) or step < previous:
                raise ValueError
        except (IndexError, ValueError):
            raise ValueError(f"{where}: invalid step record") from None
        previous = step
        if first <= step <= last:
            if not math.isfinite(dt):
                error = FailedCheck if hybrid else ValueError
                raise error(f"{where}: nonfinite dt at logic ID {step}")
            groups[step].append((full, dt))
    expected = HALF_PAIR if hybrid else [(1, 1.0)]
    for step in range(first, last + 1):
        actual = groups.get(step)
        if actual is None:
            raise ValueError(f"{run}/steps.txt: missing logic ID {step}")
        if actual != expected:
            error = FailedCheck if hybrid else ValueError
            raise error(f"{run}/steps.txt: logic ID {step}, expected {expected}, observed {actual}")


def passes(run, first, last):
    groups = defaultdict(list)
    previous = None
    previous_step = 0
    for where, fields in rows(run, "passes.txt"):
        try:
            serial, logic, full, sub, n, world = map(int, fields)
            if serial < 1 or logic < 0 or full not in (0, 1) or world not in (0, 1):
                raise ValueError
        except ValueError:
            raise ValueError(f"{where}: invalid pass record") from None
        if previous is not None and serial != previous + 1:
            raise ValueError(f"{where}: missing or out-of-order pass serial {serial} after {previous}")
        previous = serial
        step = logic + 1 - full
        if step < previous_step:
            raise ValueError(f"{where}: out-of-order pass logic ID {step} after {previous_step}")
        previous_step = step
        if first <= step <= last:
            groups[step].append((serial, full, sub, n))
    game_passes = {}
    for step in range(first, last + 1):
        group = groups.get(step)
        if group is None:
            raise ValueError(f"{run}/passes.txt: missing logic ID {step}")
        actual = [(full, sub, n) for _, full, sub, n in group if full or sub != -1]
        if actual != [(0, 0, 2), (1, 1, 2)] or group[-1][1] != 1 or any(n != 2 for _, _, _, n in group):
            raise FailedCheck(f"{run}/passes.txt: invalid Hybrid pass sequence at logic ID {step}: {group}")
        game_passes[step] = {full: serial for serial, full, sub, _ in group if full or sub != -1}
    return game_passes


def actor_trace(run, name, first, last, game_passes=None):
    link = name == "trace.txt"
    full_col, xyz, width = (3, 6, 18) if link else (2, 5, 12)
    full_rows, halves = {}, {}
    seen = set()
    for where, fields in rows(run, name):
        if not link and fields[0] == "m100":  # camera extension line
            if NONFINITE.search(" ".join(fields)):
                raise FailedCheck(f"{where}: nonfinite camera state")
            continue
        try:
            serial, step = map(int, fields[:2])
            if len(fields) < width:
                raise ValueError
            full = int(fields[full_col])
            dt = float(fields[full_col + 1])
            state = int(fields[xyz - 1])  # procedure or camera follow flag
            numbers = [float(value) for value in fields[xyz:width]]
            if full not in (0, 1):
                raise ValueError
        except ValueError:
            raise ValueError(f"{where}: invalid actor record") from None
        if not all(math.isfinite(v) for v in numbers) or NONFINITE.search(" ".join(fields)):
            raise FailedCheck(f"{where}: nonfinite actor state")
        if not first <= step <= last:
            continue
        if not math.isfinite(dt):
            raise FailedCheck(f"{where}: nonfinite actor dt at logic ID {step}")
        if game_passes is not None:
            if dt != 0.5 or game_passes[step].get(full) != serial or (step, full) in seen:
                raise FailedCheck(f"{where}: wrong or repeated actor execute at logic ID {step}, full={full}")
        elif dt != 1 or full != 1 or (step, full) in seen:
            raise ValueError(f"{where}: invalid control actor execute at logic ID {step}")
        seen.add((step, full))
        if full:
            full_rows[step - first + 1] = [state, *numbers]
        else:
            halves[step - first + 1] = numbers[:3]
    if len(full_rows) != last - first + 1:
        missing = next(i for i in range(1, last - first + 2) if i not in full_rows)
        raise ValueError(f"{run}/{name}: missing full actor sample at logic ID {first + missing - 1}")
    if game_passes is not None and len(seen) != 2 * len(full_rows):
        raise ValueError(f"{run}/{name}: missing half-step actor sample (use a dedicated check for held actors)")
    return full_rows, halves


# Order and decimal precision from trace_link / trace_camera in game_hooks.cpp.
# At most one last printed unit for two rounded observations. Discrete fields
# are exact. Raw tick, draw serial, guest clock and dt are deliberately excluded.
COLUMNS = {
    "link": "procedure x y z speedF vx vy vz yaw direction animation rate normal".split(),
    "camera": "follow x y z centerX centerY centerZ fov".split(),
}


def matches(field, a, b):
    if field in ("procedure", "follow", "yaw", "direction"):
        return a == b
    unit = .0001 if field in ("speedF", "vx", "vy", "vz") else .001
    return abs(a - b) <= unit + 1e-10


def report_differences(a, b, first_a, first_b, frames, game_passes, diagnostics):
    differences, midpoints = {}, {}
    for name, actor in (("trace.txt", "link"), ("cam.txt", "camera")):
        measured, midpoints[actor] = actor_trace(b, name, first_b, first_b + frames - 1, game_passes)
        try:
            control, _ = actor_trace(a, name, first_a, first_a + frames - 1)
        except (OSError, ValueError, FailedCheck) as exc:
            if not diagnostics:
                raise ValueError(f"invalid 30 Hz {actor} control: {exc}") from exc
            print(f"30 Hz {actor} unavailable: {exc}")
            continue
        distance, frame = max((math.dist(measured[f][1:4], control[f][1:4]), f) for f in control)
        print(f"30 Hz {actor}: max position delta {distance:.5g} at frame {frame}")
        for f in control:
            for field, x, y in zip(COLUMNS[actor], control[f], measured[f]):
                if not matches(field, x, y):
                    differences[actor, f, field] = (x, y)
    if differences:
        key = next(iter(differences))
        print(f"{len(differences)} changed fields, first {key}: {differences[key]}")
    return differences, midpoints


def check_midpoints(spec, measured):
    # A chord between endpoints is not a general motion reference.
    targets = spec["midpoints"]
    fields(targets, "link camera", "midpoints")
    for actor, samples in measured.items():
        expected = targets[actor]
        if not isinstance(expected, list) or len(expected) != spec["frames"]:
            raise ValueError(f"{actor}: need one predicted midpoint per interval")
        for f, xyz in enumerate(expected, 1):
            if not isinstance(xyz, list) or len(xyz) != 3:
                raise ValueError(f"{actor}: need midpoint XYZ for interval {f}")
            for axis, target, got in zip("xyz", xyz, samples[f]):
                if not matches(axis, number(target, actor), got):
                    raise FailedCheck(f"{actor}: midpoint {f} {axis} expected {target}, observed {got}")


def check_responses(differences, spec, emitted):
    """Require independent predictions for individual consequences, never a cutoff."""
    rules = spec.get("responses", [])
    if not isinstance(rules, list):
        raise ValueError("responses: expected an array")
    remaining = dict(differences)
    seen = set()
    for i, rule in enumerate(rules):
        label = f"responses[{i}]"
        fields(rule, "cause actor frame field stock hybrid basis", label)
        actor, frame, field = rule["actor"], rule["frame"], rule["field"]
        if (not isinstance(actor, str) or actor not in COLUMNS or field not in COLUMNS[actor]
                or type(frame) is not int or not 1 <= frame <= spec["frames"]):
            raise ValueError(f"{label}: unknown actor, field or frame")
        key = actor, frame, field
        if key in seen or not isinstance(rule["basis"], str) or not rule["basis"].strip():
            raise ValueError(f"{label}: duplicate prediction or missing independent basis")
        seen.add(key)
        cause = rule["cause"]
        if (not isinstance(cause, list) or len(cause) != 2 or not all(isinstance(s, str) for s in cause)
                or cause[0] not in ("contact", "input", "crossing") or tuple(cause) not in emitted):
            raise ValueError(f"{label}: identify a measured contact, input or crossing")
        lo, hi = spec["events"][cause[0]][cause[1]]["time_s"]
        # The interaction must be resolved strictly between two stock polls.
        interval = math.floor(lo * 30)
        if not interval / 30 < lo <= hi < (interval + 1) / 30:
            raise ValueError(f"{label}: cause needs a window inside one stock interval")
        if emitted[tuple(cause)][0] > frame / 30:
            raise FailedCheck(f"{label}: change precedes its cause")
        expected = [number(rule[k], label) for k in ("stock", "hybrid")]
        actual = remaining.pop(key, None)
        if actual is None or not all(matches(field, x, y) for x, y in zip(actual, expected)):
            raise FailedCheck(f"{label}: wrong or absent response at {key}, expected {expected}, got {actual}")
    if remaining:
        key = next(iter(remaining))
        raise FailedCheck(f"unexplained divergence at {key}: stock and Hybrid {remaining[key]}")


def unique_object(pairs):
    obj = {}
    for key, value in pairs:
        if key in obj:
            raise ValueError(f"duplicate JSON key {key!r}")
        obj[key] = value
    return obj


def load_json(path):
    try:
        return json.loads(path.read_text(encoding="utf-8-sig"), object_pairs_hook=unique_object)
    except ValueError as exc:
        raise ValueError(f"{path}: {exc}") from None


def fields(obj, required, label, optional=()):
    required = set(required.split())
    if not isinstance(obj, dict) or required - obj.keys() or obj.keys() - required - set(optional):
        raise ValueError(f"{label}: expected fields {', '.join(sorted(required))}"
                         + (f" (optional {', '.join(optional)})" if optional else ""))


def named_map(obj, label):
    if not isinstance(obj, dict) or any(not key.strip() for key in obj):
        raise ValueError(f"{label}: expected object with nonempty names")
    return obj


def number(value, label):
    if type(value) not in (float, int) or not math.isfinite(value):
        raise ValueError(f"{label}: expected a finite number")
    return value


def bounds(pair, label):
    if not isinstance(pair, list) or len(pair) != 2:
        raise ValueError(f"{label}: expected inclusive [min, max]")
    lo, hi = (number(v, label) for v in pair)
    if lo > hi:
        raise ValueError(f"{label}: minimum exceeds maximum")
    return lo, hi


def event_order(spec):
    from graphlib import CycleError, TopologicalSorter

    graph = {}
    for channel, rules in named_map(spec["events"], "expected events").items():
        for key, rule in named_map(rules, channel).items():
            label = f"{channel}/{key}"
            fields(rule, "time_s", label, ("value", "after"))
            lo, hi = bounds(rule["time_s"], f"{label} time_s")
            if lo < 0 or hi > spec["frames"] / 30:
                raise ValueError(f"{label}: reference time outside scenario window")
            if "value" in rule:
                bounds(rule["value"], f"{label} value")
            parents = rule.get("after", [])
            if not isinstance(parents, list) or any(
                    not isinstance(p, list) or len(p) != 2 or any(not isinstance(s, str) for s in p)
                    for p in parents):
                raise ValueError(f"{label}: after must list [channel, id] references")
            graph[channel, key] = [tuple(p) for p in parents]
    for node, parents in graph.items():
        for parent in parents:
            if parent not in graph:
                raise ValueError(f"{'/'.join(node)}: undeclared predecessor {'/'.join(parent)}")
    try:
        TopologicalSorter(graph).prepare()
    except CycleError:
        raise ValueError("Hybrid contract: cyclic event order") from None
    return graph


def check_evidence(spec, evidence, origin):
    order = event_order(spec)
    fields(evidence, "schema scenario origin_step frames source metrics events", "Hybrid observations")
    for name, want in (("schema", 1), ("scenario", spec["scenario"]), ("origin_step", origin),
                       ("frames", spec["frames"])):
        got = evidence[name]
        if type(got) is not type(want) or got != want:
            raise ValueError(f"Hybrid observations: {name}={got!r}, expected {want!r}")
    if not isinstance(evidence["source"], str) or not evidence["source"].strip():
        raise ValueError("Hybrid observations: source must identify the capture or extractor")
    violations = []

    def compare(label, got, expected):
        lo, hi = expected
        if not lo <= got <= hi:
            violations.append(f"{label}: observed {got:g}, expected [{lo:g}, {hi:g}]")

    for channel in ("metrics", "events"):
        seen = named_map(evidence[channel], f"observed {channel}")
        required = spec[channel]
        if seen.keys() != required.keys():
            raise ValueError(f"observed {channel}: missing {sorted(required.keys() - seen.keys())}, "
                             f"undeclared {sorted(seen.keys() - required.keys())}")
    for name, limits in spec["metrics"].items():
        compare(name, number(evidence["metrics"][name], name), bounds(limits, name))

    end = spec["frames"] / 30
    emitted = {}
    serials = set()
    for channel, wanted in spec["events"].items():
        events = evidence["events"][channel]
        if not isinstance(events, list):
            raise ValueError(f"{channel}: expected an array of observed events")
        seen = set()
        for index, event in enumerate(events):
            fields(event, "id time_s", f"{channel}[{index}]", ("value", "seq"))
            key = event["id"]
            time = number(event["time_s"], f"{channel}[{index}] time_s")
            if not isinstance(key, str) or not key.strip() or not 0 <= time <= end:
                raise ValueError(f"{channel}[{index}]: invalid event ID or time outside scenario window")
            label = f"{channel}/{key}"
            value = number(event["value"], label) if "value" in event else None
            seq = event.get("seq")
            if "seq" in event:
                if type(seq) is not int or seq < 0 or seq in serials:
                    raise ValueError(f"{label}: seq must be a unique nonnegative emission ordinal")
                serials.add(seq)
            if key in seen:
                violations.append(f"{label}: duplicate event at {time:g} s")
            else:
                emitted[channel, key] = time, seq
            seen.add(key)
            rule = wanted.get(key)
            if rule is None:
                violations.append(f"{label}: unexpected event at {time:g} s")
                continue
            compare(f"{label} time_s", time, rule["time_s"])
            if "value" in rule:
                if value is None:
                    raise ValueError(f"{label}: missing event value")
                compare(f"{label} value", value, rule["value"])
        for key in sorted(wanted.keys() - seen):
            violations.append(f"{channel}/{key}: missing expected event")
    for node, parents in order.items():
        if node not in emitted:
            continue
        time, seq = emitted[node]
        for parent in parents:
            if parent not in emitted:
                continue
            before, before_seq = emitted[parent]
            label = f"{'/'.join(node)} after {'/'.join(parent)}"
            if before == time and (before_seq is None or seq is None):
                raise ValueError(f"{label}: tied timestamps need emission seq for both events")
            if before > time or (before_seq is not None and seq is not None and before_seq >= seq):
                violations.append(f"{label}: wrong event order at {before:g} s and {time:g} s")
    if violations:
        raise FailedCheck("\n  ".join(violations))
    return emitted


def main(argv):
    parser = argparse.ArgumentParser(prog="compare60.py", allow_abbrev=False,
                                     description="Experimental Hybrid 60 validation. See HYBRID.md.")
    parser.add_argument("control", type=Path)
    parser.add_argument("hybrid_run", type=Path)
    parser.add_argument("end", nargs="?", help="elapsed seconds, in whole 30 Hz frame intervals")
    parser.add_argument("--hybrid", required=True, action="store_true")
    verdict = parser.add_mutually_exclusive_group()
    verdict.add_argument("--hybrid-spec", type=Path)
    verdict.add_argument("--uninterrupted", action="store_true", help="require preserved common-time actor samples")
    verdict.add_argument("--diagnostics-only", action="store_true", help="check capture integrity and report differences")
    args = parser.parse_args(argv)
    label = "Hybrid diagnostics" if args.diagnostics_only else "Hybrid acceptance"
    try:
        a, b = args.control, args.hybrid_run
        oa, end_a = run_info(a, hybrid=False)
        ob, end_b = run_info(b, hybrid=True)
        if args.end is None:
            # The runtime logs completion to three decimal places.
            frames = round(min(end_a, end_b) * 30)
        else:
            count = Fraction(args.end) * 30
            if count.denominator != 1:
                raise ValueError("END must span whole 30 Hz frame intervals")
            frames = int(count)
        if frames < 1 or Fraction(frames, 30) > min(end_a, end_b) + Fraction(1, 2000):
            raise ValueError("requested window exceeds the completed scenario")
        steps(a, oa + 1, oa + frames, hybrid=False)
        steps(b, ob + 1, ob + frames, hybrid=True)
        game_passes = passes(b, ob + 1, ob + frames)
        print(f"Hybrid cadence: {frames} complete frames with two half steps each")
        if not args.diagnostics_only and any((r / "input.txt").is_file() for r in (a, b)):
            scripts = [[row for _, row in rows(r, "input.txt")] for r in (a, b)]
            if scripts[0] != scripts[1]:
                raise ValueError("different scripted inputs: require matching initial conditions and input timing")
        delta, midpoints = report_differences(a, b, oa + 1, ob + 1, frames, game_passes, args.diagnostics_only)
        if args.uninterrupted:
            check_responses(delta, {}, {})
            print("PASS common-time motion and state (no scenario acceptance verdict)")
            return 0
        if args.diagnostics_only:
            print("Hybrid diagnostics: complete (no scenario acceptance verdict)")
            return 0
        if args.hybrid_spec is None:
            raise ValueError("provide --hybrid-spec and B/hybrid-evidence.json for scenario acceptance")
        spec = load_json(args.hybrid_spec)
        fields(spec, "schema scenario frames reference_hz reference metrics events midpoints", "Hybrid contract", ("responses",))
        for key, want in (("schema", 1), ("frames", frames), ("reference_hz", 1000)):
            if type(spec[key]) is not int or spec[key] != want:
                raise ValueError(f"Hybrid contract: {key} must be {want}")
        for key in ("scenario", "reference"):
            if not isinstance(spec[key], str) or not spec[key].strip():
                raise ValueError(f"Hybrid contract: {key} must identify the scenario or reference")
        metrics = named_map(spec["metrics"], "expected metrics")
        events = named_map(spec["events"], "expected events")
        if not metrics and not events:
            raise ValueError("Hybrid contract: no scenario checks")
        emitted = check_evidence(spec, load_json(b / "hybrid-evidence.json"), ob)
        check_responses(delta, spec, emitted)
        check_midpoints(spec, midpoints)
    except FailedCheck as exc:
        print(f"{label}: FAIL\n  {exc}")
        return 1
    except (OSError, ValueError, ArithmeticError) as exc:
        print(f"{label}: INCOMPLETE\n  {exc}")
        return 2
    print(f"Hybrid acceptance: PASS for {spec['scenario']} ({frames} frames)")
    return 0
