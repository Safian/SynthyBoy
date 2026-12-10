#!/usr/bin/env python3
# SynthyBoy - does the import match when only the original oscillators sound?
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Oscillator-only variant of the factory cases scored against the reference instrument, grouped by the history floor, with the cause per component.

Usage: scripts/serum-osc-only.py COMMAND OUT_DIR --cohort NAME=MANIFEST,COHORT_DIR,HISTORY_JSON [--cohort ...] [--cases LIST] [--tier T]
  NAME is the `cohort` field of the manifest cases to take (calibration, holdout, survey), COHORT_DIR the saved take directory (TIER/take-N/CASE),
  HISTORY_JSON the `serum-floor.py history --json` file of that cohort (the reference history floor per case and measure). LIST: comma list or @FILE.
  capture   Every case in two variants through scripts/serum-variants.py (FX off, both voice filters off, modulation removed, filters and unison and warp of
            the preset kept, take 1 note script of the manifest, no lead-in): `strict` = every mod slot bypassed; `level` = every mod slot bypassed except
            those on Oscillator.kParamVolume / kParamPan (presets that store the oscillator level as 0 and modulate it are silent in `strict`).
            The reference is captured twice into two caches and the PCM must be identical; it is stored read-only in OUT/refs/VARIANT/CASE.wav with
            its sha256 and the sha256 of the variant preset in OUT/refs.json. A silent reference is recorded as silent, not scored.
  score     Scores every variant of OUT (reference against native) and the saved take 1 of the full preset with the scorer of serum-floor.py, joins the
            reference history floor, writes OUT/osc-only.json and prints the group table: (a) every measure within max(floor, 0.05 dB), (b) above.
  cause     For every case above its floor (--cases overrides): the preset with ONE component switched off at a time (unison to 1 voice, each warp slot
            to no warp, each enabled oscillator / noise / sub off), same pair; the dominant component is the one whose switch removes at least half of the
            excess on the measure with the largest excess. Writes OUT/cause.json.
  report    The verdict table from OUT/osc-only.json and OUT/cause.json: shares, medians, worst ten, grouping by oscillator type and warp (--census FILE of
            scripts/serum-feature-census.py --out adds the preset counts).
  Needs SERUM_ROOT, SERUM_REFERENCE_RUNNER and the built importer / native renderer (scripts/serum-variants.py). Exit 0 / 1.
"""
import argparse
import hashlib
import importlib.util
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from serum_preset_tool import load_preset  # noqa: E402

MEASURES = ("spectrum", "envelope", "level", "side_mid")
MIN_FLOOR = 0.05
BASE = "nofilter0;nofilter1;nomod"
VARIANTS = {"strict": BASE, "level": "nofilter0;nofilter1;keepdest:Oscillator.kParamVolume,Oscillator.kParamPan"}


def load_floor():
    spec = importlib.util.spec_from_file_location("serum_floor", HERE / "serum-floor.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def sha256(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def cohorts(args):
    out = {}
    for spec in args.cohort:
        name, _, rest = spec.partition("=")
        manifest, cohort_dir, history = rest.split(",")
        cases = json.loads(Path(manifest).read_text())["cases"]
        out[name] = {"manifest": Path(manifest), "dir": Path(cohort_dir), "history": json.loads(Path(history).read_text()),
                     "cases": [c for c in cases if c.get("cohort") == name]}
    return out


def wanted(args, coh):
    if not args.cases:
        return None
    if args.cases.startswith("@"):
        return {line.strip() for line in Path(args.cases[1:]).read_text().splitlines() if line.strip()}
    return {c for c in args.cases.split(",") if c}


def selected(args):
    keep = wanted(args, None)
    for name, coh in cohorts(args).items():
        for case in coh["cases"]:
            if keep is None or case["id"] in keep:
                yield name, coh, case


def run_variants(case, manifest, out_dir, cache, ops, extra=()):
    cmd = [sys.executable, str(HERE / "serum-variants.py"), case, str(out_dir), "--manifest", str(manifest), "--cache", str(cache), f"v={ops}", *extra]
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode:
        text = res.stdout + res.stderr
        return "silent" if "silent reference audio" in text else text.strip().splitlines()[-1] if text.strip() else "failed"
    return None


def clean(out_dir):
    for content in Path(out_dir).glob("run/*/content"):
        shutil.rmtree(content, ignore_errors=True)


def cmd_capture(args):
    out = Path(args.out_dir)
    refs_path = out / "refs.json"
    refs = json.loads(refs_path.read_text()) if refs_path.exists() else {}
    bad = 0
    for _, coh, case in selected(args):
        for variant, ops in VARIANTS.items():
            key = f"{variant}/{case['id']}"
            work = out / "work" / variant / case["id"]
            status = run_variants(case["id"], coh["manifest"], work, out / "cache-a", ops)
            if status:
                refs[key] = {"status": status}
                print(f"{key}: {status}")
                continue
            clean(work)
            check = out / "work-b" / variant / case["id"]
            status = run_variants(case["id"], coh["manifest"], check, out / "cache-b", ops)
            wav_a, wav_b = work / "run/v/reference.wav", check / "run/v/reference.wav"
            if status or sha256(wav_a) != sha256(wav_b):
                refs[key] = {"status": "capture differs" if not status else status}
                print(f"{key}: {refs[key]['status']}")
                bad += 1
                continue
            dst = out / "refs" / variant / f"{case['id']}.wav"
            dst.parent.mkdir(parents=True, exist_ok=True)
            if dst.exists():
                dst.chmod(0o644)
            shutil.copy2(wav_a, dst)
            dst.chmod(0o444)
            preset = next((work / "presets").glob("*.SerumPreset"))
            refs[key] = {"status": "ok", "reference_sha256": sha256(dst), "preset_sha256": sha256(preset)}
            shutil.rmtree(check, ignore_errors=True)
            refs_path.write_text(json.dumps(refs, indent=1) + "\n")
    refs_path.write_text(json.dumps(refs, indent=1) + "\n")
    for d in ("cache-a", "cache-b", "work-b"):
        shutil.rmtree(out / d, ignore_errors=True)
    print(f"captured: {sum(1 for v in refs.values() if v['status'] == 'ok')} ok, "
          f"{sum(1 for v in refs.values() if v['status'] == 'silent')} silent, {bad} differing, of {len(refs)}")
    return 1 if bad else 0


def pair_scores(floor, run_dir):
    ref, notes, rate = floor.load_take(run_dir, "reference")
    nat, _, _ = floor.load_take(run_dir, "native")
    return floor.scores_of(ref, nat, rate, notes)


def cmd_score(args):
    floor = load_floor()
    out = Path(args.out_dir)
    refs = json.loads((out / "refs.json").read_text())
    rows = {}
    for name, coh, case in selected(args):
        cid = case["id"]
        row = {"cohort": name, "preset": case["preset"], "full": None, "floor": {}}
        take = coh["dir"] / args.tier / "take-1" / cid
        if (take / "result.json").is_file():
            ref, notes, rate = floor.load_take(take, "reference")
            nat, _, _ = floor.load_take(take, "native")
            row["full"] = floor.scores_of(ref, nat, rate, notes)
        hist = coh["history"].get(cid, {})
        row["floor"] = {m: hist[m]["reference"] for m in MEASURES if m in hist}
        row["native_floor"] = {m: hist[m]["native"] for m in MEASURES if m in hist}
        for variant in VARIANTS:
            info = refs.get(f"{variant}/{cid}", {"status": "not captured"})
            row[variant] = pair_scores(floor, out / "work" / variant / cid / "run/v") if info["status"] == "ok" else info["status"]
        rows[cid] = row
    (out / "osc-only.json").write_text(json.dumps(rows, indent=1) + "\n")
    print_groups(rows)
    return 0


def primary(row):
    """The strict variant when audible, else the level variant (flagged)."""
    if isinstance(row["strict"], dict):
        return "strict", row["strict"]
    if isinstance(row["level"], dict):
        return "level", row["level"]
    return None, None


def within(scores, floor):
    return all(scores[m] <= max(floor.get(m, 0.0), MIN_FLOOR) for m in MEASURES)


def print_groups(rows):
    counts = {"a": 0, "b": 0, "none": 0}
    for row in rows.values():
        name, scores = primary(row)
        row["group"] = "none" if scores is None else ("a" if within(scores, row["floor"]) else "b")
        row["variant"] = name
        counts[row["group"]] += 1
    print(f"cases {len(rows)}: (a) within floor {counts['a']}, (b) above floor {counts['b']}, not measurable {counts['none']}")


def preset_data(case):
    return load_preset(Path(os.environ["SERUM_ROOT"]) / "Presets/Factory" / case["preset"])[2]


def plain(block):
    pp = block.get("plainParams") if isinstance(block, dict) else None
    return pp if isinstance(pp, dict) else {}


def components(data):
    """The (name, op) switches of a preset: unison, each warp slot of each oscillator, each enabled source."""
    comps, enabled = [], []
    unison = False
    for i in range(5):
        osc = data.get(f"Oscillator{i}")
        pp = plain(osc)
        if not isinstance(osc, dict) or not pp.get("kParamEnable", 1.0 if i == 0 else 0.0):
            continue
        enabled.append(i)
        if pp.get("kParamUnison", 1.0) > 1:
            unison = True
        for sub, block in osc.items():
            for key, value in plain(block).items():
                if re.fullmatch(r"kParamWarp\d*Menu", key) and value != "kNoWarp":
                    comps.append((f"warp:osc{i}.{key}", f'set:Oscillator{i}/{sub}.{key}="kNoWarp"'))
    if unison:
        comps.insert(0, ("unison", "unison:1"))
    if len(enabled) > 1:
        names = {0: "osc0", 1: "osc1", 2: "osc2", 3: "noise", 4: "sub"}
        comps += [(f"off:{names[i]}", f"off:{names[i]}") for i in enabled]
    return comps


def cmd_cause(args):
    floor = load_floor()
    out = Path(args.out_dir)
    rows = json.loads((out / "osc-only.json").read_text())
    cohort_info = {name: coh for name, coh, _ in selected(args)}
    result = {}
    keep = wanted(args, None)
    for name, coh, case in selected(args):
        cid = case["id"]
        row = rows[cid]
        variant, base = primary(row)
        if base is None or (keep is None and within(base, row["floor"])):
            continue
        excess = {m: base[m] - max(row["floor"].get(m, 0.0), MIN_FLOOR) for m in MEASURES}
        worst = max(excess, key=excess.get)
        entry = {"variant": variant, "measure": worst, "excess": excess[worst], "base": base, "components": {}}
        for comp, op in components(preset_data(case)):
            work = out / "cause-work" / cid / comp.replace(":", "_").replace("/", "_")
            status = run_variants(cid, coh["manifest"], work, out / "cause-cache", f"{VARIANTS[variant]};{op}")
            if status:
                entry["components"][comp] = status
                continue
            entry["components"][comp] = pair_scores(floor, work / "run/v")
            shutil.rmtree(work, ignore_errors=True)
        best = None
        for comp, scores in entry["components"].items():
            if isinstance(scores, dict) and (best is None or base[worst] - scores[worst] > base[worst] - entry["components"][best][worst]):
                best = comp
        reduction = base[worst] - entry["components"][best][worst] if best else 0.0
        entry["cause"] = best if best and reduction >= excess[worst] / 2 else "unattributed"
        entry["reduction"] = reduction
        result[cid] = entry
        print(f"{cid}: {entry['cause']} ({worst} excess {excess[worst]:.2f}, reduction {reduction:.2f})")
    (out / "cause.json").write_text(json.dumps(result, indent=1) + "\n")
    shutil.rmtree(out / "cause-cache", ignore_errors=True)
    return 0


def features_of(case):
    data = preset_data(case)
    types, warps = set(), set()
    for i in range(3):
        osc = data.get(f"Oscillator{i}")
        pp = plain(osc)
        if not isinstance(osc, dict) or not pp.get("kParamEnable", 1.0 if i == 0 else 0.0):
            continue
        types.add(pp.get("kParamType", "kOsc_WT"))
        for block in osc.values():
            for key, value in plain(block).items():
                if re.fullmatch(r"kParamWarp\d*Menu", key):
                    warps.add(value)
    return types, warps


def median(values):
    return float(np.median(values)) if values else float("nan")


def cmd_report(args):
    out = Path(args.out_dir)
    rows = json.loads((out / "osc-only.json").read_text())
    cause = json.loads((out / "cause.json").read_text()) if (out / "cause.json").exists() else {}
    cases = {c["id"]: c for _, _, c in selected(args)}
    print_groups(rows)
    measurable = {k: r for k, r in rows.items() if r["group"] != "none"}
    a = sum(1 for r in measurable.values() if r["group"] == "a")
    print(f"share (a): {a} of {len(measurable)} measurable = {100 * a / max(len(measurable), 1):.0f} %")
    bands = [("within floor", -1e9, 0.0), ("0 to 0.5 dB above", 0.0, 0.5), ("0.5 to 2 dB above", 0.5, 2.0), ("more than 2 dB above", 2.0, 1e9)]
    for label, low, high in bands:
        n = sum(1 for r in measurable.values() if low < max(primary(r)[1][m] - max(r["floor"].get(m, 0.0), MIN_FLOOR) for m in MEASURES) <= high
                or (low == -1e9 and r["group"] == "a"))
        print(f"largest excess over the floor, {label}: {n}")
    print(f"strict variant silent (level variant used): {sum(1 for r in measurable.values() if r['variant'] == 'level')}")
    print("| measure | median oscillator-only | median full | cases above target (1,1,1,2 dB) osc-only | full |")
    print("|---|---|---|---|---|")
    targets = {"spectrum": 1.0, "envelope": 1.0, "level": 1.0, "side_mid": 2.0}
    for m in MEASURES:
        osc = [primary(r)[1][m] for r in measurable.values()]
        full = [r["full"][m] for r in measurable.values() if r["full"]]
        print(f"| {m} | {median(osc):.2f} | {median(full):.2f} | {sum(v > targets[m] for v in osc)} | {sum(v > targets[m] for v in full)} |")
    print("\n| case | group | variant | spec | env | level | s/m | full spec | full env | cause | oscillator types; warps |")
    print("|---|---|---|---|---|---|---|---|---|---|---|")
    ranked = sorted(measurable, key=lambda k: -max((primary(rows[k])[1][m] - rows[k]["floor"].get(m, 0)) / targets[m] for m in MEASURES))
    for k in ranked[:10] + [k for k in rows if rows[k]["group"] == "none"]:
        r = rows[k]
        s = primary(r)[1]
        f = r["full"] or {}
        cell = lambda d, m: f"{d[m]:.2f}" if d else "-"  # noqa: E731
        print(f"| {k} | {r['group']} | {r['variant']} | {cell(s, 'spectrum')} | {cell(s, 'envelope')} | {cell(s, 'level')} | {cell(s, 'side_mid')} | "
              f"{cell(f, 'spectrum')} | {cell(f, 'envelope')} | {cause.get(k, {}).get('cause', '-')} | "
              f"{', '.join(sorted(features_of(cases[k])[0]))}; {', '.join(sorted(features_of(cases[k])[1])) or 'no warp'} |")
    by_type, by_warp = {}, {}
    for k, r in rows.items():
        if r["group"] == "none" or k not in cases:
            continue
        types, warps = features_of(cases[k])
        for t in types:
            by_type.setdefault(t, []).append(r["group"])
        for w in warps:
            by_warp.setdefault(w, []).append(r["group"])
    census = json.loads(Path(args.census).read_text()) if args.census else {}
    fam = census.get("families", census)
    for title, table, family in (("oscillator type", by_type, "Oscillator.kParamType"), ("warp type", by_warp, "WTOsc.kParamWarpMenu")):
        print(f"\n| {title} | cases (a) | cases (b) | presets in census |")
        print("|---|---|---|---|")
        for key, groups in sorted(table.items(), key=lambda kv: -len(kv[1])):
            n = fam.get(family, {}).get(key, {}).get("presets", "-") if isinstance(fam.get(family, {}), dict) else "-"
            print(f"| {key} | {groups.count('a')} | {groups.count('b')} | {n} |")
    names = [e["cause"] for e in cause.values()]
    print("\ncauses: " + ", ".join(f"{n} {names.count(n)}" for n in sorted(set(names))))
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("command", choices=["capture", "score", "cause", "report"])
    ap.add_argument("out_dir", type=Path)
    ap.add_argument("--cohort", action="append", required=True)
    ap.add_argument("--cases")
    ap.add_argument("--tier", default="high")
    ap.add_argument("--census", type=Path)
    args = ap.parse_args()
    if not os.environ.get("SERUM_ROOT") or not os.environ.get("SERUM_REFERENCE_RUNNER"):
        print("set SERUM_ROOT and SERUM_REFERENCE_RUNNER", file=sys.stderr)
        return 1
    return {"capture": cmd_capture, "score": cmd_score, "cause": cmd_cause, "report": cmd_report}[args.command](args)


if __name__ == "__main__":
    sys.exit(main())
