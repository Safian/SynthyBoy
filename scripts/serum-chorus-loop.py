#!/usr/bin/env python3
# SynthyBoy - the feedback loop of a chorus: impulse response of the isolated stage on white noise (Wiener deconvolution of the wet capture by the dry one), source against ours.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage:
  scripts/serum-chorus-loop.py make OUTDIR --template TPL.SerumPreset --tag TAG [--slot 1] [--rate 0.078] [--feedback 34.9] [--depth 0] [--delay 18] [--delay2 1] [--set kParamName=value ...] [--seconds 6] [--bare] [--keep-mod] [--vel 100] [--note-len S]
  scripts/serum-chorus-loop.py ir OUTDIR --tag TAG [--ours [SUFFIX]] [--start 1.0] [--win 0.5] [--channel 0] [--thresh -40] [--peaks 24] [--reg 1e-3]
  scripts/serum-chorus-loop.py loop OUTDIR --tag TAG --tap T_MS [--ours [SUFFIX]] [--loops 3] [--half 2.5]
  scripts/serum-chorus-loop.py taps OUTDIR --tag TAG [--ours [SUFFIX]] [--count 4] [--start 1.0] [--win 1.0]
  scripts/serum-chorus-loop.py --help

make: isolates the chorus slot of the template with a white noise probe (needs SERUM_ROOT, SERUM_REFERENCE_RUNNER), writes OUTDIR/TAG.SerumPreset (chorus on) and TAG-in.SerumPreset (chorus off) and
captures both to OUTDIR/ref (one sustained note of --seconds). `scripts/serum-chorus-act.py replay OUTDIR --tag TAG` then replays the dry capture through the imported stage into ours/TAG.wav.
ir: the window of WIN seconds from START of the wet capture is deconvolved with the dry one (Wiener, regularised by REG of the peak of the dry power spectrum); the peaks of the impulse response
above THRESH dB (relative to the strongest) are printed as time in ms and level in dB, the source first and, with --ours, the engine in the next column. With a static sweep (depth 0) the first
peaks are the taps, the later ones the recirculated echoes: their times give the loop delay, their level ratio the loop gain. taps: the COUNT strongest peaks of the impulse response with a sub-sample position (centroid of the squared response within +-0.5 ms), source against ours (ours - source in ms): the delay of the taps and of the echoes.
loop: the spectrum of the echo window around (k + 1) * TAP over the one around k * TAP per third-octave band, k = 1 .. LOOPS (dB): the loop gain of the stage with its filter.
Exit 0; 1 on a missing file or failed capture."""
import argparse
import os
import subprocess
import sys

import numpy as np
from scipy.io import wavfile

HERE = os.path.dirname(os.path.abspath(__file__))


def probe(*args):
    r = subprocess.run([sys.executable, os.path.join(HERE, "serum-fx-probe.py"), *args], capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError(r.stdout + r.stderr)


def make(a):
    os.makedirs(os.path.join(a.outdir, "ref"), exist_ok=True)
    common = ["--template", a.template, "--rack", "FXRack0", "--only-slot", str(a.slot), "--noise", "--sustain", "--osc-volume", "0.0"]
    if not a.bare:
        common += ["--set", f"kParamRate={a.rate}", "--set", f"kParamFeedback={a.feedback}", "--set", f"kParamDepth={a.depth}", "--set", f"kParamDelay={a.delay}", "--set", f"kParamDelay2={a.delay2}"]
    if a.keep_mod:
        common += ["--keep-fx-mod"]
    for kv in a.set:
        common += ["--set", kv]
    for suffix, extra in (("", []), ("-in", ["--set", "kParamEnable=0"])):
        path = os.path.join(a.outdir, a.tag + suffix + ".SerumPreset")
        probe("make-clean", *common, *extra, "--out", path)
        probe("capture", "--out", os.path.join(a.outdir, "ref"), "--notes", f"60:{a.vel}:0.2:{(a.note_len if a.note_len > 0 else a.seconds - 0.6):.2f}", "--duration", f"{a.seconds:.2f}", "--force", path)
    print(f"captured {a.tag}: noise, {a.seconds:.1f} s")


def load(path):
    rate, x = wavfile.read(path)
    x = x.astype(np.float64)
    return rate, (np.stack([x, x], axis=1) if x.ndim == 1 else x)


def impulse(dry, wet, rate, start, win, ch, reg):
    s, n = int(start * rate), int(win * rate)
    d, w = dry[s:s + n, ch], wet[s:s + n, ch]
    m = 1 << int(np.ceil(np.log2(2 * n)))
    D, W = np.fft.rfft(d, m), np.fft.rfft(w, m)
    return np.fft.irfft(W * np.conj(D) / (np.abs(D) ** 2 + reg * np.max(np.abs(D) ** 2)), m)[:n]


def peaks(h, rate, thresh, count, smooth_ms=0.6, sep_ms=1.2):
    """Peaks of the smoothed magnitude (the band limit of the stage rings around every echo): time, level relative to the strongest, sign of the largest sample."""
    w = max(int(smooth_ms * 1e-3 * rate), 1)
    a = np.convolve(np.abs(h), np.ones(w) / w, mode="same")
    ref = a.max()
    sep = int(sep_ms * 1e-3 * rate)
    out = []
    for k in range(1, len(a) - 1):
        if a[k] > ref * 10 ** (thresh / 20) and a[k] >= a[k - 1] and a[k] > a[k + 1] and a[k] == a[max(0, k - sep):k + sep + 1].max():
            j = k - w // 2 + int(np.argmax(np.abs(h[max(0, k - w // 2):k + w // 2 + 1])))
            out.append((j * 1000.0 / rate, 20 * np.log10(a[k] / ref), np.sign(h[j])))
    return out[:count]


def centroids(h, rate, count, half_ms=0.5, sep_ms=1.0):
    """The strongest peaks of the impulse response with a sub-sample position: centroid of h squared within +-half_ms around each, time in ms and level in dB relative to the strongest."""
    e = h * h
    w = max(int(0.3e-3 * rate), 1)
    s = np.convolve(e, np.ones(w) / w, mode="same")
    order = np.argsort(s)[::-1]
    picked = []
    for k in order:
        if all(abs(k - j) > sep_ms * 1e-3 * rate for j in picked):
            picked.append(int(k))
        if len(picked) >= count:
            break
    out = []
    hw = int(half_ms * 1e-3 * rate)
    for k in sorted(picked):
        seg = e[max(0, k - hw):k + hw + 1]
        idx = np.arange(max(0, k - hw), max(0, k - hw) + len(seg))
        out.append((float(np.sum(idx * seg) / np.sum(seg)) * 1000.0 / rate, 10 * np.log10(np.sum(seg) / np.sum(e[picked[0] - hw:picked[0] + hw + 1]))))
    return out


def taps(a):
    rate, dry = load(os.path.join(a.outdir, "ref", a.tag + "-in.wav"))
    src = load(os.path.join(a.outdir, "ref", a.tag + ".wav"))[1]
    ours = load(os.path.join(a.outdir, "ours", a.tag + (a.ours or "") + ".wav"))[1] if a.ours is not None else None
    ps = centroids(impulse(dry, src, rate, a.start, a.win, a.channel, a.reg), rate, a.count)
    po = centroids(impulse(dry, ours, rate, a.start, a.win, a.channel, a.reg), rate, a.count) if ours is not None else []
    print(f"{a.tag}: peak centroid ms (source | ours | ours - source)")
    for i in range(max(len(ps), len(po))):
        s = f"{ps[i][0]:9.3f}" if i < len(ps) else " " * 9
        o = f" | {po[i][0]:9.3f} | {po[i][0] - ps[i][0]:+7.3f}" if i < len(po) and i < len(ps) else ""
        print("  " + s + o)


def ir(a):
    rate, dry = load(os.path.join(a.outdir, "ref", a.tag + "-in.wav"))
    src = load(os.path.join(a.outdir, "ref", a.tag + ".wav"))[1]
    ours = load(os.path.join(a.outdir, "ours", a.tag + (a.ours or "") + ".wav"))[1] if a.ours is not None else None
    ps = peaks(impulse(dry, src, rate, a.start, a.win, a.channel, a.reg), rate, a.thresh, a.peaks)
    po = peaks(impulse(dry, ours, rate, a.start, a.win, a.channel, a.reg), rate, a.thresh, a.peaks) if ours is not None else []
    print(f"{a.tag} channel {'LR'[a.channel]}: peak time ms / level dB / sign (source" + (" | ours)" if ours is not None else ")"))
    for i in range(max(len(ps), len(po))):
        s = f"{ps[i][0]:8.2f} {ps[i][1]:7.2f} {'+' if ps[i][2] > 0 else '-'}" if i < len(ps) else " " * 18
        o = f"   | {po[i][0]:8.2f} {po[i][1]:7.2f} {'+' if po[i][2] > 0 else '-'}" if i < len(po) else ""
        print("  " + s + o)


def band_ratio(h, rate, centre_ms, next_ms, half_ms, edges):
    """Spectrum of the window around next_ms over the window around centre_ms of the impulse response, per band (dB)."""
    n = int(2 * half_ms * 1e-3 * rate)
    out = []
    spec = []
    for c in (centre_ms, next_ms):
        s = int((c - half_ms) * 1e-3 * rate)
        seg = h[s:s + n] * np.hanning(n)
        spec.append(np.abs(np.fft.rfft(seg, 1 << 15)) ** 2)
    f = np.fft.rfftfreq(1 << 15, 1.0 / rate)
    for lo, hi in zip(edges[:-1], edges[1:]):
        m = (f >= lo) & (f < hi)
        out.append(10 * np.log10(spec[1][m].sum() / max(spec[0][m].sum(), 1e-30)))
    return out


def loop(a):
    rate, dry = load(os.path.join(a.outdir, "ref", a.tag + "-in.wav"))
    src = load(os.path.join(a.outdir, "ref", a.tag + ".wav"))[1]
    ours = load(os.path.join(a.outdir, "ours", a.tag + (a.ours or "") + ".wav"))[1] if a.ours is not None else None
    edges = [a.lo * 2 ** (i / 3.0) for i in range(0, 25)]
    rows = {}
    for name, wet in (("source", src), ("ours", ours)):
        if wet is None:
            continue
        h = impulse(dry, wet, rate, a.start, a.win, a.channel, a.reg)
        rows[name] = [band_ratio(h, rate, a.tap * k, a.tap * (k + 1), a.half, edges) for k in range(1, a.loops + 1)]
        full = [10 * np.log10(np.sum(h[int((a.tap * (k + 1) - a.half) * 1e-3 * rate):int((a.tap * (k + 1) + a.half) * 1e-3 * rate)] ** 2) / np.sum(h[int((a.tap * k - a.half) * 1e-3 * rate):int((a.tap * k + a.half) * 1e-3 * rate)] ** 2)) for k in range(1, a.loops + 1)]
        rows[name + "-all"] = full
    print(f"{a.tag} echo k+1 over echo k of the tap at {a.tap} ms (band centre Hz: dB per loop, source" + (" | ours)" if ours is not None else ")"))
    for b in range(len(edges) - 1):
        cells = []
        for name in ("source", "ours"):
            if name in rows:
                cells.append(" ".join(f"{rows[name][k][b]:7.2f}" for k in range(a.loops)))
        print(f"  {np.sqrt(edges[b] * edges[b + 1]):7.0f}  " + "  |  ".join(cells))
    print("  broadband " + "  |  ".join(" ".join(f"{v:7.2f}" for v in rows[n + "-all"]) for n in ("source", "ours") if n in rows))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    m = sub.add_parser("make")
    m.add_argument("outdir")
    m.add_argument("--template", required=True)
    m.add_argument("--tag", required=True)
    m.add_argument("--slot", type=int, default=1)
    m.add_argument("--rate", type=float, default=0.078125)
    m.add_argument("--feedback", type=float, default=34.9)
    m.add_argument("--depth", type=float, default=0.0)
    m.add_argument("--delay", type=float, default=18.0)
    m.add_argument("--delay2", type=float, default=1.0)
    m.add_argument("--set", action="append", default=[], help="further chorus parameter, kParamName=value")
    m.add_argument("--seconds", type=float, default=6.0)
    m.add_argument("--bare", action="store_true", help="leave rate, feedback, depth and delays of the template as they are (only --set values are applied)")
    m.add_argument("--keep-mod", action="store_true", help="keep the routes of the template (make-clean --keep-fx-mod): a Wet route through a macro stays")
    m.add_argument("--vel", type=int, default=100, help="velocity of the note")
    m.add_argument("--note-len", type=float, default=0.0, help="length of the note in seconds (default: to the end of the capture)")
    i = sub.add_parser("ir")
    i.add_argument("outdir")
    i.add_argument("--tag", required=True)
    i.add_argument("--ours", nargs="?", const="", default=None)
    i.add_argument("--start", type=float, default=1.0)
    i.add_argument("--win", type=float, default=0.5)
    i.add_argument("--channel", type=int, default=0)
    i.add_argument("--thresh", type=float, default=-40.0)
    i.add_argument("--peaks", type=int, default=24)
    i.add_argument("--reg", type=float, default=1e-3)
    tp = sub.add_parser("taps")
    tp.add_argument("outdir")
    tp.add_argument("--tag", required=True)
    tp.add_argument("--ours", nargs="?", const="", default=None)
    tp.add_argument("--count", type=int, default=4, help="number of strongest peaks")
    tp.add_argument("--start", type=float, default=1.0)
    tp.add_argument("--win", type=float, default=1.0)
    tp.add_argument("--channel", type=int, default=0)
    tp.add_argument("--reg", type=float, default=1e-3)
    lp = sub.add_parser("loop")
    lp.add_argument("outdir")
    lp.add_argument("--tag", required=True)
    lp.add_argument("--ours", nargs="?", const="", default=None)
    lp.add_argument("--tap", type=float, required=True, help="loop time in ms (the delay of the tap whose echoes are compared)")
    lp.add_argument("--loops", type=int, default=3)
    lp.add_argument("--half", type=float, default=2.5, help="half width of the echo window, ms")
    lp.add_argument("--start", type=float, default=1.0)
    lp.add_argument("--win", type=float, default=0.5)
    lp.add_argument("--channel", type=int, default=0)
    lp.add_argument("--reg", type=float, default=1e-3)
    lp.add_argument("--lo", type=float, default=40.0, help="lowest band edge, Hz (24 third-octave bands)")
    a = ap.parse_args()
    try:
        {"make": make, "ir": ir, "loop": loop, "taps": taps}[a.cmd](a)
    except (OSError, ValueError, RuntimeError) as e:
        print(e, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
