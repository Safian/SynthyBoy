#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Correct one row of core/engine/voice/classic_filter_gain.inc with the level error measured on a grid of the same filter type.

Usage: scripts/serum-filter-gain-update.py TYPE RUN_DIR [RUN_DIR ...] [--inc FILE] [--max-spread 1.5] [--apply] [--grid-var VAR [--tier high] [--tables]]
  RUN_DIR is the `run` directory of scripts/serum-variants.py holding variants named `c<CUTOFF %>_<RESO %>` (cutoff 35 / 50 / 65 / 80, resonance 0 / 10 / 20 / 35 / 50 / 75 / 100;
  the cells of the table). Every run is one carrier (one oscillator); the error of a cell is the mean of `level_delta_db` (native minus reference) over the runs. The new cell is
  old - error; a cell whose runs differ by more than --max-spread dB, or that is missing, keeps its old value. Prints the old and the new row; --apply rewrites the row in FILE.
  Exit 0 / 1.
"""
import argparse
import json
import re
import sys
from pathlib import Path

CUTS = [35, 50, 65, 80]
RESOS = [0, 10, 20, 35, 50, 75, 100]
LOW_CUTS = [15, 20, 25, 30]
DEFAULT_INC = Path(__file__).resolve().parent.parent / "core/engine/voice/classic_filter_gain.inc"
DEFAULT_LOW_INC = Path(__file__).resolve().parent.parent / "core/engine/voice/classic_filter_gain_low.inc"
HEADER = """// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
// Committed source, measured against Serum: the level difference (Serum 2.1.5 - ours, dB) of a filter type below the grid of classic_filter_gain.inc, by the Serum
// cutoff (rows 0.15 / 0.2 / 0.25 / 0.3) and resonance (columns 0 / 10 / 20 / 35 / 50 / 75 / 100). A type without a row here fades to zero below 0.35.
"""


def parse_row(text: str, kind: str):
    m = re.search(r'^(\{ "%s", )(\{.*\}) \},?$' % re.escape(kind), text, re.M)
    if not m:
        return None, None
    nums = [float(x) for x in re.findall(r"-?\d+\.\d+(?=f)", m.group(2))]
    if len(nums) != 28:
        return None, None
    return m, [nums[i * 7:(i + 1) * 7] for i in range(4)]


def table_error(run, a, c, r):
    """With --tables: the passband level error (native minus reference, dB) of one cell of scripts/serum-eq-grid.sh tables (g_TYPE_fCUT_rRESO_vVAR_reference / _native.txt)."""
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from importlib import import_module
    summary = import_module("serum-filter-grid-summary")
    base = run / f"g_{a.type}_f{c}_r{r}_v{a.grid_var}"
    ref, nat = Path(f"{base}_reference.txt"), Path(f"{base}_native.txt")
    if not ref.exists() or not nat.exists():
        return None
    m = summary.case_metrics(ref, nat, -55.0)
    return m["pass"] if m else None


def variant_file(run, a, c, r):
    """The result.json of one cell: run/cCUT_RESO (scripts/serum-variants.py) or, with --grid-var, run/run-TIER/TYPE_fCUT_rRESO_vVAR (scripts/serum-eq-grid.sh)."""
    if a.grid_var is not None:
        return run / f"run-{a.tier}" / f"{a.type}_f{c}_r{r}_v{a.grid_var}" / "result.json"
    return run / f"c{c}_{r}" / "result.json"


def fmt(rows) -> str:
    return "{ " + ", ".join("{ " + ", ".join(f"{v + 0.0:.1f}f" for v in r) + " }" for r in rows) + " }"


def low_rows(a, row35) -> int:
    """New cells at the cutoffs 0.15 / 0.20 / 0.25 / 0.30: what the gain law returned there (the 0.35 row faded out to zero at 0.2) minus the measured error."""
    lows = []
    kept = 0
    existing = None
    if a.low_inc.exists():
        found, existing = parse_row(a.low_inc.read_text(), a.type)
        existing = existing if found else None
    for ci, c in enumerate(LOW_CUTS):
        edge = min(max((c / 100.0 - 0.2) / 0.15, 0.0), 1.0)
        row = []
        for ri, r in enumerate(RESOS):
            old = existing[ci][ri] if existing else row35[0][ri] * edge
            errs = []
            for run in a.runs:
                f = variant_file(run, a, c, r)
                if f.exists():
                    data = json.loads(f.read_text())
                    errs.append(data.get("scores", data)["level_delta_db"])
            if not errs or max(errs) - min(errs) > a.max_spread:
                kept += 1
                row.append(round(old, 1))
            else:
                row.append(round(old - sum(errs) / len(errs), 1))
        lows.append(row)
    line = '{ "%s", ' % a.type + fmt(lows) + " },"
    print(line, f"(kept {kept} cells)")
    if a.apply:
        text = a.low_inc.read_text() if a.low_inc.exists() else HEADER
        text = re.sub(r'^\{ "%s", .*$\n?' % re.escape(a.type), "", text, flags=re.M)
        a.low_inc.write_text(text + line + "\n")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("type")
    ap.add_argument("runs", nargs="+", type=Path)
    ap.add_argument("--inc", type=Path, default=DEFAULT_INC)
    ap.add_argument("--max-spread", type=float, default=1.5)
    ap.add_argument("--apply", action="store_true")
    ap.add_argument("--grid-var", help="the RUN_DIRs are scripts/serum-eq-grid.sh output with this Var (cases TYPE_fCUT_rRESO_vVAR)")
    ap.add_argument("--tier", default="high")
    ap.add_argument("--tables", action="store_true", help="with --grid-var: read the error from the g_*_reference / _native.txt tables in RUN_DIR (a --rerun-native directory)")
    ap.add_argument("--low", action="store_true", help="the low cutoff rows (variants c15_.. c30_..) of the extension file classic_filter_gain_low.inc")
    ap.add_argument("--low-inc", type=Path, default=DEFAULT_LOW_INC)
    a = ap.parse_args()
    text = a.inc.read_text()
    m, old = parse_row(text, a.type)
    if m is None:
        print(f"row {a.type} not found in {a.inc}", file=sys.stderr)
        return 1
    if a.low:
        return low_rows(a, old)
    new = [r[:] for r in old]
    kept = 0
    for ci, c in enumerate(CUTS):
        for ri, r in enumerate(RESOS):
            errs = []
            for run in a.runs:
                if a.tables:
                    e = table_error(run, a, c, r)
                    if e is not None:
                        errs.append(e)
                    continue
                f = variant_file(run, a, c, r)
                if f.exists():
                    data = json.loads(f.read_text())
                    errs.append(data.get("scores", data)["level_delta_db"])
            if not errs or max(errs) - min(errs) > a.max_spread:
                kept += 1
                continue
            new[ci][ri] = round(old[ci][ri] - sum(errs) / len(errs), 1)
    print("old", fmt(old))
    print("new", fmt(new), f"(kept {kept} cells)")
    if a.apply:
        text = text[:m.start(2)] + fmt(new) + text[m.end(2):]
        a.inc.write_text(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
