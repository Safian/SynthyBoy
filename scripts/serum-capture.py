#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Capture a local Serum preset as a playable, finite SynthyBoy multisample instrument."""
import argparse
import ctypes
import math
import os
from pathlib import Path
import subprocess
import sys
import tempfile


RATE = 48000


def grid(text, low):
    values = [int(item) for item in text.split(",")]
    if sorted(set(values)) != values or min(values) < low or max(values) > 127:
        raise ValueError(f"expected ascending distinct MIDI values from {low} to 127")
    return values


def zones(values, lowest, highest):
    cuts = [(a + b) // 2 for a, b in zip(values, values[1:])]
    return zip(values, [lowest] + [n + 1 for n in cuts], cuts + [highest])


def publish(package, output):
    # A normal POSIX rename can overwrite an empty directory created during the render.
    if os.name == "nt":
        package.rename(output)  # Windows rename always refuses an existing destination.
        return
    libc = ctypes.CDLL(None, use_errno=True)
    source, target = os.fsencode(package), os.fsencode(output)
    if sys.platform == "darwin":
        result = libc.renamex_np(source, target, 4)  # RENAME_EXCL
    elif sys.platform.startswith("linux") and hasattr(libc, "renameat2"):
        result = libc.renameat2(-100, source, -100, target, 1)  # AT_FDCWD, RENAME_NOREPLACE
    else:
        # POSIX fallback for hosts without an exclusive rename operation.
        output.mkdir()
        try:
            package.rename(output)
        except OSError:
            output.rmdir()
            raise
        return
    if result:
        code = ctypes.get_errno()
        raise OSError(code, os.strerror(code), output)


def capture(args):
    keys, velocities = grid(args.keys, 0), grid(args.velocities, 1)
    if not (0 < args.hold <= 60 and 0 < args.tail <= 10 and 1 <= args.bpm <= 999):
        raise ValueError("hold must be in (0, 60] s, tail in (0, 10] s and BPM in [1, 999]")
    hold, tail = (math.floor(n * RATE + 0.5) for n in (args.hold, args.tail))
    if min(hold, tail) < 16:
        raise ValueError("hold and tail must each contain at least 16 samples")
    count = len(keys) * len(velocities)
    if count * 2 > 4096 or count * (hold + tail) > 24_000_000:
        raise ValueError("grid exceeds the SynthyBoy instrument zone or decoded-frame limit")
    preset = args.preset.resolve(strict=True)
    formats = {".serumpreset", ".fxp"}
    if preset.suffix.lower() not in formats or not preset.is_file():
        raise ValueError("expected a .SerumPreset or .fxp file")
    output = args.out.absolute()
    if os.path.lexists(output):
        raise ValueError(f"output already exists: {output}")
    runner = args.reference_runner.resolve(strict=True)
    packer = args.packer.resolve(strict=True)
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as temp:
        work = Path(temp)
        regions = []
        env = {**os.environ, "AB_FORMAT": "serum", "AB_SAMPLE_RATE": str(RATE),
               "AB_BPM": str(args.bpm), "AB_TRANSPORT_PLAYING": "1" if args.playing else "0"}
        for key, lokey, hikey in zones(keys, keys[0], keys[-1]):
            for velocity, lovel, hivel in zones(velocities, 1, 127):
                tag = f"key{key:03}-vel{velocity:03}"
                name = tag + ".wav"
                subprocess.run([runner, "--preset", preset, "--out", work / name, "--id", tag,
                                "--notes", f"{key}:{velocity}:0:{hold / RATE:.15g}",
                                "--length", f"{(hold + tail) / RATE:.15g}", "--timeout", "45"],
                               env=env, check=True, timeout=90)
                common = (f"<region> sample={name} pitch_keycenter={key} lokey={lokey} hikey={hikey} "
                          f"lovel={lovel} hivel={hivel} amp_veltrack=0")
                regions.extend((f"{common} loop_mode=no_loop end={hold - 1}",
                                f"{common} trigger=release loop_mode=one_shot offset={hold}"))
        sfz = work / "capture.sfz"
        sfz.write_text("\n".join(regions) + "\n", encoding="utf-8")
        package = work / "package"
        subprocess.run([packer, sfz, package, preset.stem + " (capture)", str(hold + tail)], check=True)
        publish(package, output)
    print(output / "capture.sbpreset")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("preset", type=Path)
    parser.add_argument("--out", type=Path, required=True, help="new package directory")
    parser.add_argument("--reference-runner", type=Path, required=True)
    parser.add_argument("--packer", type=Path, required=True, help="built synthyboy_capture_pack executable")
    parser.add_argument("--keys", default="36,42,48,54,60,66,72,78,84")
    parser.add_argument("--velocities", default="32,80,120")
    parser.add_argument("--hold", type=float, default=2.0, help="held part in seconds")
    parser.add_argument("--tail", type=float, default=2.0, help="post-release capture in seconds")
    parser.add_argument("--bpm", type=float, default=120.0)
    parser.add_argument("--playing", action="store_true", help="run the reference host transport during capture")
    try:
        capture(parser.parse_args())
    except (ValueError, OSError, subprocess.SubprocessError) as error:
        parser.exit(1, f"capture failed: {error}\n")


if __name__ == "__main__":
    main()
