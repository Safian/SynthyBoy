#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Check the host parameter table of the built plugin against shell-mpc/host_list.inc and docs/params.json.

usage:
  check_param_table.py --round-trip-mask [--host-list FILE]
      print one character per host index: S for strict comparison, D for live display
  check_param_table.py DUMP_JSON PARAMS_JSON SHORT_NAME_FILTER [--host-list FILE]
      DUMP_JSON          output of `host_sim <plugin> dump`
      PARAMS_JSON        docs/params.json
      SHORT_NAME_FILTER  built shell-mpc/tests/short_name_filter.cpp (names as the host gets them, 31 characters)
Checks: the host sees exactly one parameter per line of the host list; an engine line carries the name docs/params.json gives its key;
the pad pressure and overlay lines carry their fixed names; the plugin identity and the Init program.
Prints nothing on success; one line per failure and exit 1 otherwise."""
import argparse, json, subprocess, sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))
from host_references import host_entries

FIXED = {("HOST_PAD", "0"): "Pad Pressure", ("HOST_PAD", "1"): "Pad Pressure Amount", ("HOST_OVERLAY", ""): "Overlay Instance", ("HOST_RESERVED", ""): "Reserved"}
IDENTITY = (("name", "SynthyBoy"), ("vendor", "Safian"), ("uid", "SfSB"), ("isInstrument", True), ("numInputs", 0), ("numOutputs", 2))


# Match the saved-state boundary in play_restore_host.cpp. The reserved slot is strict too.
LIVE = {"HOST_NATIVE", "HOST_OVERLAY", "HOST_Q"}


def host_list(path):
    rows = [(kind, arg) for kind, arg, _ in host_entries(path)]
    if not rows or rows[0][0] != "HOST_RESERVED" or rows.count(("HOST_RESERVED", "")) != 1:
        raise ValueError(f"{path}: expected one reserved slot at host index 0")
    return rows


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("files", nargs="*")
    ap.add_argument("--host-list", default="shell-mpc/host_list.inc")
    ap.add_argument("--round-trip-mask", action="store_true")
    args = ap.parse_args()
    try:
        rows = host_list(args.host_list)
    except (OSError, ValueError) as error:
        ap.error(str(error))
    if args.round_trip_mask:
        print("".join("D" if kind in LIVE else "S" for kind, _ in rows))
        return 0
    if len(args.files) != 3:
        ap.error("DUMP_JSON PARAMS_JSON SHORT_NAME_FILTER are required")
    dump = json.load(open(args.files[0]))
    docs = json.load(open(args.files[1]))
    got = [x["name"] for x in dump["params"]]
    keys = [x["key"] for x in docs["params"]]
    short = subprocess.run([args.files[2]], input="\n".join(x["name"] for x in docs["params"]) + "\n",
                           capture_output=True, text=True, check=True).stdout.split("\n")[:-1]
    name_of = dict(zip(keys, short))
    bad = []
    if len(got) != len(rows):
        bad.append("the host dump has %d parameters, %s has %d lines" % (len(got), args.host_list, len(rows)))
    for i, (kind, arg) in enumerate(rows[: len(got)]):
        if kind == "HOST_ENGINE":
            if arg not in name_of:
                bad.append("param %d: engine key '%s' is not in %s" % (i, arg, args.files[1]))
            elif got[i] != name_of[arg]:
                bad.append("param %d (%s): plugin '%s' != docs '%s'" % (i, arg, got[i], name_of[arg]))
        elif (kind, arg) in FIXED and got[i] != FIXED[(kind, arg)]:
            bad.append("param %d (%s %s): plugin '%s' != '%s'" % (i, kind, arg, got[i], FIXED[(kind, arg)]))
    for k, v in IDENTITY:
        if dump.get(k) != v:
            bad.append("%s: %r != %r" % (k, dump.get(k), v))
    if "Init" not in dump.get("programs", []):
        bad.append("no program named Init: %r" % (dump.get("programs"),))
    for line in bad[:20]:
        print(line)
    if len(bad) > 20:
        print("... %d more" % (len(bad) - 20))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
