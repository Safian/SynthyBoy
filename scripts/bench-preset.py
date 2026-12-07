#!/usr/bin/env python3
# SynthyBoy - bench-preset.py: derive a bench load from a factory preset (a copy with chosen parameters and modulation routes).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Usage: bench-preset.py BASE.sbpreset OUT.sbpreset --name NAME [--set KEY=VALUE]... [--mod SOURCE_KEY DEST_KEY AMOUNT]...
#   --set KEY=VALUE   a plain parameter value (keys: docs/params.json)
#   --mod S D A       a modulation route in the first free slot (source key and destination key as in docs/params.json modSources / modDestinations, amount in the slot's unit)
# Writes OUT (compact JSON) with meta.name NAME; one summary line. Exit 0 / 1.
import argparse
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("base")
    p.add_argument("out")
    p.add_argument("--name", required=True)
    p.add_argument("--set", action="append", default=[])
    p.add_argument("--mod", nargs=3, action="append", default=[], metavar=("SOURCE", "DEST", "AMOUNT"))
    a = p.parse_args()
    params_doc = json.loads((ROOT / "docs/params.json").read_text())
    keys = {x["key"] for x in params_doc["params"]}
    sources = {x["key"]: x["choice"] for x in params_doc["modSources"]}
    dests = {x["key"]: x["choice"] for x in params_doc["modDestinations"]}
    d = json.loads(pathlib.Path(a.base).read_text())
    pr = d["state"]["params"]
    for item in a.set:
        k, v = item.split("=", 1)
        if k not in keys:
            sys.exit("unknown parameter " + k)
        pr[k] = float(v)
    for s, dest, amount in a.mod:
        if s not in sources or dest not in dests:
            sys.exit("unknown modulation source or destination: %s %s" % (s, dest))
        slot = next((n for n in range(1, 100) if "mod%02d.source" % n in keys and not pr.get("mod%02d.source" % n)), None)
        if slot is None:
            sys.exit("no free modulation slot")
        pr["mod%02d.source" % slot] = sources[s]
        pr["mod%02d.destination" % slot] = dests[dest]
        pr["mod%02d.amount" % slot] = float(amount)
    d["meta"]["name"] = a.name
    pathlib.Path(a.out).write_text(json.dumps(d, separators=(",", ":")))
    print("wrote %s (%s)" % (a.out, a.name))


if __name__ == "__main__":
    main()
