#!/usr/bin/env python3
# SynthyBoy - identify the amplitude gate of an imported plain oscillator from reference audio.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Capture constant-table controls, fit their envelope before the measured filter,
or predict an independent saw release from its held carrier. Every result is at
the original event position, without audio alignment or per-note level fitting.
"""

import argparse
import json
import re
import subprocess
from pathlib import Path

import numpy as np
from scipy.io import wavfile
from scipy.optimize import least_squares
from scipy.signal import lfilter, windows

from serum_preset_tool import load_preset, save_preset


def capture(args):
    """Use a dc-0.25 control preset made by serum-init-saw.py controls."""
    args.out.mkdir(parents=True, exist_ok=False)
    prefix, fmt, root = load_preset(args.dc)
    env = root['Env0']['plainParams']
    for label, ms, curve in [('zero', 0, None), ('default', None, None),
                             ('explicit', args.ms, args.curve)]:
        env.pop('kParamRelease', None)
        if ms is not None:
            env['kParamRelease'] = ms * 0.001
        if curve is not None:
            env['kParamCurve3'] = curve
        preset = args.out / (label + '.SerumPreset')
        save_preset(preset, prefix, fmt, root)
        runner = [args.runner, '--plugin', args.plugin, '--preset', preset, '--allow-unchanged',
                  '--notes', f'{args.key}:100:0.1:{0.8 + args.offset / args.rate:.12f}',
                  '--length', str(1.14 + args.ms / 1000), '--preroll', '0',
                  '--out', args.out / (label + '.wav')]
        if args.rate != 48000:
            runner += ['--sr', str(args.rate)]
        subprocess.run(runner, check=True)


def read(path):
    rate, pcm = wavfile.read(path)
    if pcm.ndim != 2 or pcm.shape[1] != 2 or pcm.dtype != np.float32:
        raise ValueError(f'expected float stereo reference audio at {path}')
    meta = json.loads(path.with_suffix('.json').read_text())
    note, = meta['noteScript']
    return rate, round(note['start'] * rate), round((note['start'] + note['hold']) * rate), pcm[:, 0].astype(float)


def fit(args):
    rate, _, off, zero = read(args.zero)
    sr, on, release, target = read(args.target)
    if rate != sr:
        raise ValueError('control sample rates differ')
    tail = zero[off:off + 512] / np.mean(zero[off - 512:off])
    impulse = -np.diff(np.r_[1, tail])
    impulse[:2] = 0  # exact held-control matches at these samples
    impulse /= sum(impulse)
    level = np.mean(target[release - 512:release])
    frames = round(rate * args.ms * 0.001)
    if frames < 1:
        raise ValueError('use a positive initial duration estimate for a finite envelope')
    t = np.arange(-512, round(1.4 * frames) + 256)
    frame = on if args.attack else release
    actual = target[frame:frame + len(t) - 512] / level
    if len(actual) != len(t) - 512:
        raise ValueError('capture ends before the fit window')

    def residual(parameters):
        curve, length, lag = parameters
        fraction = np.clip((t + lag) / length, 0, 1)
        shape = np.expm1(curve * fraction) / np.expm1(curve) if abs(curve) > 1e-8 else fraction
        gain = shape if args.attack else 1 - shape
        return lfilter(impulse, [1.0], gain)[512:] - actual

    result = least_squares(residual, [0 if args.attack else -3.4, frames, 1.0],
                           bounds=([-100, 0.01, -32], [100, 3 * frames + 32, 32]))
    return dict(rate=rate, duration_frames=float(result.x[1]), curve=float(result.x[0]),
                first_elapsed_frames=float(result.x[2]), normalized_rmse=float(np.mean(result.fun**2)**0.5),
                normalized_peak=float(max(abs(result.fun))), step=tail[:12].tolist())


def predict(args):
    """Undo the held-carrier filter in frequency space, gate both subphases, then filter once."""
    rate, _, off, actual = read(args.released)
    sr, _, hold_off, held = read(args.held)
    length = 16384
    center = length // 2
    region = slice(off - center, off + center)
    if rate != sr or off < center or hold_off < off + center or len(actual[region]) != length:
        raise ValueError('need matching captures and a held carrier for the entire prediction window')
    if not np.array_equal(actual[:off], held[:off]):
        raise ValueError('the controls differ before the release')
    header = Path(__file__).resolve().parents[1] / 'core/engine/dsp/classic_sample_read.h'
    table = header.read_text().split('kPlainHalfband[2][5] =', 1)[1].split('};', 1)[0]
    sections = np.array([float(v) for v in re.findall(r'(\d+\.\d+)f', table)]).reshape(2, 5)
    omega = np.linspace(0, np.pi, center + 1)
    z = np.exp(-1j * omega)
    midpoint = np.exp(0.5j * omega)
    branches = [np.prod([(a + z) / (1 + a * z) for a in section], axis=0) for section in sections]
    response = z**2 * (branches[0] + midpoint * branches[1]) / 2
    held_spectrum = np.fft.rfft(held[region] * windows.tukey(length, 0.35)) / response
    carrier = [np.fft.irfft(held_spectrum * phase) for phase in (1, midpoint)]
    t = np.arange(length) - center + 1
    if args.frames == 0:
        gain = t <= 0
    else:
        fraction = np.clip(t / args.frames, 0, 1)
        gain = 1 - (np.expm1(args.curve * fraction) / np.expm1(args.curve) if args.curve else fraction)
    filtered = np.fft.irfft(z**2 * sum(h * np.fft.rfft(x * gain) for h, x in zip(branches, carrier)) / 2)
    n = args.window
    if n < 1 or n > center // 2:
        raise ValueError('prediction window must lie inside the untapered region')
    target = actual[off:off + n]
    post = (held[region] * gain)[center:center + n] - target
    pre = filtered[center:center + n] - target
    return dict(rate=rate, note_off=off, frames=n, output_gate_rmse=float(np.mean(post**2)**0.5),
                input_gate_rmse=float(np.mean(pre**2)**0.5), input_gate_peak=float(max(abs(pre))))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    cap = commands.add_parser('capture', help='render original DC zero, default and explicit release')
    for name in ['runner', 'plugin', 'dc', 'out']:
        cap.add_argument('--' + name, type=Path, required=True)
    cap.add_argument('--rate', type=int, default=48000, help='rates other than 48000 require a runner supporting --sr')
    cap.add_argument('--key', type=int, default=60)
    cap.add_argument('--offset', type=int, default=0, help='extra host frames held past 0.9 seconds')
    cap.add_argument('--ms', type=float, default=15)
    cap.add_argument('--curve', type=float, default=66.6)
    fit_cmd = commands.add_parser('fit', help='identify a DC release or attack from a zero-release DC step')
    fit_cmd.add_argument('zero', type=Path)
    fit_cmd.add_argument('target', type=Path)
    fit_cmd.add_argument('--ms', type=float, required=True, help='initial duration estimate')
    fit_cmd.add_argument('--attack', action='store_true')
    prediction = commands.add_parser('predict', help='test the fitted law on an independent saw WAV pair')
    prediction.add_argument('held', type=Path)
    prediction.add_argument('released', type=Path)
    prediction.add_argument('--frames', type=float, required=True, help='release duration from the independent DC fit')
    prediction.add_argument('--curve', type=float, required=True)
    prediction.add_argument('--window', type=int, default=901)
    args = parser.parse_args()
    if args.command == 'capture':
        capture(args)
    else:
        print(json.dumps((fit if args.command == 'fit' else predict)(args), indent=2, allow_nan=False))


if __name__ == '__main__':
    main()
