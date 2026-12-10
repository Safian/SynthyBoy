#!/usr/bin/env python3
# SynthyBoy - paired regression gate of the import fidelity scores: two builds against the SAME saved reference takes.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Paired fidelity gate: render the cases with a build BEFORE and a build AFTER against the same saved reference takes and compare.

Usage: scripts/serum-gate.py --before BUILD --after BUILD --cohort-dir DIR --manifest FILE --serum-root DIR --preset-root DIR --out DIR
           (--cases LIST | --cohort NAME) [--threshold DB | spectrum=DB,envelope=DB,level=DB,side_mid=DB] [--tier T] [--table]
       scripts/serum-gate.py --before-json FILE --after-json FILE [--manifest FILE --cohort NAME | --cases LIST] [--threshold ...] [--table]
  BUILD is a build directory (holding tools/preset-render/synthyboy_ref_render and tools/serum-import/synthyboy_serum_import) or a worktree
  root (its build-dev is used). COHORT_DIR is the directory a serum-parity.py experiment run wrote (TIER/take-N/CASE/reference.wav,
  result.json). Each build imports every case and renders every saved take's note script (lead-in included); each render is scored with the
  scorer of serum-parity.py against the saved reference take of the same take number; the value of a case and measure is the p90 over its
  takes (the value serum-floor.py selection calls the gate value). Because the references are fixed files, the renders repeat bit for bit and
  the scorer is deterministic, the floor of the difference between the two builds is 0: any difference is the change between the builds.
  --cohort NAME takes the cases of that cohort of the manifest that exist in COHORT_DIR; --cases LIST (comma list or @FILE) overrides it.
  Calibration cases are those of the manifest with cohort "calibration"; with --before-json / --after-json (the files an earlier run wrote
  to OUT/before.json and OUT/after.json) nothing is rendered.
  Exit 1 when a calibration case is worse than its threshold on any measure (after minus before above the threshold of the measure; default
  0.05 dB) or when the median over the compared cases of any measure is worse (higher). Improvements are listed with the worse ones.
  Quiet on success: one summary line; the table (case, measure, before, after, delta) is printed on failure or with --table.
"""
import argparse
import importlib.util
import json
import statistics
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SPEC = importlib.util.spec_from_file_location("serum_floor", ROOT / "scripts" / "serum-floor.py")
FLOOR = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(FLOOR)
MEASURES = FLOOR.MEASURES
EPSILON = 1e-9


def parse_thresholds(text):
    """'0.05' for every measure or 'spectrum=0.1,envelope=0.05,...' (missing measures keep 0.05)."""
    out = {m: 0.05 for m in MEASURES}
    if "=" not in text:
        return {m: float(text) for m in MEASURES}
    for part in text.split(","):
        key, value = part.split("=")
        if key not in out:
            raise ValueError(f"unknown measure {key!r}")
        out[key] = float(value)
    return out


def compare_results(before, after, thresholds, calibration):
    """Rows (case, measure, before, after, delta) of the cases in both results, the failures and the median deltas."""
    rows, failures = [], []
    for case in sorted(set(before) & set(after)):
        for m in MEASURES:
            delta = after[case][m] - before[case][m]
            rows.append((case, m, before[case][m], after[case][m], delta))
            if case in calibration and delta > thresholds[m]:
                failures.append(f"{case} {m} worse by {delta:.3f} dB (threshold {thresholds[m]:.3f})")
    medians = {}
    for m in MEASURES:
        cases = sorted(set(before) & set(after))
        if not cases:
            continue
        medians[m] = (statistics.median(before[c][m] for c in cases), statistics.median(after[c][m] for c in cases))
        if medians[m][1] - medians[m][0] > EPSILON:
            failures.append(f"median {m} worse: {medians[m][0]:.4f} -> {medians[m][1]:.4f} dB")
    return rows, failures, medians


def build_binaries(build):
    for root in (Path(build), Path(build) / "build-dev"):
        native, importer = root / "tools/preset-render/synthyboy_ref_render", root / "tools/serum-import/synthyboy_serum_import"
        if native.is_file() and importer.is_file():
            return str(native.resolve()), str(importer.resolve())
    raise FileNotFoundError(f"{build}: synthyboy_ref_render and synthyboy_serum_import not found (build both targets first)")


def score_build(build, label, args, cases, presets):
    """{case: {measure: p90 over takes of the render against the saved reference of that take}}."""
    native, importer = build_binaries(build)
    cohort, work = Path(args.cohort_dir), Path(args.out) / label
    results = {}
    for case in cases:
        import_root = work / "imports" / case
        sbpreset = FLOOR.import_case(importer, args.serum_root, Path(args.preset_root) / presets[case], import_root)
        per_take = []
        for take, case_dir in FLOOR.take_dirs(cohort, args.tier, case):
            result = FLOOR.read_result(case_dir)
            preroll = result.get("preroll_frames", 0)
            wav = work / f"{case}.take-{take}.wav"
            FLOOR.render_take(native, args.tier, import_root, sbpreset, case, result, wav)
            reference, notes, rate = FLOOR.load_take(case_dir)
            signal = FLOOR.PARITY.wav(wav, rate, result["frames"] + preroll)[preroll:]
            per_take.append(FLOOR.scores_of(reference, signal, rate, notes))
            wav.unlink()
        FLOOR.shutil.rmtree(import_root, ignore_errors=True)
        results[case] = {m: FLOOR.p90([s[m] for s in per_take]) for m in MEASURES}
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--before")
    parser.add_argument("--after")
    parser.add_argument("--before-json")
    parser.add_argument("--after-json")
    parser.add_argument("--cohort-dir")
    parser.add_argument("--manifest")
    parser.add_argument("--serum-root")
    parser.add_argument("--preset-root")
    parser.add_argument("--out")
    parser.add_argument("--cases")
    parser.add_argument("--cohort")
    parser.add_argument("--threshold", default="0.05")
    parser.add_argument("--tier", default="high")
    parser.add_argument("--table", action="store_true")
    args = parser.parse_args()
    try:
        thresholds = parse_thresholds(args.threshold)
        manifest = json.loads(Path(args.manifest).read_text())["cases"] if args.manifest else []
        by_cohort = {c["id"]: c.get("cohort") for c in manifest}
        calibration = {c for c, name in by_cohort.items() if name == "calibration"}
        rendering = bool(args.before and args.after)
        if rendering:
            for name in ("cohort_dir", "manifest", "serum_root", "preset_root", "out"):
                if not getattr(args, name):
                    parser.error(f"--{name.replace('_', '-')} is needed to render")
            Path(args.out).mkdir(parents=True, exist_ok=True)
            if args.cases:
                cases = FLOOR.case_list(Path(args.cohort_dir), args.tier, args.cases)
            elif args.cohort:
                saved = set(FLOOR.case_list(Path(args.cohort_dir), args.tier, None))
                cases = [c["id"] for c in manifest if c.get("cohort") == args.cohort and c["id"] in saved]
            else:
                parser.error("give --cases or --cohort")
            presets = FLOOR.manifest_presets(args.manifest)
            before = score_build(args.before, "before", args, cases, presets)
            after = score_build(args.after, "after", args, cases, presets)
            (Path(args.out) / "before.json").write_text(json.dumps(before, indent=2) + "\n")
            (Path(args.out) / "after.json").write_text(json.dumps(after, indent=2) + "\n")
        elif args.before_json and args.after_json:
            before, after = (json.loads(Path(p).read_text()) for p in (args.before_json, args.after_json))
            wanted = FLOOR.case_list(Path("."), args.tier, args.cases) if args.cases else None
            if wanted is None and args.cohort:
                wanted = [c for c, name in by_cohort.items() if name == args.cohort]
            if wanted is not None:
                before, after = ({c: v for c, v in d.items() if c in wanted} for d in (before, after))
        else:
            parser.error("give --before and --after (builds) or --before-json and --after-json")
    except (FileNotFoundError, ValueError, KeyError) as error:
        print(f"serum-gate: {error}", file=sys.stderr)
        return 2
    rows, failures, medians = compare_results(before, after, thresholds, calibration)
    changed = [r for r in rows if abs(r[4]) > EPSILON]
    improved = sum(1 for r in changed if r[4] < 0)
    if failures or args.table:
        print("| case | measure | before | after | delta |")
        print("|---|---|---|---|---|")
        for case, m, b, a, d in changed:
            print(f"| {case} | {m} | {b:.4f} | {a:.4f} | {d:+.4f} |")
        for m, (b, a) in medians.items():
            print(f"| median | {m} | {b:.4f} | {a:.4f} | {a - b:+.4f} |")
    for failure in failures:
        print(f"FAIL {failure}")
    cases = len({r[0] for r in rows})
    print(f"serum-gate: {'FAIL' if failures else 'ok'}: {cases} cases, {len(failures)} regressions, "
          f"{improved} measures improved, {len(changed) - improved} worse")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
