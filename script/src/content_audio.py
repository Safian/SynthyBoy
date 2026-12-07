# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

"""Audio encoding and DSP helpers shared by the factory sound generators."""

import struct

import numpy as np

SR = 44100


def wav_bytes(data, rate=SR, smpl=None, bits=16):
    """16 (or 24) bit PCM WAV. `data`: float array (frames,) or (frames, channels) in -1 .. 1. `smpl`: (root note, loop start, loop end) in frames, or None."""
    a = np.asarray(data, dtype=np.float64)
    if a.ndim == 1:
        a = a[:, None]
    ch = a.shape[1]
    if bits == 24:
        q = np.clip(np.rint(a * 8388607.0), -8388608, 8388607).astype("<i4")
        payload = q.astype("<u4").view(np.uint8).reshape(-1, 4)[:, :3].tobytes()
    else:
        payload = np.clip(np.rint(a * 32767.0), -32768, 32767).astype("<i2").tobytes()
    fmt = struct.pack("<HHIIHH", 1, ch, rate, rate * ch * (bits // 8), ch * (bits // 8), bits)
    chunks = b"fmt " + struct.pack("<I", len(fmt)) + fmt + b"data" + struct.pack("<I", len(payload)) + payload
    if len(payload) % 2:
        chunks += b"\0"
    if smpl is not None:
        root, ls, le = smpl
        loops = 1 if ls >= 0 else 0
        body = struct.pack("<IIIIIIIII", 0, 0, int(1e9 / rate), root, 0, 0, 0, loops, 0)
        if loops:
            body += struct.pack("<IIIIII", 0, 0, ls, le, 0, 0)
        chunks += b"smpl" + struct.pack("<I", len(body)) + body
    return b"RIFF" + struct.pack("<I", 4 + len(chunks)) + b"WAVE" + chunks


def smooth_step(x):
    x = np.clip(x, 0.0, 1.0)
    return x * x * (3 - 2 * x)


def formant_gain(f, formants):
    """Magnitude of a bank of 2nd order resonances (centre Hz, bandwidth Hz, gain dB) at the frequencies f: the shape of a vowel."""
    g = np.zeros_like(f)
    for fc, bw, gdb in formants:
        q = fc / bw
        g = g + (10 ** (gdb / 20.0)) / np.sqrt((1 - (f / fc) ** 2) ** 2 + (f / (q * fc)) ** 2)
    return g


VOWELS = {   # F1, F2, F3 of a male voice (Hz), bandwidths 80 / 90 / 120, the usual textbook values
    "a": (730, 1090, 2440), "e": (530, 1840, 2480), "i": (270, 2290, 3010), "o": (570, 840, 2410), "u": (300, 870, 2240),
}


def vowel_formants(v, shift=1.0):
    f1, f2, f3 = VOWELS[v]
    return [(f1 * shift, 80, 0.0), (f2 * shift, 90, -6.0), (f3 * shift, 120, -12.0), (3400 * shift, 200, -22.0)]


def vowel_mix(a, b, t):
    """Formants between two vowels (t 0 .. 1), a list for formant_gain."""
    fa, fb = vowel_formants(a), vowel_formants(b)
    return [(x[0] * (1 - t) + y[0] * t, x[1] * (1 - t) + y[1] * t, x[2] * (1 - t) + y[2] * t) for x, y in zip(fa, fb)]
