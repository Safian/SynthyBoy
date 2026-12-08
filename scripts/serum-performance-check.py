#!/usr/bin/env python3
# SynthyBoy - verify one deterministic MIDI performance fixture on the source plug-in and both native tiers.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

import numpy as np
from scipy.io import wavfile

BLOCK = 512
RATE = 48000
GESTURES = ("control", "wheel", "pressure", "bend", "sustain", "macro1", "legato")


def measure(wav):
    rate, stereo = wavfile.read(wav)
    if rate != RATE or stereo.shape != (150 * BLOCK, 2) or not np.isfinite(stereo).all():
        raise ValueError(f"invalid capture {wav}")
    signal = np.mean(stereo.astype(np.float64), axis=1)

    def level(first, last):
        return float(10 * np.log10(max(1e-18, np.mean(signal[first * BLOCK:last * BLOCK] ** 2))))

    def pitch(first, last):
        x = signal[first * BLOCK:last * BLOCK]
        # Find the strongest fundamental in the octave containing the three programmed pitches.
        n = 131072
        spectrum = np.abs(np.fft.rfft(x * np.hanning(len(x)), n))
        lo, hi = round(200 * n / RATE), round(450 * n / RATE)
        k = lo + int(np.argmax(spectrum[lo:hi]))
        a, b, c = np.log(np.maximum(spectrum[k - 1:k + 2], 1e-30))
        delta = 2 * b - a - c
        return float((k + (0.5 * (c - a) / delta if delta > 0 else 0)) * RATE / n)

    return dict(pre_db=level(30, 44), held_db=level(55, 69), released_db=level(94, 103),
                tail_db=level(130, 143), held_hz=pitch(55, 69), released_hz=pitch(94, 103))


def check(takes):
    failures = []
    for tier, gestures in takes.items():
        for engine in ("source", "native"):
            control = gestures["control"][engine]
            if control["pre_db"] < -60 or abs(control["held_hz"] - 261.626) > 0.3 or control["released_db"] > -80:
                failures.append(f"{tier}/{engine}: control note or release")
            for gesture in GESTURES[1:]:
                take = gestures[gesture][engine]
                if abs(take["pre_db"] - control["pre_db"]) > 0.15 or take["tail_db"] > -80:
                    failures.append(f"{tier}/{engine}/{gesture}: before gesture or after release")
            for gesture in ("wheel", "pressure", "macro1"):
                response = gestures[gesture][engine]["held_db"] - control["held_db"]
                gestures[gesture][engine]["response_db"] = response
                if response < 5:
                    failures.append(f"{tier}/{engine}/{gesture}: no expected gain response")
            if abs(gestures["bend"][engine]["held_hz"] - 293.665) > 0.3:
                failures.append(f"{tier}/{engine}: bend range")
            if abs(gestures["sustain"][engine]["released_db"] - control["held_db"]) > 0.5:
                failures.append(f"{tier}/{engine}: sustain did not hold the note")
            legato = gestures["legato"][engine]
            if legato["released_db"] < -60 or abs(legato["released_hz"] - 391.995) > 0.3:
                failures.append(f"{tier}/{engine}: overlapping second note")
        for gesture in ("wheel", "pressure", "macro1"):
            take = gestures[gesture]
            if abs(take["native"]["response_db"] - take["source"]["response_db"]) > 0.25:
                failures.append(f"{tier}/{gesture}: imported gain response differs")
    return failures


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("probe", "reference-runner", "importer", "plugin", "serum-root", "out"):
        parser.add_argument("--" + key, type=Path, required=True)
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    if any(out.iterdir()):
        parser.error("--out must be empty")

    def run(command):
        subprocess.run(command, check=True, timeout=90)

    fixture = out / "controller.SerumPreset"
    run([args.probe, "--fixture", fixture])
    run([args.reference_runner, "--probe", "--plugin", args.plugin, "--preset", fixture,
         "--dump-state", out / "state", "--timeout", "60"])
    run([args.importer, "--in", fixture, "--serum-root", args.serum_root,
         "--out", out / "presets", "--content-dir", out / "content"])
    takes = {}
    for tier in ("low", "high"):
        takes[tier] = {}
        for gesture in GESTURES:
            folder = out / tier / gesture
            run([args.probe, args.plugin, out / "state.wrapped", out / "presets/controller.sbpreset",
                 out, tier, gesture, folder])
            takes[tier][gesture] = {engine: measure(folder / (engine + ".wav")) for engine in ("source", "native")}
    failures = check(takes)
    for gesture in GESTURES:
        if (out / "high" / gesture / "source.wav").read_bytes() != (out / "low" / gesture / "source.wav").read_bytes():
            failures.append(f"{gesture}: source repetitions differ")
    result = {"fixture_sha256": hashlib.sha256(fixture.read_bytes()).hexdigest(), "takes": takes, "failures": failures}
    (out / "performance.json").write_text(json.dumps(result, indent=2) + "\n")
    for failure in failures:
        print("FAIL", failure)
    print(f"{len(failures)} failed checks")
    return int(bool(failures))


if __name__ == "__main__":
    raise SystemExit(main())
