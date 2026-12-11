#!/usr/bin/env python3
# SynthyBoy - inspect raw capture windows, related FX source lines and a run log.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Print PCM windows from a capture directory. Defaults select the Strings Delay pulse experiment."""
import argparse
from pathlib import Path
import subprocess
import sys

from scipy.io import wavfile


ROOT = Path(__file__).resolve().parents[1]
FX = Path("core/engine/fx")


def frame_window(text):
    try:
        start, stop = map(int, text.split(":"))
        if 0 <= start < stop:
            return start, stop
    except ValueError:
        pass
    raise argparse.ArgumentTypeError("expected START:STOP with 0 <= START < STOP")


def source_matches(pattern, paths, limit):
    cmd = ["rg", "--no-heading", "--color=never", "--sort=path", "-n", "-e", pattern, "--", *paths]
    result = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
    if result.returncode not in (0, 1):
        raise ValueError(result.stderr.strip())
    print(f"\nSource matches for {pattern}")
    for line in result.stdout.splitlines()[:limit]:
        print(line)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="directory containing the WAV captures")
    parser.add_argument("--tags", nargs="+", default=["dry", "on0", "on34", "on100", "on100fb0"],
                        help="WAV filenames without the .wav extension")
    parser.add_argument("--window", type=frame_window, action="append",
                        help="zero-based START:STOP, end exclusive; repeat for multiple windows")
    parser.add_argument("--channel", type=int, default=0, help="zero-based channel index (default 0)")
    parser.add_argument("--decimals", type=int, default=5, help="decimal places for displayed samples")
    parser.add_argument("--sources", action="store_true", help="show the mix and wake/silence source searches")
    parser.add_argument("--search", action="append", default=[], metavar="REGEX", help="additional regex in the FX sources")
    parser.add_argument("--limit", type=int, default=40, help="maximum lines printed per source search")
    parser.add_argument("--log", type=Path, help="log file, relative to the capture directory or absolute")
    parser.add_argument("--tail-bytes", type=int, default=1700, help="number of trailing log bytes to print")
    args = parser.parse_args()
    if min(args.channel, args.decimals, args.limit, args.tail_bytes) < 0:
        parser.error("channel, decimals, limit and tail size must be nonnegative")
    windows = args.window or [(30844, 30865), (54844, 54862)]
    try:
        for tag in args.tags:
            _, pcm = wavfile.read(args.directory / (tag + ".wav"))
            channels = 1 if pcm.ndim == 1 else pcm.shape[1]
            if args.channel >= channels:
                raise ValueError(f"{tag}: channel {args.channel} requested for {channels}-channel capture")
            samples = pcm if pcm.ndim == 1 else pcm[:, args.channel]
            if any(stop > len(samples) for _, stop in windows):
                raise ValueError(f"{tag}: window exceeds capture length of {len(samples)} frames")
            print(tag, *(samples[start:stop].round(args.decimals) for start, stop in windows))
        if args.sources:
            source_matches("MixGains|classicMix", [FX / "fx_reverb.h", FX / "fx_modules.cpp"], args.limit)
            source_matches("wake|silence|energy", [FX], args.limit)
        for pattern in args.search:
            source_matches(pattern, [FX], args.limit)
        if args.log:
            with (args.directory / args.log).open("rb") as log:
                size = log.seek(0, 2)
                log.seek(max(0, size - args.tail_bytes))
                print(f"\nLog tail ({args.log})")
                sys.stdout.write(log.read().decode("utf-8", errors="replace"))
    except (OSError, ValueError) as exc:
        parser.exit(1, f"{parser.prog}: {exc}\n")


if __name__ == "__main__":
    main()
