#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Score table and summary of a finished survey run (FX on, three takes), with the FX-off figures and, optionally, the join with the feature census.

Usage: scripts/serum-survey-report.py RUN_DIR [--fxoff DIR] [--manifest FILE] [--census FILE.json] [--report FILE.md] [--tier high]
  RUN_DIR     the --out directory of the survey run (ensemble.json, results.json)
  --fxoff DIR the output directory of scripts/serum-fxoff-cases.py for the same cases (its run/results.json: take 1, every FX unit off)
  --manifest  the survey manifest (default tools/preset-render/serum-factory-survey.json; gives the category of each case)
  --census    the --out JSON of scripts/serum-feature-census.py run with an importer: adds the section "Survey 1: join" (unmapped values per case beside its scores,
              Spearman rank correlation of the number of unmapped values with the spectrum error, bad cases without any unmapped value)
  --report    write (replace) the sections "Survey 1: scores" (and "Survey 1: join") of the markdown file; without it the sections go to standard output
  Definitions: the four errors are the 90th percentile over the three takes (the gate measure of serum-parity.py); the gate is FIDELITY (all four within their target) and
  CONTINUITY (no dropout window in any take). Worst = the largest of the four p90 errors; "within 2 dB" and "within 4 dB" mean worst <= 2 / 4 dB and the gate not met;
  "above" is worst > 4 dB. Held up by the rack only: the FX-off take 1 figures (all four within their targets) meet the targets while the FX-on case fails the fidelity gate.
  Exit 0 when the report was produced, 1 when an input is missing.
"""
import argparse
import importlib.util
import json
import statistics
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("census", Path(__file__).resolve().parent / "serum-feature-census.py")
census_mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(census_mod)

MEASURES = ("spectrum", "envelope", "level", "side_mid")
TARGETS = {"spectrum": 1.0, "envelope": 1.0, "level": 1.0, "side_mid": 2.0}


def band(row):
    if row["gate"]:
        return "gate"
    return "2 dB" if row["worst"] <= 2 else "4 dB" if row["worst"] <= 4 else "above"


def ranks(values):
    order = sorted(range(len(values)), key=lambda i: values[i])
    out, i = [0.0] * len(values), 0
    while i < len(order):
        j = i
        while j + 1 < len(order) and values[order[j + 1]] == values[order[i]]:
            j += 1
        for k in range(i, j + 1):
            out[order[k]] = (i + j) / 2 + 1
        i = j + 1
    return out


def spearman(xs, ys):
    rx, ry = ranks(xs), ranks(ys)
    mx, my = statistics.fmean(rx), statistics.fmean(ry)
    num = sum((a - mx) * (b - my) for a, b in zip(rx, ry))
    den = (sum((a - mx) ** 2 for a in rx) * sum((b - my) ** 2 for b in ry)) ** 0.5
    return num / den if den else float("nan")


def load_rows(run, fxoff, manifest, tier):
    ens = json.loads((run / "ensemble.json").read_text())
    results = json.loads((run / "results.json").read_text())
    cases = {c["id"]: c for c in manifest["cases"]}
    off = {}
    if fxoff:
        for r in json.loads((fxoff / "run" / "results.json").read_text()):
            s = r["scores"]
            off[r["id"]] = {"spectrum": s["spectrum_db"], "envelope": s["envelope_db"], "level": abs(s["level_delta_db"]),
                            "side_mid": abs(s.get("stereo", {}).get("side_mid_delta_db", 0.0))}
    rows = []
    for c in ens["cases"]:
        if c["tier"] != tier:
            continue
        cid = c["id"]
        takes = [r for r in results if r["id"] == cid and r["tier"] == tier]
        p90 = c["fidelity"]["p90_error_db"]
        missing = [t["scores"]["dropout_windows"]["held"]["missing"] + t["scores"]["dropout_windows"]["released"]["missing"] for t in takes]
        row = {"id": cid, "category": cases[cid]["preset"].split("/")[0], "preset": cases[cid]["preset"], **{m: p90[m] for m in MEASURES},
               "dropouts": max(missing) if missing else 0, "continuity": all(t["passed"] is not False for t in takes), "fidelity": c["fidelity"]["passed"]}
        row["gate"] = row["fidelity"] and row["continuity"]
        row["worst"] = max(p90[m] for m in MEASURES)
        row["off"] = off.get(cid)
        row["off_ok"] = row["off"] is not None and all(row["off"][m] <= TARGETS[m] for m in MEASURES)
        row["rack_only"] = row["off_ok"] and not row["fidelity"]
        rows.append(row)
    return rows, [cid for cid in cases if cid not in {r["id"] for r in rows}]


def table(rows, header):
    return "\n".join([header, "|" + "---|" * (header.count("|") - 1)] + rows)


def scores_section(rows, absent, tier):
    n = len(rows)
    bands = {b: sum(band(r) == b for r in rows) for b in ("gate", "2 dB", "4 dB", "above")}
    pct = lambda k: f"{k} of {n} ({100.0 * k / n:.1f} %)"
    lines = ["## Survey 1: scores", "",
             f"{n} survey cases scored on the {tier} tier, FX on, three takes; errors are the 90th percentile over the takes in dB (gate targets: spectrum 1, envelope 1, level 1, side/mid 2). "
             "FX off is take 1 only (single figure, level and side/mid as absolute values).", "",
             f"- within the gate (fidelity and continuity): {pct(bands['gate'])}",
             f"- fidelity gate alone (continuity ignored): {pct(sum(r['fidelity'] for r in rows))}",
             f"- not the gate, worst error within 2 dB: {pct(bands['2 dB'])}",
             f"- worst error within 4 dB (above 2 dB): {pct(bands['4 dB'])}",
             f"- worst error above 4 dB: {pct(bands['above'])}",
             f"- continuity (no dropout window in any take): {pct(sum(r['continuity'] for r in rows))}",
             "- medians over the cases: " + ", ".join(f"{m} {statistics.median(r[m] for r in rows):.2f} dB" for m in MEASURES)
             + f", worst {statistics.median(r['worst'] for r in rows):.2f} dB",
             f"- FX off within the targets on take 1: {pct(sum(r['off_ok'] for r in rows))}" if any(r["off"] for r in rows) else "- FX off: not given",
             f"- held up by the rack only (FX off within the targets, FX on failing the fidelity gate): {sum(r['rack_only'] for r in rows)}"
             + (": " + ", ".join(f"`{r['id']}`" for r in rows if r["rack_only"]) if any(r["rack_only"] for r in rows) else ""),
             f"- failed imports or renders: {len(absent)}" + (": " + ", ".join(f"`{c}`" for c in absent) if absent else ""), "",
             "### By category", ""]
    cats = sorted({r["category"] for r in rows})
    lines.append(table([f"| {c} | {sum(r['category'] == c for r in rows)} | " + " | ".join(str(sum(r["category"] == c and band(r) == b for r in rows)) for b in ("gate", "2 dB", "4 dB", "above"))
                        + f" | {statistics.median(r['spectrum'] for r in rows if r['category'] == c):.2f} | {statistics.median(r['envelope'] for r in rows if r['category'] == c):.2f} |" for c in cats],
                       "| category | cases | gate | within 2 dB | within 4 dB | above | median spectrum | median envelope |"))
    lines += ["", "### Cases (sorted by spectrum error, FX on)", ""]
    fmt = lambda v: "-" if v is None else f"{v:.2f}"
    lines.append(table([f"| `{r['id']}` | {r['category']} | {r['spectrum']:.2f} | {r['envelope']:.2f} | {r['level']:.2f} | {r['side_mid']:.2f} | {r['dropouts']} | "
                        f"{fmt(r['off']['spectrum']) if r['off'] else '-'} | {'pass' if r['gate'] else 'fail'} |" for r in sorted(rows, key=lambda r: -r["spectrum"])],
                       "| case | category | spectrum | envelope | level | side/mid | dropout windows | spectrum FX off take 1 | gate |"))
    return "\n".join(lines) + "\n"


def join_section(rows, census):
    per = census["per_preset"]
    usable = []
    for r in rows:
        p = per.get("Factory/" + r["preset"])
        r["unmapped"] = None if p is None or p.get("unmapped") is None else p["unmapped"]
        if r["unmapped"] is not None:
            usable.append(r)
    rho = spearman([len(r["unmapped"]) for r in usable], [r["spectrum"] for r in usable]) if len(usable) > 2 else float("nan")
    rho_worst = spearman([len(r["unmapped"]) for r in usable], [r["worst"] for r in usable]) if len(usable) > 2 else float("nan")
    lines = ["## Survey 1: join", "",
             f"Unmapped values per case (importer collector, `family=value`) beside the scores; {len(usable)} of {len(rows)} cases have an import report.", "",
             f"Spearman rank correlation of the number of unmapped values with the spectrum error (p90): {rho:.2f}; with the worst of the four errors: {rho_worst:.2f} (n = {len(usable)}).", "",
             table([f"| `{r['id']}` | {r['spectrum']:.2f} | {r['worst']:.2f} | {'pass' if r['gate'] else 'fail'} | "
                    f"{'-' if r['unmapped'] is None else len(r['unmapped'])} | "
                    + ("-" if not r["unmapped"] else "; ".join(f"`{f}={v}`" for f, v in r["unmapped"][:12]) + (f"; ... +{len(r['unmapped']) - 12}" if len(r["unmapped"]) > 12 else "")) + " |"
                    for r in sorted(rows, key=lambda r: -r["spectrum"])], "| case | spectrum | worst | gate | unmapped values | unmapped |"), ""]
    clean = [r for r in usable if not r["unmapped"] and not r["gate"]]
    lines += ["### Cases that miss the gate with zero unmapped values (law errors, not missing features)", ""]
    lines += ([f"- `{r['id']}`: spectrum {r['spectrum']:.2f}, envelope {r['envelope']:.2f}, level {r['level']:.2f}, side/mid {r['side_mid']:.2f}" for r in sorted(clean, key=lambda r: -r["worst"])]
              or ["none"])
    bad = [r for r in usable if r["worst"] > 2]
    lines += ["", f"Of the {len(bad)} cases with a worst error above 2 dB, {sum(not r['unmapped'] for r in bad)} have zero unmapped values.", ""]
    return "\n".join(lines) + "\n", rho


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("run_dir", type=Path)
    ap.add_argument("--fxoff", type=Path)
    ap.add_argument("--manifest", type=Path, default=REPO / "tools/preset-render/serum-factory-survey.json")
    ap.add_argument("--census", type=Path)
    ap.add_argument("--report", type=Path)
    ap.add_argument("--tier", default="high")
    a = ap.parse_args()
    needed = [a.run_dir / "ensemble.json", a.run_dir / "results.json", a.manifest] + ([a.fxoff / "run" / "results.json"] if a.fxoff else []) + ([a.census] if a.census else [])
    for p in needed:
        if not p.is_file():
            print(f"missing {p}", file=sys.stderr)
            return 1
    rows, absent = load_rows(a.run_dir, a.fxoff, json.loads(a.manifest.read_text()), a.tier)
    text = scores_section(rows, absent, a.tier)
    rho = None
    if a.census:
        join, rho = join_section(rows, json.loads(a.census.read_text()))
    if a.report:
        census_mod.write_section(a.report, "Survey 1: scores", text)
        if a.census:
            census_mod.write_section(a.report, "Survey 1: join", join)
    else:
        print(text + (join if a.census else ""))
    n = len(rows)
    print(f"survey: {n} cases, gate {sum(band(r) == 'gate' for r in rows)}, 2 dB {sum(band(r) == '2 dB' for r in rows)}, 4 dB {sum(band(r) == '4 dB' for r in rows)}, "
          f"above {sum(band(r) == 'above' for r in rows)}, rack-only {sum(r['rack_only'] for r in rows)}" + (f", spearman {rho:.2f}" if rho is not None else ""), file=sys.stderr if not a.report else sys.stdout)
    return 0


if __name__ == "__main__":
    sys.exit(main())
