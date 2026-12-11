#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Measure the table reader and the output decimator from isolated audio.

Input is the falling edge of a constant table from an isolated note. The event
frame is absolute. Two transport frames precede the measured response. Each
branch is a cascade of five unity-gain first-order allpasses. A DC step excites
both phases equally. Held harmonics determine which branch reads the midpoint.

The capture-pulse command embeds a periodic impulse train in an Init preset.
The kernel command accounts for both output phases and fits the table reader
to that capture, with a second time window reserved for validation.
"""
import argparse
import json
from pathlib import Path
import subprocess

import numpy as np
from scipy.io import wavfile
from scipy.optimize import least_squares
from scipy.signal import lfilter


def fit_step(wav, off, frames):
    rate, signal = wavfile.read(wav)
    if signal.ndim != 2 or not (32 <= off and off + frames <= len(signal)) or frames < 64:
        raise ValueError('expected stereo gate capture with a stable DC region and a complete tail')
    samples = signal[:, 0].astype(float)
    steady = samples[off - 32:off]
    level = steady.mean()
    if abs(level) < 1e-6 or np.max(np.abs(steady / level - 1)) > 1e-4:
        raise ValueError('signal before the requested frame is not constant')
    impulse = -np.diff(np.r_[1.0, samples[off:off + frames] / level])
    omega = np.linspace(0, np.pi, 400)
    z = np.exp(-1j * omega)
    measured = np.exp(-1j * np.outer(omega, np.arange(frames))) @ impulse

    def residual(coeff):
        transfer = np.zeros_like(z)
        for branch in (coeff[::2], coeff[1::2]):
            response = z**2 / 2
            for pole in branch:
                response *= (pole + z) / (1 + pole * z)
            transfer += response
        error = transfer - measured
        return np.r_[error.real, error.imag]

    fit = least_squares(residual, np.linspace(0.05, 0.96, 10), bounds=(0, 0.99999),
                        gtol=1e-13, ftol=1e-14, xtol=1e-14)
    if not fit.success:
        raise RuntimeError(fit.message)
    return {'rate': rate, 'frames': frames, 'event_frame': off,
            'first_phase': fit.x[1::2].tolist(), 'midpoint_phase': fit.x[::2].tolist(),
            'spectral_rms_error': float(np.linalg.norm(fit.fun) / np.sqrt(len(z)))}


def capture_pulse(args):
    """Render the table reader slowly enough to estimate its interpolation response."""
    from serum_preset_tool import load_preset, save_preset
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    prefix, fmt, state = load_preset(args.init)
    osc = state['Oscillator0']
    osc['plainParams']['kParamOctave'] = -4
    wt = osc['WTOsc0']
    wave = np.zeros(2048)
    wave[::64] = 0.5
    wt.pop('relativePathToWT', None)
    wt.update(embeddedWTData=wave.tolist(), numFrames=2048, numChannels=1)
    wt['plainParams']['kParamRandomPhase'] = 0.0
    preset = out / 'pulse.SerumPreset'
    save_preset(preset, prefix, fmt, state)
    subprocess.run([args.runner, '--plugin', args.plugin, '--preset', preset, '--out', out / 'pulse.wav',
                    '--notes', '0:100:0.1:2.5', '--length', '3', '--allow-unchanged'], check=True)


def pulse_basis(t, phase, pitch, rate, knots):
    # A pulse recurs every 64 cells. Four cubic basis weights per observation.
    turns = (t + phase) * pitch * 2048 / rate
    distance = np.abs((turns + 32) % 64 - 32) * knots / 8
    cell = np.floor(distance).astype(int)
    u = distance - cell
    weights = (-0.5 * u * (1 - u)**2, 1 - 2.5 * u**2 + 1.5 * u**3,
               0.5 * u + 2 * u**2 - 1.5 * u**3, -0.5 * u**2 * (1 - u))
    basis = np.zeros((len(t), knots))
    for offset, weight in zip((-1, 0, 1, 2), weights):
        index = np.abs(cell + offset)
        take = (distance < knots) & (index < knots)
        basis[np.flatnonzero(take), index[take]] += weight[take]
    return basis


def kernel_window(start, frames, rate, branches):
    t = np.arange(start - 320, start + frames) - int(0.1 * rate)
    pitch = 440.003097764 * 2**((-48 - 69) / 12)
    out = None
    for phase, poles in zip((0, 0.5), branches):
        branch = pulse_basis(t, phase, pitch, rate, 256)
        for pole in poles:
            branch = lfilter([pole, 1], [1, pole], branch, axis=0)
        if out is None:
            out = branch
        else:
            out += branch
    return 0.5 * out[318:-2]  # remove the warmup and apply the two-frame transport


def fit_kernel(args):
    rate, pulse = wavfile.read(args.wav)
    dc_rate, dc = wavfile.read(args.dc_reference)
    if rate != 48000 or dc_rate != rate or pulse.ndim != 2 or dc.ndim != 2 or len(pulse) < 102000 or len(dc) < 38400:
        raise ValueError('kernel fitting requires the 48 kHz pulse capture and a settled half-scale constant-table reference')
    level = np.mean(dc[31200:38400, 0], dtype=float)
    if not np.isfinite(level) or level <= 0:
        raise ValueError('missing constant-table level')
    step = fit_step(args.step, args.off, 768)
    if step['rate'] != rate:
        raise ValueError('use gate and oscillator captures at the same sample rate')
    branches = (step['first_phase'], step['midpoint_phase'])
    design = kernel_window(32000, 16000, rate, branches)
    target = pulse[:, 0].astype(float) / level
    curve, _, rank, _ = np.linalg.lstsq(design, target[32000:48000], rcond=1e-8)
    if rank != len(curve):
        raise ValueError('capture does not cover the reconstruction phases')
    check = kernel_window(70000, 16000, rate, branches) @ curve - target[70000:86000]
    return {'rate': rate, 'relative_validation_rms': float(np.linalg.norm(check) / np.linalg.norm(target[70000:86000])),
            'knots_per_cell': 32, 'symmetric_knots': curve.tolist()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    step = commands.add_parser('step', help='fit the output halfband to a DC falling edge')
    step.add_argument('wav', type=Path)
    step.add_argument('--off', type=int, required=True)
    step.add_argument('--frames', type=int, default=768)
    capture = commands.add_parser('capture-pulse', help='capture a slow isolated impulse train from Init')
    capture.add_argument('out', type=Path)
    for name in ('init', 'runner', 'plugin'):
        capture.add_argument('--' + name, type=Path, required=True)
    kernel = commands.add_parser('kernel', help='fit the symmetric periodic-table reader to the impulse train')
    kernel.add_argument('wav', type=Path)
    kernel.add_argument('--dc-reference', type=Path, required=True)
    kernel.add_argument('--step', type=Path, required=True)
    kernel.add_argument('--off', type=int, required=True)
    args = parser.parse_args()
    if args.command == 'capture-pulse':
        capture_pulse(args)
    else:
        result = fit_step(args.wav, args.off, args.frames) if args.command == 'step' else fit_kernel(args)
        print(json.dumps(result, indent=2))


if __name__ == '__main__':
    main()
