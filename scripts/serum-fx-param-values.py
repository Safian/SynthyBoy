#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Value histogram of the parameters of one FX unit type over the source presets (which values the factory set uses).

Usage: scripts/serum-fx-param-values.py --serum-root DIR UNIT PARAM... [--by PARAM] [--round N] [--preset-list FILE] [--paths N]
  UNIT is the module type without the instance digits (FXReverb, FXDistortion, FXPhaser, ...). Every enabled instance in the three racks counts once; a parameter the file
  does not store prints as `(absent)`. With --by PARAM the histogram is split by the value of PARAM of the same unit (for example `--by kParamType`).
  NAMES           (as the only PARAM) print the parameter names the unit stores with their unit counts
  --round N       group numbers to N decimals (default 3); --paths N prints N example preset paths per value; --preset-list FILE writes every preset path with its value.
  Exit 0 when at least one unit was found, 1 otherwise.
"""
import argparse
import sys
from collections import Counter, defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from serum_preset_tool import load_preset  # noqa: E402


def units(data, unit):
    for r in range(3):
        rack = data.get(f"FXRack{r}")
        for slot in (rack.get("FX") if isinstance(rack, dict) and isinstance(rack.get("FX"), list) else []):
            for k, v in slot.items():
                if isinstance(v, dict) and k.rstrip("0123456789") == unit:
                    pp = v.get("plainParams")
                    pp = pp if isinstance(pp, dict) else {}
                    if pp.get("kParamEnable", 1.0) != 0.0:
                        yield pp


def fmt(v, nd):
    if v is None:
        return "(absent)"
    return f"{v:.{nd}g}" if isinstance(v, float) else str(v)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--serum-root", type=Path, required=True)
    ap.add_argument("unit")
    ap.add_argument("params", nargs="+", help="parameter names, or NAMES as the single name: the names the unit stores, with the unit count")
    ap.add_argument("--by")
    ap.add_argument("--round", type=int, default=3)
    ap.add_argument("--paths", type=int, default=0)
    ap.add_argument("--preset-list", type=Path)
    a = ap.parse_args()
    root = a.serum_root / "Presets"
    hist = defaultdict(Counter)
    examples = defaultdict(list)
    rows = []
    found = 0
    names = Counter()
    for path in sorted(root.rglob("*.SerumPreset")):
        try:
            data = load_preset(path)[2]
        except Exception:
            continue
        rel = str(path.relative_to(root))
        for pp in units(data, a.unit):
            found += 1
            names.update(pp.keys())
            by = fmt(pp.get(a.by), a.round) if a.by else ""
            for p in a.params:
                v = fmt(pp.get(p), a.round)
                hist[(p, by)][v] += 1
                if len(examples[(p, by, v)]) < a.paths:
                    examples[(p, by, v)].append(rel)
                rows.append(f"{rel}\t{p}\t{by}\t{v}")
    if a.params == ["NAMES"]:
        print(f"{a.unit}: " + ", ".join(f"{k} x{n}" for k, n in sorted(names.items(), key=lambda kv: (-kv[1], kv[0]))))
        return 0 if found else 1
    for (p, by), c in sorted(hist.items()):
        head = f"{a.unit}.{p}" + (f" [{a.by}={by}]" if a.by else "")
        print(f"{head}: " + ", ".join(f"{v} x{n}" for v, n in sorted(c.items(), key=lambda kv: (-kv[1], kv[0]))[:40]))
        for v in c:
            for ex in examples[(p, by, v)]:
                print(f"    {v}: {ex}")
    if a.preset_list:
        a.preset_list.write_text("\n".join(rows) + "\n")
    return 0 if found else 1


if __name__ == "__main__":
    sys.exit(main())
