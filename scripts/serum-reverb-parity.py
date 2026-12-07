#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Quantitative audit of wamwam 2 reverb (gain, T60, spectral shape, stereo width)
from existing black-box captures in .hw-local/preset-ab/wamwam-2In4Ii/chain-probe/.
"""

import argparse
import array
import cmath
import math
import struct
from pathlib import Path



def load_wav(path: Path):
    data = path.read_bytes()
    pos = 12
    fmt_tag, ch, sr, bps = 1, 2, 48000, 32
    samples = None
    while pos < len(data):
        cid = data[pos : pos + 4]
        csz = struct.unpack_from("<I", data, pos + 4)[0]
        if cid == b"fmt ":
            fmt_tag, ch, sr, _, _, bps = struct.unpack_from("<HHIIHH", data, pos + 8)
        elif cid == b"data":
            raw = data[pos + 8 : pos + 8 + csz]
            if fmt_tag == 3 and bps == 32:
                a = array.array("f")
                a.frombytes(raw)
                samples = a
            elif fmt_tag == 1 and bps == 16:
                a = array.array("h")
                a.frombytes(raw)
                samples = [x / 32768.0 for x in a]
            else:
                raise ValueError(f"Unsupported WAV format: tag={fmt_tag}, bps={bps}")
        pos += 8 + csz + (csz & 1)
    return samples, ch, sr


def rms(x):
    return math.sqrt(sum(v * v for v in x) / len(x))


def db(x):
    return 20.0 * math.log10(max(x, 1e-15))


def stereo_stats(x):
    l = x[0::2]
    r = x[1::2]
    n = len(l)
    mid = [(l[i] + r[i]) * 0.70710678 for i in range(n)]
    side = [(l[i] - r[i]) * 0.70710678 for i in range(n)]
    rm = rms(mid)
    rs = rms(side)
    corr = sum(l[i] * r[i] for i in range(n)) / (
        math.sqrt(sum(v * v for v in l) * sum(v * v for v in r)) + 1e-15
    )
    return db(rs / rm), corr


def fft(x):
    n = len(x)
    if n <= 1:
        return x
    even = fft(x[0::2])
    odd = fft(x[1::2])
    t = [cmath.exp(-2j * math.pi * k / n) * odd[k] for k in range(n // 2)]
    return [even[k] + t[k] for k in range(n // 2)] + [even[k] - t[k] for k in range(n // 2)]


def psd_mono(x, nfft=2048, hop=8192):
    m = [0.5 * (x[2 * i] + x[2 * i + 1]) for i in range(len(x) // 2)]
    win = [0.5 * (1.0 - math.cos(2.0 * math.pi * i / (nfft - 1))) for i in range(nfft)]
    acc = [0.0] * (nfft // 2 + 1)
    cnt = 0
    for s in range(0, len(m) - nfft, hop):
        seg = [m[s + i] * win[i] for i in range(nfft)]
        X = fft(seg)
        for k in range(nfft // 2 + 1):
            acc[k] += X[k].real ** 2 + X[k].imag ** 2
        cnt += 1
    return [v / cnt for v in acc]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture_dir", type=Path, help="directory containing the stereo chain-probe WAVs")
    capture_dir = parser.parse_args().capture_dir
    br, ch, sr = load_wav(capture_dir / "base-raw-3.wav")
    mr, _, _ = load_wav(capture_dir / "model-raw-3.wav")
    bw, _, _ = load_wav(capture_dir / "base-wet-3.wav")
    mw, _, _ = load_wav(capture_dir / "model-wet-3.wav")
    bs, _, _ = load_wav(capture_dir / "base-solo-3.wav")
    ms, _, _ = load_wav(capture_dir / "model-solo-3.wav")
    bp3, _, _ = load_wav(capture_dir / "base-prefix-3.wav")
    bp4, _, _ = load_wav(capture_dir / "base-prefix-4.wav")
    mp3, _, _ = load_wav(capture_dir / "model-prefix-3.wav")
    mp4, _, _ = load_wav(capture_dir / "model-prefix-4.wav")

    print("=== Broadband RMS & Gain ===")
    print(f"raw-3    : base={rms(br):.6f}  model={rms(mr):.6f}  M/B={db(rms(mr)/rms(br)):+.2f} dB")
    print(f"wet-3    : base={rms(bw):.6f}  model={rms(mw):.6f}  M/B={db(rms(mw)/rms(bw)):+.2f} dB")
    print(f"wet/raw  : base={db(rms(bw)/rms(br)):+.2f} dB  model={db(rms(mw)/rms(mr)):+.2f} dB")
    print(f"solo/raw : base={db(rms(bs)/rms(br)):+.2f} dB  model={db(rms(ms)/rms(mr)):+.2f} dB")
    print(f"pfx4/pfx3: base={db(rms(bp4)/rms(bp3)):+.2f} dB  model={db(rms(mp4)/rms(mp3)):+.2f} dB")

    print("\n=== Tail Decay (16-17s -> 17-18s, note-off at 16s) ===")
    for name, sig in [("base-wet-3", bw), ("model-wet-3", mw)]:
        r16 = rms(sig[16 * sr * ch : 17 * sr * ch])
        r17 = rms(sig[17 * sr * ch : 18 * sr * ch])
        slope_db_s = db(r17 / r16)
        t60 = -60.0 / slope_db_s
        print(f"{name:11s}: 16-17s={r16:.6f}  17-18s={r17:.6f}  slope={slope_db_s:+.2f} dB/s  T60={t60:.2f} s")

    print("\n=== Stereo Width (wet-3) ===")
    sm_b, c_b = stereo_stats(bw)
    sm_m, c_m = stereo_stats(mw)
    print(f"base-wet-3 : Side/Mid={sm_b:+.2f} dB  L/R corr={c_b:.4f}")
    print(f"model-wet-3: Side/Mid={sm_m:+.2f} dB  L/R corr={c_m:.4f}")

    print("\n=== Octave-Band Transfer |H(f)| = sqrt(PSD_wet / PSD_raw) ===")
    pb_r = psd_mono(br)
    pm_r = psd_mono(mr)
    pb_w = psd_mono(bw)
    pm_w = psd_mono(mw)
    bands = [
        (50, 100),
        (100, 200),
        (200, 400),
        (400, 800),
        (800, 1600),
        (1600, 3200),
        (3200, 6400),
        (6400, 12800),
        (12800, 20000),
    ]
    print("Band (Hz)     base(W/R)   model(W/R)   diff(M-B)")
    for f0, f1 in bands:
        k0 = max(1, int(f0 * 2048 / sr))
        k1 = min(1024, int(f1 * 2048 / sr))
        hb = 10.0 * math.log10((sum(pb_w[k0:k1]) + 1e-20) / (sum(pb_r[k0:k1]) + 1e-20))
        hm = 10.0 * math.log10((sum(pm_w[k0:k1]) + 1e-20) / (sum(pm_r[k0:k1]) + 1e-20))
        print(f"{f0:5d}-{f1:5d}   {hb:+7.2f} dB   {hm:+7.2f} dB   {hm - hb:+7.2f} dB")


if __name__ == "__main__":
    main()
