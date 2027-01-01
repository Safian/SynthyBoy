#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 tools/sound-check/sound-check.py PLUGIN_FOLDER --out DIR [--only WORD]... [--wav]
Plays a built aarch64 device package in a Linux container (render_package.cpp) and checks the recorded sound with numbers:
  factory   every factory program, one note and a chord: finite, not silent, no overload, no direct current, ends after the keys
  convolve, grain-warp, lfo-point, noise-sample, arp, swing, env-level, chorus-filter   what a control does against its law in docs/dsp-knowledge/
Prints one line per check (ok / FAIL, the numbers), exit 1 when one fails. --only WORD: the cases whose name holds WORD. --wav: also OUT/*.wav to listen to.
Environment: MPC_SDK (path to the MPC plugin SDK), SOUND_IMAGE (an arm64 image with g++; default debian:bookworm, g++ is then installed in the container)."""
import argparse
import hashlib
import json
import math
import os
import subprocess
import sys
import wave
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
RATE = 44100
PACK = "com.safian.synthyboy.factory-samples"
PARTS = 4   # processes that render side by side
STEP = 0.125   # a sixteenth at 120 BPM


def ref(path, **more):
    data = (ROOT / "content/factory-samples" / path).read_bytes()
    return {"pack": PACK, "file": path, "sha256": hashlib.sha256(data).hexdigest(), "name": Path(path).stem, **more}


def sample(osc, path):
    with wave.open(str(ROOT / "content/factory-samples" / path)) as w:
        return ref(path, osc=osc, sample_rate=w.getframerate(), frames=w.getnframes(), channels=w.getnchannels())


def state(params, **content):
    base = {"master.volume": -9, "filter1.on": 0, "osc1.random_phase": 0}
    return {"format": "synthyboy-state", "version": 1, "params": {**base, **params}, **({"content": content} if content else {})}


def effect(name, **values):
    """Pool slot 1 switched on with the effect `name`: the schema defaults (docs/params.json, "fxTypes"), then `values` (the last part of the schema key, plain value)."""
    types = json.loads((ROOT / "docs/params.json").read_text(encoding="utf-8"))["fxTypes"]
    kind = next(t for t in types if t["name"] == name)
    out = {"fxi01.type": kind["type"], "fxi01.on": 1}
    for k, row in enumerate(kind["params"], 1):
        value = row["slotDefault"]
        short = row["key"].split(".", 1)[1]
        if short in values:
            low, high, plain = row["min"], row["max"], values.pop(short)
            if row["scale"] == "log":
                value = math.log(plain / low) / math.log(high / low)
            else:
                assert row["scale"] in ("linear", "stepped", "exp_skew"), row["scale"]
                value = ((plain - low) / (high - low)) ** (row["skew"] if row["scale"] == "exp_skew" else 1)
        out[f"fxi01.p{k:02d}"] = value
    assert not values, f"no parameter {list(values)} in {name}"
    return out


PLUCK = {"env1.attack": 0, "env1.decay": 30, "env1.sustain": 0, "env1.release": 5}


def arp(steps, **params):
    return state({**PLUCK, "seq.on": 1, "seq.engine": 0, "seq.mode": 7, "seq.rate_beat": 16, "seq.steps": 4, **{"seq." + k: v for k, v in params.items()}}, arp_steps=steps)


def destination(key):
    """The choice value of a modulation destination (docs/params.json)."""
    table = json.loads((ROOT / "docs/params.json").read_text(encoding="utf-8"))["modDestinations"]
    return next(d["choice"] for d in table if d["key"] == key)


def lfo_shape(**mod):
    """LFO 1: a tent whose top point is moved by Macro 1, on the pan of Osc A."""
    top = {"x": 0.5, "y": 0.5, "power": 0, **({"mod_y": mod} if mod else {})}
    return state({"lfo1.shape": 12, "lfo1.rate": 1, "macro.1": 100, "mod01.source": 7, "mod01.destination": destination("osc1.pan"), "mod01.amount": 50},
                 lfo_shapes=[{"lfo": 1, "name": "tent", "points": [{"x": 0, "y": 0, "power": 0}, top, {"x": 1, "y": 0, "power": 0}]}])


RISERS = {p["name"] for p in json.loads((ROOT / "content/presets/index.json").read_text(encoding="utf-8"))["presets"] if p["group"] == "Riser"}


def program_names():
    """The factory programs in the order of the host list; program 0 is Init."""
    return [p["name"] for p in json.loads((ROOT / "content/presets/index.json").read_text(encoding="utf-8"))["presets"]]


def cases():
    held = "0:48:100:1.5"
    out = {}
    for i, name in enumerate(program_names(), 1):
        length = 8 if name in RISERS else 2   # they rise for up to four bars
        out[f"factory-{i:02d}-note"] = (f"#{i}", length + 6, f"0:48:100:{length}")
        out[f"factory-{i:02d}-chord"] = (f"#{i}", length + 6, ",".join(f"0:{k}:100:{length}" for k in (48, 55, 60, 64)))
    out["convolve-none"] = (state(PLUCK), 4, held)
    for name in ("cabinet_colour", "plate", "small_room"):
        out[f"convolve-{name}"] = (state({**PLUCK, **effect("Convolve", mix=100, ir=1)}, impulses=[ref(f"impulses/{name}.wav")]), 4, held)
    grain = {"osc1.on": 0, "osc2.on": 1, "osc2.type": 2, "osc2.unison.voices": 1}
    loop = [sample(2, "samples/chord_pad_sections.wav")]
    for name, extra in {"none": {}, "tube": {"osc2.warp.type": 24, "osc2.warp.amount": 80}, "lpf-in-2": {"osc2.warp2.type": 22, "osc2.warp2.amount": 80},
                        "both": {"osc2.warp.type": 24, "osc2.warp.amount": 80, "osc2.warp2.type": 22, "osc2.warp2.amount": 80}}.items():
        out[f"grain-warp-{name}"] = (state({**grain, **extra}, samples=loop), 3, "0:60:100:2.5")
    out["lfo-point-plain"] = (lfo_shape(), 4, "0:60:100:3.9")
    out["lfo-point-amount"] = (lfo_shape(source="macro1", amount=0.5), 4, "0:60:100:3.9")
    out["lfo-point-offset"] = (lfo_shape(source="macro1", amount=0.5, offset=-0.5), 4, "0:60:100:3.9")
    noise = {"osc1.on": 0, "noise.on": 1, "noise.type": 1, "noise.level": 75, "noise.loop_mode": 0}
    tone = [sample(5, "samples/bowed_tone.wav")]
    for name, extra in {"color-0": {}, "color-minus": {"noise.filter": -50}, "color-plus": {"noise.filter": 50}, "start-50": {"noise.phase": 50}, "loop": {"noise.loop_mode": 1}, "bounce": {"noise.loop_mode": 2}}.items():
        out[f"noise-sample-{name}"] = (state({**noise, **extra}, samples=tone), 8, "0:60:100:7.5")
    keys = "0:48:100:1.9,0:55:100:1.9,0:60:100:1.9,0:64:100:1.9"
    first = {"step": 0, "note": 0, "velocity": 0.5, "length": 1}
    everyone = [dict(first, note=n) for n in range(4)]
    out["arp-plain"] = (arp([first]), 2.2, keys)
    out["arp-offset"] = (arp([dict(first, offset=0.5)]), 2.2, keys)
    out["arp-chance-0"] = (arp([dict(first, chance=0)]), 2.2, keys)
    out["arp-chance-50"] = (arp([dict(first, step=s, chance=0.5) for s in range(4)]), 16, "0:48:100:15.9")
    out["arp-random"] = (arp([dict(first, random=1)]), 8, "0:48:100:7.9")
    out["arp-strum"] = (arp([dict(n, strum=0.5) for n in everyone]), 2.2, keys)
    out["arp-ramp"] = (arp([dict(first, step=s) for s in range(4)], vel_ramp=1, vel_time=1000, vel_target=1), 2.2, keys)
    out["swing-50"] = (arp([dict(first, step=s) for s in range(4)], start=1), 2.2, keys)
    straight = arp([dict(first, step=s) for s in range(4)], start=1)
    straight["params"].update({"master.swing": 75, "master.swing_division": 3})
    out["swing-75"] = (straight, 2.2, keys)
    eighths = arp([dict(first, step=s) for s in range(4)], start=1, division=4)   # steps longer than the swing's division
    from_key = arp([dict(first, step=s) for s in range(4)], start=0)
    for name, s, notes in (("eighths", eighths, keys), ("from-key", from_key, keys.replace("0:", "0.0625:", 1).replace(",0:", ",0.0625:"))):   # the key half a step off the beat
        s["params"].update({"master.swing": 75, "master.swing_division": 3})
        out[f"swing-75-{name}"] = (s, 2.2, notes)
    slow = {"env1.attack": 500, "env1.decay": 100, "env1.sustain": 100, "env1.release": 500}
    for name, extra in {"plain": {}, "start": {"env1.start": 50}, "end": {"env1.end": 50}}.items():
        out[f"env-level-{name}"] = (state({**slow, **extra}), 4, "0:60:100:1.5")
    wide = {"osc1.on": 0, "noise.on": 1, "noise.level": 75}
    for name, mode in (("low", 0), ("high", 1)):
        out[f"chorus-filter-{name}"] = (state({**wide, **effect("Chorus", mix=100, filter_cutoff=1000, filter_mode=mode)}), 3, "0:60:100:2.9")
    return out


def db(x):
    return 20 * np.log10(max(float(x), 1e-9))


def rms(x):
    return float(np.sqrt(np.mean(np.square(x)))) if len(x) else 0.0


def cut(a, start, end):
    return a[int(start * RATE):int(end * RATE)]


def centroid(x):
    s = np.abs(np.fft.rfft(x[:, 0] * np.hanning(len(x)))) ** 2
    f = np.fft.rfftfreq(len(x), 1 / RATE)
    return float((s * f).sum() / max(s.sum(), 1e-30))


def band(x, low, high):
    s = np.abs(np.fft.rfft(x[:, 0] * np.hanning(len(x)))) ** 2
    f = np.fft.rfftfreq(len(x), 1 / RATE)
    return 10 * np.log10(max(float(s[(f >= low) & (f < high)].sum()), 1e-30))


def onsets(a, gap=0.02):
    """Times where the level of 2 ms rises by 6 dB over the 6 ms before it."""
    n = int(0.002 * RATE)
    level = np.array([rms(a[i:i + n]) for i in range(0, len(a) - n, n)]) + 1e-5
    found = []
    for i in range(len(level)):
        before = level[max(0, i - 3):i].max() if i else 1e-5
        if level[i] > 2 * before and level[i] > 0.02 * level.max() and (not found or i * 0.002 - found[-1] > gap):
            found.append(i * 0.002)
    return found


class Report:
    def __init__(self):
        self.failed = 0

    def check(self, name, good, text):
        self.failed += not good
        print(f"{'ok  ' if good else 'FAIL'} {name}: {text}")


def judge(audio, r, names):
    for name, a in audio.items():
        peak = float(np.abs(a).max())
        r.check(f"{name} finite", bool(np.isfinite(a).all()), f"peak {db(peak):.1f} dBFS")
        if name.startswith("factory"):
            keys_up = len(a) / RATE - 6
            body, tail = cut(a, 0.1, keys_up), a[-RATE // 2:]
            steps = np.abs(np.diff(a[:, 0]))
            r.check(f"{name} {names[name]}", names[name] == program_names()[int(name[8:10]) - 1] and 0.03 < peak < 1 and abs(float(a.mean())) < 0.01 and db(rms(tail)) < db(peak) - 40,
                    f"body {db(rms(body)):.1f} dB, crest {db(peak) - db(rms(body)):.1f} dB, direct current {float(a.mean()):+.4f}, end {db(rms(tail)):.0f} dB, largest step {steps.max():.2f}, "
                    f"left/right {db(rms(body[:, 0])) - db(rms(body[:, 1])):+.1f} dB")
    has = audio.__contains__
    if has("convolve-none"):
        for ir in ("cabinet_colour", "plate", "small_room"):
            dry, wet = audio["convolve-none"], audio[f"convolve-{ir}"]
            r.check(f"convolve {ir}", rms(wet) > 1e-4 and rms(wet - dry) > 0.1 * rms(dry),
                    f"level {db(rms(wet)):.1f} dB (dry {db(rms(dry)):.1f}), 0.3 .. 0.6 s {db(rms(cut(wet, .3, .6))):.0f} dB (dry {db(rms(cut(dry, .3, .6))):.0f}), centroid {centroid(cut(wet, 0, 1)):.0f} Hz (dry {centroid(cut(dry, 0, 1)):.0f})")
    if has("grain-warp-none"):
        plain = cut(audio["grain-warp-none"], .7, 2.4)
        for n in ("tube", "lpf-in-2", "both"):
            x = cut(audio[f"grain-warp-{n}"], .7, 2.4)
            r.check(f"grain-warp {n}", rms(x) > 1e-4 and rms(x - plain) > 0.02 * rms(plain), f"level {db(rms(x)):.1f} dB (plain {db(rms(plain)):.1f}), centroid {centroid(x):.0f} Hz (plain {centroid(plain):.0f}), change {db(rms(x - plain) / rms(plain)):.0f} dB")
    if has("lfo-point-plain"):
        def swing(a):
            b = [a[i:i + 441] for i in range(RATE, 3 * RATE, 441)]
            p = np.array([(rms(x[:, 1]) - rms(x[:, 0])) / (rms(x[:, 0]) + rms(x[:, 1]) + 1e-9) for x in b])
            return float(p.min()), float(p.max())
        plain, amount, offset = (swing(audio[f"lfo-point-{n}"]) for n in ("plain", "amount", "offset"))
        r.check("lfo-point amount", amount[1] > plain[1] + 0.1, f"pan {plain[0]:+.2f} .. {plain[1]:+.2f}, with amount 0.5 {amount[0]:+.2f} .. {amount[1]:+.2f}")
        r.check("lfo-point offset", abs(offset[1] - plain[1]) < 0.02, f"offset -0.5 takes the amount back: {offset[0]:+.2f} .. {offset[1]:+.2f}")
    if has("noise-sample-color-0"):
        def length(a):
            loud = np.nonzero(np.abs(a).max(axis=1) > 0.01 * np.abs(a).max())[0]
            return loud[-1] / RATE
        zero, minus, plus, start, loop, bounce = (audio[f"noise-sample-{n}"] for n in ("color-0", "color-minus", "color-plus", "start-50", "loop", "bounce"))
        r.check("noise-sample color", length(plus) < length(zero) < length(minus), f"length {length(minus):.2f} s at -50, {length(zero):.2f} s at 0, {length(plus):.2f} s at +50")
        r.check("noise-sample start", 0.3 < length(start) / length(zero) < 0.7, f"START 50 % plays {length(start) / length(zero) * 100:.0f} % of the length")
        r.check("noise-sample loop", length(loop) > 7 and length(bounce) > 7 and rms(loop - bounce) > 0.01 * rms(loop), f"sounds {length(loop):.1f} s, bounce {length(bounce):.1f} s")
    if has("arp-plain"):
        at = {n: onsets(audio[f"arp-{n}"]) for n in ("plain", "offset", "chance-0", "chance-50", "random", "strum", "ramp")}
        near = lambda got, want: len(got) == len(want) and all(abs(g - w) < 0.006 for g, w in zip(got, want))
        bars = [0, .5, 1, 1.5]
        show = lambda t: " ".join(f"{x:.3f}" for x in t[:10])
        r.check("arp plain", near(at["plain"], bars), show(at["plain"]))
        r.check("arp offset 0.5 step", near(at["offset"], [b + STEP / 2 for b in bars]), show(at["offset"]))
        r.check("arp chance 0", rms(audio["arp-chance-0"]) < 1e-5, f"{db(rms(audio['arp-chance-0'])):.0f} dB")
        r.check("arp chance 0.5", 40 <= len(at["chance-50"]) <= 88, f"{len(at['chance-50'])} of 128 steps")
        level = lambda name: [db(np.abs(cut(audio[name], t, t + .05)).max()) for t in at[name[4:]]]
        random = level("arp-random")
        r.check("arp random", len(random) > 4 and max(random) - min(random) > 3, "peaks " + " ".join(f"{x:.0f}" for x in random))
        r.check("arp strum 0.5 step", near(at["strum"], sorted(b + k * STEP / 2 for b in bars for k in range(4))), show(at["strum"]))
        ramp = level("arp-ramp")
        r.check("arp velocity ramp", ramp[0] - ramp[-1] > 6 and all(a >= b - .5 for a, b in zip(ramp, ramp[1:])), "peaks " + " ".join(f"{x:.0f}" for x in ramp))
    if has("swing-50"):
        even, late = onsets(audio["swing-50"]), onsets(audio["swing-75"])
        text = " ".join(f"{x:.3f}" for x in even[:5]) + " / " + " ".join(f"{x:.3f}" for x in late[:5])
        r.check("swing 75 %", len(late) > 4 and abs((late[1] - late[0]) / (late[2] - late[0]) - .75) < .03 and abs((even[1] - even[0]) / (even[2] - even[0]) - .5) < .03, text)
        for name in ("eighths", "from-key"):
            at = onsets(audio[f"swing-75-{name}"])
            r.check(f"swing 75 % {name}", len(at) > 4 and abs((at[1] - at[0]) / (at[2] - at[0]) - .75) < .03, " ".join(f"{x:.3f}" for x in at[:5]))
    if has("env-level-plain"):
        p, s, e = (audio[f"env-level-{n}"] for n in ("plain", "start", "end"))
        r.check("env start", rms(cut(s, 0, .05)) > 4 * rms(cut(p, 0, .05)), f"first 50 ms {db(rms(cut(s, 0, .05))):.0f} dB, plain {db(rms(cut(p, 0, .05))):.0f} dB, held {db(rms(cut(p, 1, 1.4))):.0f} dB")
        r.check("env end", rms(cut(e, 1.9, 1.99)) > 2 * rms(cut(p, 1.9, 1.99)), f"end of the release {db(rms(cut(e, 1.9, 1.99))):.0f} dB, plain {db(rms(cut(p, 1.9, 1.99))):.0f} dB, 1 s later {db(rms(cut(e, 3, 3.5))):.0f} dB")
    if has("chorus-filter-low"):
        lo, hi = (cut(audio[f"chorus-filter-{n}"], .5, 2.8) for n in ("low", "high"))
        tilt = lambda x: band(x, 4000, 12000) - band(x, 50, 300)
        r.check("chorus filter mode", tilt(hi) > tilt(lo) + 20, f"4-12 kHz against 50-300 Hz: low pass {tilt(lo):.0f} dB, high pass {tilt(hi):.0f} dB")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--only", action="append", default=[])
    parser.add_argument("--wav", action="store_true")
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    chosen = {n: c for n, c in cases().items() if not args.only or any(w in n for w in args.only)}
    jobs = []
    for name, (what, seconds, notes) in chosen.items():
        if isinstance(what, dict):
            (out / f"{name}.json").write_text(json.dumps(what, separators=(",", ":")), encoding="utf-8")
            what = f"/out/{name}.json"
        jobs.append(f"/out/{name}.f32\t{what}\t{seconds}\t{notes}\n")
    for i in range(PARTS):
        (out / f"jobs{i}.tsv").write_text("".join(jobs[i::PARTS]), encoding="utf-8")
    library = next((args.plugin / "VST").glob("*arm64.so")).name
    script = ('set -e; command -v g++ >/dev/null || { apt-get update && apt-get install -y g++; } >/dev/null 2>&1; '
              'g++ -std=c++17 -O2 -w -I /sdk /src/tools/sound-check/render_package.cpp -o /tmp/render -ldl; for i in $(seq 0 ' + str(PARTS - 1) + '); do /tmp/render "/plugin/VST/$1" /out/jobs$i.tsv & p="$p $!"; done; for j in $p; do wait $j; done')
    run = subprocess.run(["docker", "run", "--rm", "--platform", "linux/arm64", "-v", f"{ROOT}:/src:ro", "-v", f"{os.environ['MPC_SDK']}/framework:/sdk:ro",
                          "-v", f"{args.plugin.resolve()}:/plugin:ro", "-v", f"{out}:/out", os.environ.get("SOUND_IMAGE", "debian:bookworm"), "bash", "-c", script, "_", library],
                         capture_output=True, text=True)
    if run.returncode:
        sys.exit(run.stdout[-1000:] + run.stderr[-3000:])
    audio = {n: np.fromfile(out / f"{n}.f32", dtype="<f4").reshape(-1, 2) for n in chosen}
    if args.wav:
        for n, a in audio.items():
            with wave.open(str(out / f"{n}.wav"), "wb") as w:
                w.setnchannels(2), w.setsampwidth(2), w.setframerate(RATE)
                w.writeframes((np.clip(np.nan_to_num(a), -1, 1) * 32767).astype("<i2").tobytes())
    report = Report()
    names = {Path(line.split("\t")[0]).stem: line.split("\t")[3] for line in run.stdout.splitlines()}
    judge(audio, report, names)
    print(f"sound-check: {len(audio)} recordings, {report.failed} failed")
    sys.exit(1 if report.failed else 0)


if __name__ == "__main__":
    main()
