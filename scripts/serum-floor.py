#!/usr/bin/env python3
# SynthyBoy - measurement floor of the import fidelity scores: take against take, render against render.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Measurement floor of the preset parity scores (spectrum, envelope, level, side/mid) with the scorer of scripts/serum-parity.py.

Usage: scripts/serum-floor.py COMMAND ... (every command takes the cohort directory, the one a serum-parity.py experiment run wrote: TIER/take-N/CASE/)
  reference COHORT_DIR [--cases LIST] [--tier T] [--json FILE]
      Reference floor: every saved take scored against every other saved take of the same case (each take once as the reference, once as the
      native), after the lead-in; per case the number of takes and the p90 / max of each measure over the ordered pairs. The takes of a case
      have different lead-ins, so this is the spread between histories.
  repeat COHORT_DIR --runner RUNNER --serum-root DIR --preset-root DIR --manifest FILE --out DIR [--cases LIST] [--takes N,N] [--tier T]
      Capture again with the same note script, length and environment as the saved take and compare the PCM with the saved capture (sha256).
      A capture that differs is stored read-only in OUT; a manifest with every sha256 is written next to them (repeat.manifest.json).
  native COHORT_DIR --manifest FILE --native BIN --importer BIN --serum-root DIR --preset-root DIR --out DIR [--cases LIST] [--tier T]
      Native floor: import each case once, render every saved take's note script twice in separate processes with the current build,
      compare the two renders sample by sample (identical, or the largest difference and the score of render 2 against render 1).
      The first render of each take is kept in OUT/TIER/take-N/CASE.wav; OUT/native.json holds the table.
  selection COHORT_DIR --native-dir OUT [--cases LIST] [--tier T] [--json FILE]
      Take-selection effect: the native render of take 1 scored against each saved reference take; per case the spread (max - min) of
      each measure over the reference takes, and the gate value (p90 over takes) with the render of each take against its own reference.
  history COHORT_DIR --native-dir OUT [--cases LIST] [--tier T] [--json FILE]
      Native history floor: the take-vs-take p90 of the native renders of the takes (written by native), computed as for reference, and the
      difference native minus reference per case and measure.
  history-summary FILE...
      The median / worst / flagged lines of earlier history --json files pooled (all cohorts together).
  summary --reference FILE... --native-json FILE... --selection FILE...
      The combined table, the median floors, the fraction of cases with a floor above 0.2 dB and the verdict per measure for a 0.05 dB decision.
  LIST is a comma list of case ids, or @FILE with one id per line (default: every case of the cohort directory).
"""
import argparse
import hashlib
import importlib.util
import json
import os
import shutil
import statistics
import subprocess
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent.parent
MEASURES = ("spectrum", "envelope", "level", "side_mid")


def load_parity():
    spec = importlib.util.spec_from_file_location("serum_parity", ROOT / "scripts" / "serum-parity.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


PARITY = load_parity()


def scores_of(reference, native, rate, notes):
    s = PARITY.metrics(reference, native, rate, notes=notes)
    return {"spectrum": s["spectrum_db"], "envelope": s["envelope_db"], "level": s["abs_level_delta_db"],
            "side_mid": abs(s["stereo"]["side_mid_delta_db"])}


def case_list(cohort, tier, spec):
    if spec and spec.startswith("@"):
        return [line.strip() for line in Path(spec[1:]).read_text().splitlines() if line.strip()]
    if spec:
        return [c for c in spec.split(",") if c]
    first = cohort / tier / "take-1"
    return sorted(p.name for p in first.iterdir() if p.is_dir())


def take_dirs(cohort, tier, case):
    found = []
    for take_dir in sorted((cohort / tier).glob("take-*"), key=lambda p: int(p.name.split("-")[1])):
        if (take_dir / case / "result.json").is_file():
            found.append((int(take_dir.name.split("-")[1]), take_dir / case))
    return found


def read_result(case_dir):
    return json.loads((case_dir / "result.json").read_text())


def load_take(case_dir, kind="reference"):
    """The post-lead-in stereo signal of a saved take (kind reference or native) and its note list."""
    result = read_result(case_dir)
    rate, preroll = result["sample_rate"], result.get("preroll_frames", 0)
    frames = result["frames"] + preroll
    return PARITY.wav(case_dir / f"{kind}.wav", rate, frames)[preroll:], result["notes"], rate


def p90(values):
    return float(np.quantile(values, .90)) if values else None


def reference_floor(cohort, tier, cases, loader=None):
    """Take-vs-take p90 per case; loader(take, case_dir, case) returns (signal, notes, rate), default the saved reference take."""
    rows = {}
    for case in cases:
        takes = take_dirs(cohort, tier, case)
        row = {"takes": len(takes)}
        if len(takes) >= 2:
            signals = [loader(t, d, case) if loader else load_take(d) for t, d in takes]
            pairs = []
            for i, (a, notes, rate) in enumerate(signals):
                for j, (b, _, _) in enumerate(signals):
                    if i != j:
                        pairs.append(scores_of(a, b, rate, notes))
            for m in MEASURES:
                values = [p[m] for p in pairs]
                row[m] = {"p90": p90(values), "max": max(values), "median": float(np.median(values))}
        rows[case] = row
    return rows


def fmt(value):
    return "-" if value is None else f"{value:.3f}"


def print_table(rows, columns):
    print("| case | " + " | ".join(name for name, _ in columns) + " |")
    print("|---|" + "---|" * len(columns))
    for case, row in rows.items():
        print(f"| {case} | " + " | ".join(fn(row) for _, fn in columns) + " |")


def cmd_reference(args):
    cohort = Path(args.cohort_dir)
    rows = reference_floor(cohort, args.tier, case_list(cohort, args.tier, args.cases))
    print_table(rows, [("takes", lambda r: str(r["takes"]))] +
                [(m, (lambda m: lambda r: fmt(r[m]["p90"] if m in r else None))(m)) for m in MEASURES])
    missing = [c for c, r in rows.items() if r["takes"] < 2]
    print(f"cases without a second take: {', '.join(missing) if missing else 'none'}")
    if args.json:
        Path(args.json).write_text(json.dumps(rows, indent=2) + "\n")


def sha256(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def note_spec(result):
    rate = result["sample_rate"]
    notes = result.get("render_notes", result["notes"])
    return ",".join(f"{k}:{v}:{s / rate:.15g}:{(e - s) / rate:.15g}" for k, v, s, e in notes)


def run_env(result):
    return {**os.environ, "AB_SAMPLE_RATE": str(result["sample_rate"]), "AB_FORMAT": result["format"],
            "AB_BPM": str(result["bpm"]), "AB_TRANSPORT_PLAYING": "1" if result["transport_playing"] else "0"}


def manifest_presets(manifest):
    data = json.loads(Path(manifest).read_text())
    return {c["id"]: c["preset"] for c in data["cases"]}


def cmd_repeat(args):
    cohort, out = Path(args.cohort_dir), Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    presets = manifest_presets(args.manifest)
    wanted = {int(t) for t in args.takes.split(",")} if args.takes else None
    entries = []
    for case in case_list(cohort, args.tier, args.cases):
        for take, case_dir in take_dirs(cohort, args.tier, case):
            if wanted and take not in wanted:
                continue
            result = read_result(case_dir)
            frames = result["frames"] + result.get("preroll_frames", 0)
            tmp = out / f"{case}.take-{take}.wav"
            command = [args.runner, "--preset", str(Path(args.preset_root) / presets[case]), "--out", str(tmp), "--id", case,
                       "--notes", note_spec(result), "--length", str(frames / result["sample_rate"]), "--timeout", "45"]
            done = subprocess.run(command, env=run_env(result), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            if done.returncode:
                entries.append({"case": case, "take": take, "status": f"runner exit {done.returncode}"})
                continue
            fresh, saved = sha256(tmp), sha256(case_dir / "reference.wav")
            same = fresh == saved
            entry = {"case": case, "take": take, "saved_sha256": saved, "fresh_sha256": fresh, "identical": same}
            if same:
                tmp.unlink()
            else:
                tmp.chmod(0o444)
                entry["file"] = tmp.name
            entries.append(entry)
    (out / "repeat.manifest.json").write_text(json.dumps(entries, indent=2) + "\n")
    differing = [e for e in entries if e.get("identical") is False or "status" in e]
    print(f"repeat: {len(entries)} captures, {len(entries) - len(differing)} identical to the saved take, {len(differing)} not")
    for e in differing:
        print(f"  {e['case']} take {e['take']}: {e.get('status', 'differs')}")
    return 1 if differing else 0


def import_case(importer, serum_root, source, import_root):
    """Import one source preset below IMPORT_ROOT (presets/ and content/); returns the path of the imported preset."""
    (import_root / "presets").mkdir(parents=True, exist_ok=True)
    subprocess.run([importer, "--in", str(source), "--out", str(import_root / "presets"), "--content-dir",
                    str(import_root / "content"), "--report", "--serum-root", serum_root],
                   check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return import_root / "presets" / f"{Path(source).stem}.sbpreset"


def render_take(native, tier, import_root, sbpreset, case, result, wav_path, overrides=None):
    """Render the note script of one saved take (lead-in included) with the native renderer into WAV_PATH."""
    frames = result["frames"] + result.get("preroll_frames", 0)
    wav_path.parent.mkdir(parents=True, exist_ok=True)
    tsv = wav_path.with_suffix(".tsv")
    fields = [case, str(sbpreset), note_spec(result), str(frames / result["sample_rate"]), str(wav_path)]
    if overrides:
        fields.append(";".join(overrides))
    tsv.write_text("\t".join(fields) + "\n")
    command = [native, "--manifest", str(tsv), "--user-dir", str(import_root), "--tier", tier, "--sr", str(result["sample_rate"])]
    if result["bpm"] != 120:
        command += ["--bpm", str(result["bpm"])]
    if result["transport_playing"]:
        command.append("--playing")
    try:
        subprocess.run(command, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    finally:
        tsv.unlink(missing_ok=True)


def cmd_native(args):
    cohort, out = Path(args.cohort_dir), Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    presets = manifest_presets(args.manifest)
    table = {}
    for case in case_list(cohort, args.tier, args.cases):
        takes = take_dirs(cohort, args.tier, case)
        import_root = out / "imports" / case
        sbpreset = import_case(args.importer, args.serum_root, Path(args.preset_root) / presets[case], import_root)
        row = {}
        for take, case_dir in takes:
            result = read_result(case_dir)
            frames = result["frames"] + result.get("preroll_frames", 0)
            renders = []
            for rep in (1, 2):
                wav_path = out / args.tier / f"take-{take}" / f"{case}.r{rep}.wav"
                render_take(args.native, args.tier, import_root, sbpreset, case, result, wav_path)
                renders.append(wav_path)
            same = sha256(renders[0]) == sha256(renders[1])
            entry = {"identical": same, "sha256": sha256(renders[0])}
            if same:
                renders[1].unlink()
            else:
                preroll = result.get("preroll_frames", 0)
                a = PARITY.wav(renders[0], result["sample_rate"], frames)
                b = PARITY.wav(renders[1], result["sample_rate"], frames)
                diff = np.abs(a - b)
                first = int(np.argmax(np.any(diff > 0, axis=1)))
                entry.update(max_abs_difference=float(diff.max()), differing_frames=int(np.sum(np.any(diff > 0, axis=1))),
                             first_differing_frame=first, first_differing_after_lead_in=first - preroll,
                             scores=scores_of(a[preroll:], b[preroll:], result["sample_rate"], result["notes"]))
            entry["file"] = str(renders[0].relative_to(out))
            row[str(take)] = entry
        table[case] = row
        shutil.rmtree(import_root / "content", ignore_errors=True)
        print(f"{case}: " + ", ".join(f"take {t} {'identical' if e['identical'] else 'DIFFERENT'}" for t, e in row.items()))
    (out / "native.json").write_text(json.dumps(table, indent=2) + "\n")
    bad = sum(1 for r in table.values() for e in r.values() if not e["identical"])
    print(f"native: {sum(len(r) for r in table.values())} take renders compared, {bad} not bit-identical")
    return 1 if bad else 0


def cmd_selection(args):
    cohort, native_dir = Path(args.cohort_dir), Path(args.native_dir)
    table = json.loads((native_dir / "native.json").read_text())
    rows = {}
    for case in case_list(cohort, args.tier, args.cases):
        if case not in table:
            continue
        refs = take_dirs(cohort, args.tier, case)
        first_native = native_dir / table[case]["1"]["file"]
        _, notes0, rate = load_take(refs[0][1])
        result0 = read_result(refs[0][1])
        frames0 = result0["frames"] + result0.get("preroll_frames", 0)
        native1 = PARITY.wav(first_native, rate, frames0)[result0.get("preroll_frames", 0):]
        single = []
        for take, case_dir in refs:
            reference, notes, _ = load_take(case_dir)
            single.append(scores_of(reference, native1, rate, notes))
        matched = []
        for take, case_dir in refs:
            reference, notes, _ = load_take(case_dir)
            result = read_result(case_dir)
            preroll = result.get("preroll_frames", 0)
            native = PARITY.wav(native_dir / table[case][str(take)]["file"], rate, result["frames"] + preroll)[preroll:]
            matched.append(scores_of(reference, native, rate, notes))
        row = {"takes": len(refs)}
        for m in MEASURES:
            values = [s[m] for s in single]
            row[m] = {"spread": max(values) - min(values), "min": min(values), "max": max(values),
                      "single_native": values, "matched_p90": p90([s[m] for s in matched])}
        rows[case] = row
    print_table(rows, [(f"{m} spread / gate p90", (lambda m: lambda r: f"{r[m]['spread']:.3f} / {r[m]['matched_p90']:.3f}")(m))
                       for m in MEASURES])
    if args.json:
        Path(args.json).write_text(json.dumps(rows, indent=2) + "\n")


def native_loader(native_dir, table):
    """Loader of the post-lead-in native render of a take written by the native command."""
    def load(take, case_dir, case):
        result = read_result(case_dir)
        preroll = result.get("preroll_frames", 0)
        signal = PARITY.wav(native_dir / table[case][str(take)]["file"], result["sample_rate"], result["frames"] + preroll)[preroll:]
        return signal, result["notes"], result["sample_rate"]
    return load


def history_rows(reference, native):
    """Per case: reference history floor, native history floor and native minus reference (p90 per measure)."""
    rows = {}
    for case, ref in reference.items():
        nat = native.get(case, {})
        if ref["takes"] < 2 or nat.get("takes", 0) < 2:
            continue
        rows[case] = {m: {"reference": ref[m]["p90"], "native": nat[m]["p90"], "difference": nat[m]["p90"] - ref[m]["p90"]}
                      for m in MEASURES}
    return rows


def cmd_history(args):
    cohort, native_dir = Path(args.cohort_dir), Path(args.native_dir)
    table = json.loads((native_dir / "native.json").read_text())
    cases = [c for c in case_list(cohort, args.tier, args.cases) if c in table]
    native = reference_floor(cohort, args.tier, cases, native_loader(native_dir, table))
    reference = reference_floor(cohort, args.tier, cases)
    rows = history_rows(reference, native)
    columns = []
    for m in MEASURES:
        for key, text in (("reference", "{:.3f}"), ("native", "{:.3f}"), ("difference", "{:+.3f}")):
            columns.append((f"{m} {key}", (lambda m, key, text: lambda r: text.format(r[m][key]))(m, key, text)))
    print_table(rows, columns)
    print()
    print_history_summary(rows)
    if args.json:
        Path(args.json).write_text(json.dumps(rows, indent=2) + "\n")


def cmd_history_summary(args):
    rows = {}
    for name in args.files:
        rows.update(json.loads(Path(name).read_text()))
    print_history_summary(rows)


def print_history_summary(rows):
    for m in MEASURES:
        diffs = {c: r[m]["difference"] for c, r in rows.items()}
        worst = sorted(diffs, key=diffs.get, reverse=True)[:3]
        print(f"{m}: median reference {statistics.median(r[m]['reference'] for r in rows.values()):.3f}, median native "
              f"{statistics.median(r[m]['native'] for r in rows.values()):.3f}, median difference {statistics.median(diffs.values()):+.3f}, "
              f"cases above +0.5 dB {sum(d > 0.5 for d in diffs.values())} of {len(diffs)}, worst "
              + ", ".join(f"{c} {diffs[c]:+.2f}" for c in worst))
    flagged = sorted(c for c, r in rows.items() if any(r[m]["difference"] > 0.5 for m in MEASURES))
    print(f"cases with native minus reference above 0.5 dB on any measure: {', '.join(flagged) if flagged else 'none'}")


def cmd_summary(args):
    def merged(files):
        out = {}
        for f in files:
            out.update(json.loads(Path(f).read_text()))
        return out

    reference, native, selection = merged(args.reference), merged(args.native_json), merged(args.selection)
    cases = [c for c in reference if reference[c]["takes"] >= 2]
    print("| case | takes | " + " | ".join(f"ref floor {m}" for m in MEASURES) + " | " +
          " | ".join(f"select spread {m}" for m in MEASURES) + " |")
    print("|---|---|" + "---|" * (2 * len(MEASURES)))
    for c in cases:
        r, s = reference[c], selection.get(c)
        print(f"| {c} | {r['takes']} | " + " | ".join(fmt(r[m]["p90"]) for m in MEASURES) + " | " +
              " | ".join(fmt(s[m]["spread"]) if s else "-" for m in MEASURES) + " |")
    print()
    for label, source in (("reference floor (p90 over ordered take pairs)", lambda c, m: reference[c][m]["p90"]),
                          ("take-selection spread (one native render, all reference takes)",
                           lambda c, m: selection[c][m]["spread"] if c in selection else None)):
        print(f"{label}:")
        for m in MEASURES:
            values = [source(c, m) for c in cases]
            values = [v for v in values if v is not None]
            above = sum(v > 0.2 for v in values) / len(values)
            above05 = sum(v > 0.05 for v in values) / len(values)
            print(f"  {m}: median {statistics.median(values):.3f} dB, cases above 0.2 dB {100 * above:.0f} %, "
                  f"above 0.05 dB {100 * above05:.0f} %, 0.05 dB decision above the floor (floor under 0.05 dB in 90 % of the cases): "
                  f"{'yes' if above05 <= 0.1 else 'no'}")
    flat = [e["identical"] for r in native.values() for e in r.values()]
    print(f"native render against render: {sum(flat)} of {len(flat)} take renders bit-identical")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="command", required=True)

    def common(p, cohort=True):
        if cohort:
            p.add_argument("cohort_dir")
        p.add_argument("--cases")
        p.add_argument("--tier", default="high")

    p = sub.add_parser("reference"); common(p); p.add_argument("--json")
    p = sub.add_parser("repeat"); common(p)
    for name in ("runner", "serum-root", "preset-root", "manifest", "out"):
        p.add_argument(f"--{name}", required=True)
    p.add_argument("--takes")
    p = sub.add_parser("native"); common(p)
    for name in ("manifest", "native", "importer", "serum-root", "preset-root", "out"):
        p.add_argument(f"--{name}", required=True)
    p = sub.add_parser("selection"); common(p); p.add_argument("--native-dir", required=True); p.add_argument("--json")
    p = sub.add_parser("history"); common(p); p.add_argument("--native-dir", required=True); p.add_argument("--json")
    p = sub.add_parser("history-summary"); p.add_argument("files", nargs="+")
    p = sub.add_parser("summary")
    for name in ("reference", "native-json", "selection"):
        p.add_argument(f"--{name}", required=True, nargs="+")
    args = parser.parse_args()
    handler = {"reference": cmd_reference, "repeat": cmd_repeat, "native": cmd_native, "selection": cmd_selection,
               "summary": cmd_summary, "history": cmd_history,
               "history-summary": cmd_history_summary}[args.command]
    sys.exit(handler(args) or 0)


if __name__ == "__main__":
    main()
