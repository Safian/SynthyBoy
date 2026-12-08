#!/usr/bin/env python3
# SynthyBoy - candidate models of the source single-band compressor (detector, gain domain, time constants) fitted to held-note captures.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-comp-model.py IN.wav CASE [CASE ...] [--model NAME] [--fit] [--free a,b,..] [--set name=value ...] [--show N]

IN is the input of the stage (stage inactive) and CASE (or @FILE with one CASE per line) is REF.wav:ATTACK_MS:RELEASE_MS[:GROUP[:INPUT.wav]], the source capture of the same note with those settings (GROUP is an integer: the case
uses thr<GROUP> and slope<GROUP> when they are set, else thr and slope). The model gain is computed per sample from the left / right input and compared per window (100 ms) with
the source gain; prints per case the settled gain (1.0 .. 1.8 s) of the source and of the model and the rms difference of the settled windows. --fit adjusts the --free parameters
(Nelder-Mead) to minimise the squared difference of the settled windows over all cases. Models: db (instantaneous or held peak, smoothing in dB), lin (the same, smoothing of the
linear gain), pow (smoothed power, smoothing in dB). Parameters: thr, slope, pk_ms (peak hold decay, 0 = instantaneous), rc, re (release time constant rc * release_ms ^ re),
ta_c, ta_e (attack time constant ta_c * attack_ms ^ ta_e), pw_ms. --show N prints the 100 ms curve of case number N. Exit 0 / 1."""
import argparse
import ctypes
import math
import os
import subprocess
import sys
import tempfile

import numpy as np
from scipy.io import wavfile
from scipy.optimize import minimize, minimize_scalar

RATE = 48000
WIN = 4800


def load(path):
    _, x = wavfile.read(path)
    return x.astype(np.float64) / (np.iinfo(x.dtype).max if x.dtype.kind == "i" else 1.0)


def model_gain(x, attack_ms, release_ms, group, par, name):
    """Per sample gain in dB of the model on x (n x 2)."""
    thr = par.get(f"thr{group}", par["thr"])
    slope = par.get(f"slope{group}", par["slope"])
    ta = par["ta_c"] * attack_ms ** par["ta_e"] * 0.001 * RATE
    tr = par["rc"] * release_ms ** par["re"] * 0.001 * RATE
    ca = 1.0 - math.exp(-1.0 / max(ta, 1e-3))
    cr = 1.0 - math.exp(-1.0 / max(tr, 1e-3))
    pkd = math.exp(-1.0 / max(par["pk_ms"] * 0.001 * RATE, 1e-3)) if par["pk_ms"] > 0 else 0.0
    cp = 1.0 - math.exp(-1.0 / max(par["pw_ms"] * 0.001 * RATE, 1e-3))
    inst = np.ascontiguousarray(np.maximum(np.abs(x[:, 0]), np.abs(x[:, 1])))
    pw2 = np.ascontiguousarray(0.5 * (x[:, 0] ** 2 + x[:, 1] ** 2))
    out = np.zeros(len(inst))
    dp = ctypes.POINTER(ctypes.c_double)
    library().comp_model(inst.ctypes.data_as(dp), pw2.ctypes.data_as(dp), len(inst), {"db": 0, "lin": 1, "pow": 2}[name], thr, slope, pkd, cp, ca, cr, out.ctypes.data_as(dp))
    return out


def library():
    """The inner loop (scripts/serum-comp-model.c), compiled once next to the script's cache directory."""
    global _lib
    if _lib is None:
        src = os.path.join(os.path.dirname(os.path.abspath(__file__)), "serum-comp-model.c")
        so = os.path.join(tempfile.gettempdir(), f"serum-comp-model-{os.getuid()}.dylib")
        if not os.path.exists(so) or os.path.getmtime(so) < os.path.getmtime(src):
            subprocess.run(["cc", "-O2", "-shared", "-fPIC", "-o", so, src, "-lm"], check=True)
        _lib = ctypes.CDLL(so)
        _lib.comp_model.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_int, ctypes.c_int] + [ctypes.c_double] * 6 + [ctypes.c_void_p]
        _lib.comp_model.restype = None
    return _lib


_lib = None


def main():
    ap = argparse.ArgumentParser(description="candidate models of the source single band compressor", fromfile_prefix_chars="@")
    ap.add_argument("inp")
    ap.add_argument("cases", nargs="+")
    ap.add_argument("--model", default="db")
    ap.add_argument("--fit", action="store_true")
    ap.add_argument("--set", action="append", default=[])
    ap.add_argument("--free", default="thr,slope,rc")
    ap.add_argument("--show", type=int, default=None)
    a = ap.parse_args()
    par = {"thr": -20.0, "slope": 1.1, "pk_ms": 0.0, "rc": 1.84, "re": 1.0, "ta_c": 1.18, "ta_e": 0.84, "pw_ms": 5.0}
    for s in a.set:
        k, v = s.split("=")
        par[k] = float(v)
    try:
        x = load(a.inp)
        cases = []
        for c in a.cases:
            f = c.split(":")
            cases.append((f[0], float(f[1]), float(f[2]), int(f[3]) if len(f) > 3 else 0, load(f[0]), load(f[4]) if len(f) > 4 else x))
    except (OSError, ValueError, IndexError) as e:
        print(e, file=sys.stderr)
        return 1
    # the measure of scripts/serum-gr-onset.py: the level of the mono mix in 4 ms windows, output minus input; the windows from the onset of the note to 1.8 s are compared
    w4 = 192
    nwin = len(x) // w4

    def wlev(y):
        m = 0.5 * (y[:nwin * w4, 0] + y[:nwin * w4, 1])
        return 10 * np.log10(np.mean(m.reshape(nwin, w4) ** 2, axis=1) + 1e-24)

    xin = wlev(x)
    onset = int(np.argmax(xin > -60.0))
    sel = list(range(onset, int(1.8 * RATE / w4)))
    refc = [wlev(c[4]) - wlev(c[5]) for c in cases]
    mono_in = [0.5 * (c[5][:nwin * w4, 0] + c[5][:nwin * w4, 1]) for c in cases]
    free = a.free.split(",")

    def applied(i, p):
        g = model_gain(cases[i][5], cases[i][1], cases[i][2], cases[i][3], p, a.model)[:nwin * w4]
        y = mono_in[i] * 10 ** (g / 20.0)
        return 10 * np.log10(np.mean(y.reshape(nwin, w4) ** 2, axis=1) + 1e-24) - wlev(cases[i][5])

    def run(vec):
        p = dict(par)
        p.update(zip(free, vec))
        tot = 0.0
        res = []
        for i in range(len(cases)):
            gw = applied(i, p)
            d = (gw - refc[i])[sel]
            tot += float(np.sum(d ** 2))
            res.append((gw, d))
        return tot, res

    # a thr<GROUP> in --free is solved per group (a bounded scalar fit of the cases of the group) inside every step of the outer fit of the other parameters
    solved = [k for k in free if k.startswith("thr")]
    outer = [k for k in free if not k.startswith("thr")]

    def group_cases(key):
        return [i for i, c in enumerate(cases) if f"thr{c[3]}" == key]

    def cost_group(key, thr, p):
        p = dict(p)
        p[key] = thr
        tot = 0.0
        for i in group_cases(key):
            tot += float(np.sum((applied(i, p) - refc[i])[sel] ** 2))
        return tot

    def solve_groups(p):
        for key in solved:
            if group_cases(key):
                p[key] = float(minimize_scalar(lambda t: cost_group(key, t, p), bounds=(-140.0, 10.0), method="bounded", options={"xatol": 0.01}).x)

    def outer_cost(vec):
        p = dict(par)
        p.update(zip(outer, vec))
        solve_groups(p)
        return run([p[k] for k in free])[0]

    start = [par.get(k, par["thr"] if k.startswith("thr") else par["slope"]) for k in free]
    if a.fit:
        if outer:
            r = minimize(outer_cost, [par[k] for k in outer], method="Nelder-Mead", options={"xatol": 1e-3, "fatol": 1e-3, "maxiter": 300})
            par.update(zip(outer, (float(v) for v in r.x)))
        solve_groups(par)
        start = [par[k] for k in free]
        print("fit", " ".join(f"{k}={par[k]:.4f}" for k in free), f"cost {run(start)[0]:.3f}")
    _, res = run(start)
    for i, (c, rc) in enumerate(zip(cases, refc)):
        gw, d = res[i]
        s0, s1 = int(1.0 * RATE / w4), int(1.8 * RATE / w4)
        print(f"{i:2d} {c[0].split('/')[-1][:-4]:14s} a {c[1]:7g} r {c[2]:7g} g {c[3]}  src {np.mean(rc[s0:s1]):7.2f}  model {np.mean(gw[s0:s1]):7.2f}  rms {math.sqrt(np.mean(d ** 2)):5.2f} dB")
    if a.show is not None:
        for k in range(onset - 2, int(1.0 * RATE / w4)):
            print(f"{k * w4 * 1000.0 / RATE:7.1f} ms  in {xin[k]:7.2f}  src {refc[a.show][k]:7.2f}  model {res[a.show][0][k]:7.2f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
