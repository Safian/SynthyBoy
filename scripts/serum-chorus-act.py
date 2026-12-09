#!/usr/bin/env python3
# SynthyBoy - activity time of the source chorus sweep from click pairs: capture the clicks through the source chorus, track the sweep phase per click, print the phase advance per gap.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage:
  serum-chorus-act.py make OUTDIR --template TPL.SerumPreset [--slot 1] [--rate 0.8] [--feedback 13.4] [--level 0.15] [--depth 6] [--delay 18] [--delay2 1]
                          [--gaps 0.05,0.1,...] [--first 1.0] [--spacing 5.0] [--singles N] [--first-times T1,T2,...] [--tag NAME] [--extra-set KEY=VAL]
  serum-chorus-act.py phase OUTDIR [--tag NAME] [--delay 18] [--delay2 1] [--depth 6] [--series]
  serum-chorus-act.py --help

make: writes OUTDIR/NAME.SerumPreset (chorus on) and NAME-in.SerumPreset (chorus off, same clicks) from the template (isolated chorus slot --slot of FXRack0, probe oscillator volume --level) and
captures both with the reference runner (needs SERUM_ROOT, SERUM_REFERENCE_RUNNER) to OUTDIR/ref; the click times and the settings go to OUTDIR/NAME.json. Clicks come in pairs: pair i has
its first click at first + i * spacing and the second one after gaps[i] seconds; --first-times adds single clicks at those times before the pairs (sweep position at the first input).
phase: per click the two tap delays of both channels (Wiener deconvolution of the click, as serum-chorus-track.py click_taps), the sweep phase (the model of Chorus::processClassic: tap 1 =
delay1 + extent * tri(ph), tap 2 = delay2 + extent * (1 - tri(ph)), right channel phase + 0.25, triangle tri = 1 - |2 ph - 1|) and per pair the phase advance converted to seconds of sweep
activity A = advance / rate (modulo one period) against the gap. Exit 0; 1 on a bad file or failed capture."""
import argparse
import importlib.util
import json
import os
import subprocess
import sys

import numpy as np

here = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("chtrack", os.path.join(here, "serum-chorus-track.py"))
chtrack = importlib.util.module_from_spec(spec)
spec.loader.exec_module(chtrack)

GAPS = "0.05,0.1,0.15,0.2,0.25,0.3,0.35,0.4,0.5,0.6,0.7,0.85"


def probe(*args):
    r = subprocess.run([sys.executable, os.path.join(here, "serum-fx-probe.py"), *args], capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError(r.stdout + r.stderr)


def clicks(meta):
    t = [float(v) for v in meta["single_times"]]
    pairs = []
    for i, g in enumerate(meta["gaps"]):
        a = meta["first"] + i * meta["spacing"]
        pairs.append((a, a + g))
        t += [a, a + g]
    return t, pairs


def make(a):
    os.makedirs(os.path.join(a.outdir, "ref"), exist_ok=True)
    gaps = [float(v) for v in a.gaps.split(",")] if a.gaps else []
    singles = [float(v) for v in a.first_times.split(",")] if a.first_times else []
    meta = dict(nofit=a.no_fit, win=a.win, max_ms=a.max_ms, rate=a.rate, feedback=a.feedback, level=a.level, depth=a.depth, delay=a.delay, delay2=a.delay2, gaps=gaps, first=a.first, spacing=a.spacing, single_times=singles)
    times, _ = clicks(meta)
    notes = ",".join(f"60:100:{t:.4f}:0.002" for t in sorted(times))
    duration = max(times) + 4.0
    name = a.tag
    common = ["--template", a.template, "--rack", "FXRack0", "--only-slot", str(a.slot), "--osc-volume", str(a.level)]
    if not a.bare:
        common += ["--set", f"kParamRate={a.rate}", "--set", f"kParamFeedback={a.feedback}", "--set", f"kParamDepth={a.depth}", "--set", f"kParamDelay={a.delay}", "--set", f"kParamDelay2={a.delay2}"]
    for kv in a.extra_set:
        common += ["--set", kv]
    for suffix, extra in (("", []), ("-in", ["--set", "kParamEnable=0"])):
        path = os.path.join(a.outdir, name + suffix + ".SerumPreset")
        probe("make-clean", *common, *extra, "--out", path)
        probe("capture", "--out", os.path.join(a.outdir, "ref"), "--notes", notes, "--duration", f"{duration:.2f}", "--force", path)
    with open(os.path.join(a.outdir, name + ".json"), "w") as f:
        json.dump(meta, f)
    print(f"captured {name}: {len(times)} clicks, {duration:.1f} s")


def tri(ph):
    return 1.0 - abs(2.0 * (ph - np.floor(ph)) - 1.0)


PHASES = np.arange(0.0, 1.0, 0.0005)


def model_taps(q, ph):
    """longer and shorter tap of both channels for sweep phase ph (arrays): tap 1 = d1 + ext tri(ph), tap 2 = d2 + ext (1 - tri(ph)), right channel ph + 0.25."""
    d1, d2, ext = q
    aL, bL = d1 + ext * tri(ph), d2 + ext * (1.0 - tri(ph))
    aR, bR = d1 + ext * tri(ph + 0.25), d2 + ext * (1.0 - tri(ph + 0.25))
    return (np.maximum(aL, bL), np.minimum(aL, bL), np.maximum(aR, bR), np.minimum(aR, bR))


def solve_phase(q, row):
    """phase of one click: the grid phase whose four model taps are nearest (ms rms) to the measured long / short taps of left and right."""
    m = np.array([row[0][0], row[0][1], row[1][0], row[1][1]])
    if not np.all(np.isfinite(m)):
        return float("nan"), float("nan")
    mod = model_taps(q, PHASES)
    e = sum((mod[i] - m[i]) ** 2 for i in range(4))
    k = int(np.argmin(e))
    return float(PHASES[k]), float(np.sqrt(e[k] / 4.0))


def fit_model(rows, q0):
    """(d1, d2, ext) in ms minimising the phase-solved tap residual over all clicks."""
    from scipy.optimize import minimize

    def cost(q):
        tot = 0.0
        for r in rows:
            ph, e = solve_phase(q, r)
            tot += 0.0 if not np.isfinite(e) else e * e
        return tot
    return minimize(cost, q0, method="Nelder-Mead", options=dict(xatol=0.02, fatol=1e-3)).x


def phase_table(meta, wetp, dryp, win, max_ms):
    rate, dry = chtrack.load(dryp)
    wet = chtrack.load(wetp)[1]
    times, _ = clicks(meta)
    w, hi = int(win * rate), int(max_ms * 0.001 * rate)
    raw = {}
    for t in sorted(times):
        s = int(t * rate)
        row = []
        for ch in (0, 1):
            taps = chtrack.click_taps(dry[s:s + w, ch], wet[s:s + w, ch], rate, hi)
            ds = sorted(v[0] for v in taps[:2])
            row.append((ds[-1], ds[0]) if len(ds) >= 2 else (float("nan"), float("nan")))
        raw[round(t, 4)] = row
    ext0 = 77.08 * min(meta["depth"] / 32.0, 0.8125)
    q0 = [max(0.0, (meta["delay"] - 1.0) / 0.95) - 0.05, max(0.0, (meta["delay2"] - 1.0) / 0.95) + 0.30, ext0]
    q = q0 if meta.get("nofit") else fit_model(list(raw.values())[2:], q0)
    return {t: (*solve_phase(q, row), row) for t, row in raw.items()}, q


def probes(a):
    """Tap delays of a probe click that follows a primer click by TAG-specific delays: the capture of the primer alone (--base) is subtracted from the capture of primer + probe, in the wet and in the dry
    capture, and the difference window at the probe time is deconvolved (taps of left and right, long and short)."""
    base = a.base
    for tag in a.tags.split(","):
        with open(os.path.join(a.outdir, tag + ".json")) as f:
            meta = json.load(f)
        t0, t1 = sorted(meta["single_times"])[:2]
        wd = "ours" if a.ours is not None else "ref"
        wname = tag + a.ours + ".wav" if a.ours is not None else tag + ".wav"
        bname = base + a.ours + ".wav" if a.ours is not None else base + ".wav"
        rate, dry_t = chtrack.load(os.path.join(a.outdir, "ref", tag + "-in.wav"))
        dry_b = chtrack.load(os.path.join(a.outdir, "ref", base + "-in.wav"))[1]
        wet_t = chtrack.load(os.path.join(a.outdir, wd, wname))[1]
        wet_b = chtrack.load(os.path.join(a.outdir, wd, bname))[1]
        n = min(len(dry_t), len(dry_b), len(wet_t), len(wet_b))
        dd, ww = dry_t[:n] - dry_b[:n], wet_t[:n] - wet_b[:n]
        s = int(t1 * rate)
        w, hi = int(0.045 * rate), int(0.044 * rate)
        cells = []
        for ch in (0, 1):
            taps = chtrack.click_taps(dd[s:s + w, ch], ww[s:s + w, ch], rate, hi)
            ds = sorted(v[0] for v in taps[:2])
            cells.append("  ".join(f"{d:6.2f}" for d in ds) if len(ds) == 2 else "   -      -  ")
        print(f"delta {t1 - t0:6.3f} s  L short/long {cells[0]}   R {cells[1]}")
    return 0


def replay(a):
    """Import OUTDIR/TAG.SerumPreset (needs SERUM_ROOT), replay the input capture through the chorus slot into OUTDIR/ours/TAG[SUFFIX].wav."""
    root = os.path.dirname(here)
    imp = os.path.join(a.outdir, "imp-" + a.tag)
    subprocess.run(["rm", "-rf", imp], check=True)
    os.makedirs(imp)
    r = subprocess.run([os.path.join(root, "build-dev/tools/serum-import/synthyboy_serum_import"), "--in", os.path.join(a.outdir, a.tag + ".SerumPreset"), "--out", imp, "--content-dir", os.path.join(imp, "content"),
                        "--serum-root", os.environ["SERUM_ROOT"]], capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError(r.stdout + r.stderr)
    sb = [f for f in os.listdir(imp) if f.endswith(".sbpreset")][0]
    os.makedirs(os.path.join(a.outdir, "ours"), exist_ok=True)
    out = os.path.join(a.outdir, "ours", a.tag + a.suffix + ".wav")
    if os.path.exists(out):
        os.remove(out)
    r = subprocess.run([os.path.join(root, "build-dev/tools/preset-render/synthyboy_fx_replay"), os.path.join(imp, sb), str(a.slot), os.path.join(a.outdir, "ref", a.tag + "-in.wav"), out, "--bpm", "120",
                        "--content-dir", os.path.join(imp, "content"), *a.set], capture_output=True, text=True)
    subprocess.run(["rm", "-rf", os.path.join(imp, "content")], check=True)
    if r.returncode != 0:
        raise RuntimeError(r.stdout + r.stderr)
    print(f"replayed {out}")
    return 0


def activities(meta, tab):
    """(A of every pair, activity carried from the second click of a pair to the first click of the next pair) in seconds, the first pair left out unless single clicks come before it (then the first
    pair follows the very first input: the sweep position at its first click is returned as the third array, in cycles)."""
    rate = meta["rate"]
    _, pairs = clicks(meta)
    pa, carried, first = [], [], []
    for i, (t1, t2) in enumerate(pairs):
        p1, p2 = tab[round(t1, 4)][0], tab[round(t2, 4)][0]
        if i == 0 and meta["single_times"]:
            first.append(p1)
        if i > 0 or meta["single_times"]:
            pa.append(((p2 - p1) % 1.0) / rate)
            if i > 0:
                carried.append(((p1 - tab[round(pairs[i - 1][1], 4)][0]) % 1.0) / rate)
    return np.array(pa), np.array(carried), np.array(first)


def score(a):
    """Per tag: mean and rms of (ours - source) of the pair activity and of the carried activity, milliseconds."""
    tot = []
    for tag in a.tags.split(","):
        with open(os.path.join(a.outdir, tag + ".json")) as f:
            meta = json.load(f)
        dry = os.path.join(a.outdir, "ref", tag + "-in.wav")
        src, _ = phase_table(meta, os.path.join(a.outdir, "ref", tag + ".wav"), dry, meta.get("win", 0.045), meta.get("max_ms", 44.0))
        ours, _ = phase_table(meta, os.path.join(a.outdir, "ours", tag + a.suffix + ".wav"), dry, meta.get("win", 0.045), meta.get("max_ms", 44.0))
        if a.taps:
            dt = []
            for t in sorted(src):
                if t == min(src):
                    continue
                for c in range(2):
                    dt += [ours[t][2][c][0] - src[t][2][c][0], ours[t][2][c][1] - src[t][2][c][1]]
                    if a.detail:
                        print(f"   t {t:7.3f} {'LR'[c]} source {src[t][2][c][0]:6.2f} {src[t][2][c][1]:6.2f}  ours {ours[t][2][c][0]:6.2f} {ours[t][2][c][1]:6.2f}  diff {dt[-2]:+7.2f} {dt[-1]:+7.2f}")
            d = np.array([v for v in dt if np.isfinite(v) and (a.clip <= 0 or abs(v) <= a.clip)])
            tot.append(float(np.sqrt(np.mean(d ** 2))))
            print(f"{tag:14s} ours - source tap delays (longer / shorter tap, left / right, every click but the very first): mean {d.mean():+6.2f} ms  rms {tot[-1]:6.2f} ms over {len(d)} taps")
            continue
        ao, as_ = activities(meta, ours), activities(meta, src)
        d = np.concatenate([ao[0] - as_[0], ao[1] - as_[1], ((ao[2] - as_[2] + 0.5) % 1.0 - 0.5) / meta["rate"]]) * 1000.0
        d = d[np.isfinite(d)]
        if a.clip > 0:
            d = d[np.abs(d) <= a.clip]
        if a.detail:
            print("   " + " ".join(f"{v:+6.1f}" for v in d))
        tot.append(float(np.sqrt(np.mean(d ** 2))))
        print(f"{tag:14s} ours - source: mean {d.mean():+7.1f} ms  median {np.median(d):+7.1f} ms  rms {tot[-1]:6.1f} ms over {len(d)} values")
    print(f"sum of rms {sum(tot):.1f} ms")
    return 0


def phase(a):
    with open(os.path.join(a.outdir, a.tag + ".json")) as f:
        meta = json.load(f)
    wet = os.path.join(a.outdir, "ours", a.tag + a.ours + ".wav") if a.ours is not None else os.path.join(a.outdir, "ref", a.tag + ".wav")
    tab, q = phase_table(meta, wet, os.path.join(a.outdir, "ref", a.tag + "-in.wav"), a.win or meta.get("win", 0.045), a.max_ms or meta.get("max_ms", 44.0))
    print(f"model fit: delay1 tap {q[0]:.2f} ms, delay2 tap {q[1]:.2f} ms, extent {q[2]:.2f} ms")
    rate = meta["rate"]
    if a.series:
        for t, (ph, err, row) in sorted(tab.items()):
            print(f"t {t:7.3f}  ph {ph:.4f} (err {err:.3f})  L long/short {row[0][0]:6.2f} {row[0][1]:6.2f}  R {row[1][0]:6.2f} {row[1][1]:6.2f}")
    _, pairs = clicks(meta)
    print(f"rate {rate} feedback {meta['feedback']} level {meta['level']} depth {meta['depth']}")
    print("gap s   phase1  phase2  advance  A = advance/rate s   A - gap s")
    prev_end = None
    for t1, t2 in pairs:
        p1, p2 = tab[round(t1, 4)][0], tab[round(t2, 4)][0]
        adv = (p2 - p1) % 1.0
        act = adv / rate
        line = f"{t2 - t1:5.2f}  {p1:7.4f} {p2:7.4f} {adv:7.4f}  {act:8.4f}  {act - (t2 - t1):+8.4f}"
        if prev_end is not None:
            line += f"   carried from the previous pair: {((p1 - prev_end) % 1.0) / rate:.4f} s"
        print(line)
        prev_end = p2
    prev = None
    for t in meta["single_times"]:
        ph = tab[round(t, 4)][0]
        extra = "" if prev is None else f"  activity since the previous single click {((ph - prev) % 1.0) / rate:7.4f} s"
        print(f"single click at {t:.3f} s: phase {ph:.4f}{extra}")
        prev = ph
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    m = sub.add_parser("make")
    m.add_argument("outdir")
    m.add_argument("--template", required=True)
    m.add_argument("--slot", type=int, default=1)
    m.add_argument("--rate", type=float, default=0.8)
    m.add_argument("--feedback", type=float, default=13.4)
    m.add_argument("--level", type=float, default=0.15)
    m.add_argument("--depth", type=float, default=6.0)
    m.add_argument("--delay", type=float, default=18.0)
    m.add_argument("--delay2", type=float, default=1.0)
    m.add_argument("--gaps", default=GAPS)
    m.add_argument("--first", type=float, default=1.0)
    m.add_argument("--spacing", type=float, default=5.0)
    m.add_argument("--first-times", default="")
    m.add_argument("--tag", default="act")
    m.add_argument("--extra-set", action="append", default=[], help="further chorus parameter of the probe, kParamName=value (for example kParamWet=100, kParamFilt=2318)")
    m.add_argument("--bare", action="store_true", help="keep the chorus settings of the template (the rate, feedback, depth and delay options then only describe the click analysis)")
    m.add_argument("--no-fit",action="store_true", help="analysis uses the engine tap model as it is (delay1, delay2, extent from the settings) instead of fitting it to the capture")
    m.add_argument("--win", type=float, default=0.045, help="analysis window after a click, seconds (at most the smallest gap)")
    m.add_argument("--max-ms", type=float, default=44.0, help="longest tap delay searched, ms")
    p = sub.add_parser("phase")
    p.add_argument("outdir")
    p.add_argument("--tag", default="act")
    p.add_argument("--win", type=float, default=0.0)
    p.add_argument("--max-ms", type=float, default=0.0)
    p.add_argument("--series", action="store_true")
    p.add_argument("--ours", nargs="?", const="", default=None, help="read OUTDIR/ours/TAG[SUFFIX].wav (the engine replay of replay) instead of the source capture")
    pr = sub.add_parser("probes")
    pr.add_argument("outdir")
    pr.add_argument("--base", required=True, help="tag of the capture with the primer click alone")
    pr.add_argument("--tags", required=True, help="tags of the captures with primer + probe click")
    pr.add_argument("--ours", nargs="?", const="", default=None, help="use the engine replays OUTDIR/ours/TAG[SUFFIX].wav")
    sc = sub.add_parser("score")
    sc.add_argument("outdir")
    sc.add_argument("--tags", required=True, help="comma separated capture tags")
    sc.add_argument("--suffix", default="")
    sc.add_argument("--taps", action="store_true", help="score the tap delays themselves (ours - source, ms, rms over all clicks but the very first) instead of the sweep activity")
    sc.add_argument("--clip", type=float, default=0.0, help="leave out the values (taps; with the activity score the pair activities) whose difference is larger than this many ms (a tap the deconvolution lost at the window edge or where the two taps merge)")
    sc.add_argument("--detail", action="store_true", help="print every ours - source value (ms): the pair activities, then the carried activities")
    r = sub.add_parser("replay")
    r.add_argument("outdir")
    r.add_argument("--tag", default="act")
    r.add_argument("--suffix", default="", help="name of the replay output (TAG + SUFFIX)")
    r.add_argument("--set", action="append", default=[], help="module.key=value override passed to synthyboy_fx_replay")
    r.add_argument("--slot", type=int, default=2)
    a = ap.parse_args()
    try:
        if a.cmd == "make":
            make(a)
            return 0
        if a.cmd == "probes":
            return probes(a)
        if a.cmd == "score":
            return score(a)
        if a.cmd == "replay":
            return replay(a)
        return phase(a)
    except (OSError, RuntimeError, ValueError, KeyError) as e:
        print(e, file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
