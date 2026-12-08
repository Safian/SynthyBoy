#!/usr/bin/env python3
# SynthyBoy - find the decay setting of our imported reverb whose tail falls like the source tail, per probe of a grid.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: serum-reverb-decay-fit.py DIR DRY.wav SBPRESET CONTENT_DIR SLOT [--ref-sub ref] [--match REGEX] [--drop 30] [--release 2.2]
                                   [--set module.key=VALUE ...] [--lo MS] [--hi MS]

DIR/<ref-sub>/NAME.wav are source captures named s<size>_d<delay> (Size and Delay knob values, 0 .. 100) of one reverb probe fed with the
dry capture DRY.wav. For each, the imported slot SLOT of SBPRESET is replayed on DRY.wav with reverb.size = <size> and reverb.decay
searched (bisection in the logarithm of the decay, milliseconds) until the tail of the replay needs the same time as the source tail to fall by
--drop dB below its level at the release (the measure of scripts/serum-tail-table.py). Prints one row per probe:
NAME size delay source-seconds decay-ms ours-seconds. --set values (for example reverb.mix=100) are passed to every replay.
Needs build-dev/tools/preset-render/synthyboy_fx_replay. Exit 0 / 1.
"""
import argparse
import importlib.util
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("tail_table", HERE / "serum-tail-table.py")
tail = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tail)


def fall_time(path, drop, release):
    rate, data = tail.load(path)
    env, win = tail.envelope_db(data, rate)
    _, times = tail.fall_times(env, win, release, [drop])
    return times[0]


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("dir")
    ap.add_argument("dry")
    ap.add_argument("sbpreset")
    ap.add_argument("content_dir")
    ap.add_argument("slot", type=int)
    ap.add_argument("--ref-sub", default="ref")
    ap.add_argument("--match", default=r"^s\d+_d\d+$")
    ap.add_argument("--drop", type=float, default=30.0)
    ap.add_argument("--release", type=float, default=2.2)
    ap.add_argument("--set", action="append", default=[])
    ap.add_argument("--lo", type=float, default=200.0)
    ap.add_argument("--hi", type=float, default=60000.0)
    ap.add_argument("--replay", default=str(HERE.parent / "build-dev/tools/preset-render/synthyboy_fx_replay"))
    args = ap.parse_args()
    root = Path(args.dir) / args.ref_sub
    out = Path(tempfile.mkdtemp(prefix="reverb-fit-")) / "o.wav"

    def replay(size, decay_ms):
        cmd = [args.replay, args.sbpreset, str(args.slot), args.dry, str(out), "--bpm", "120", "--content-dir", args.content_dir,
               f"reverb.size={size}", f"reverb.decay={decay_ms:.3f}", *args.set]
        out.unlink(missing_ok=True)  # the replay tool refuses an existing output file
        subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL)
        return fall_time(out, args.drop, args.release)

    for ref in sorted(root.glob("*.wav"), key=lambda p: p.stem):
        m = re.fullmatch(r"s(\d+)_d(\d+)", ref.stem)
        if not m or not re.search(args.match, ref.stem):
            continue
        size, delay = float(m.group(1)), float(m.group(2))
        want = fall_time(ref, args.drop, args.release)
        if want is None:
            print(f"{ref.stem} {size:g} {delay:g} -    -    -")
            continue
        lo, hi = args.lo, args.hi
        got = None
        for _ in range(14):
            mid = (lo * hi) ** 0.5
            got = replay(size, mid)
            if got is None or got > want:
                hi = mid
            else:
                lo = mid
        mid = (lo * hi) ** 0.5
        got = replay(size, mid)
        print(f"{ref.stem} {size:g} {delay:g} {want:.2f} {mid:.1f} {got if got is None else round(got, 2)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
