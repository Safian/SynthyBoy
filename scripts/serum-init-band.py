#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Measure the octave table response from two original instrument renders at 48 kHz.

Writes a constant-table reference, a sparse broadband reference and the inferred gains.
Use a processor Init saved as a preset, and the I/O runner used by serum-init-saw.py.
"""
import argparse
from pathlib import Path
import re
import subprocess

import numpy as np
from scipy.io import wavfile

from serum_preset_tool import load_preset, save_preset


def capture(args, label, table):
    header, fmt, state = load_preset(args.init)
    osc = state['Oscillator0']['WTOsc0']
    osc['plainParams']['kParamRandomPhase'] = 0.0
    osc.pop('relativePathToWT', None)
    osc.update(embeddedWTData=table.tolist(), numChannels=1, numFrames=len(table))
    preset = args.directory / (label + '.SerumPreset')
    save_preset(preset, header, fmt, state)
    wav = args.directory / (label + '.wav')
    subprocess.run([args.runner, '--preset', preset, '--out', wav, '--allow-unchanged',
                    '--notes', '55:100:0.1:0.8', '--length', '2', '--preroll', '0'], check=True)
    rate, pcm = wavfile.read(wav)
    if rate != 48000 or pcm.shape != (96000, 2):
        raise ValueError('expected a two-second, 48 kHz stereo reference')
    return pcm[9600:38400, 0].astype(float)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path)
    parser.add_argument('--runner', type=Path, required=True)
    parser.add_argument('--init', type=Path, required=True)
    args = parser.parse_args()
    args.directory.mkdir(parents=True, exist_ok=False)
    # Equal-sized Fourier lines, with independent phases for a low crest factor.
    count = 128
    spec = np.zeros(1025, dtype=complex)
    spec[1:count] = np.exp(2j * np.pi * np.random.default_rng(37403).random(count - 1))
    spec[count] = 1  # cosine at the octave table's Nyquist bin
    table = np.fft.irfft(spec)
    table = (table * (.8 / max(abs(table)))).astype(np.float32)
    signal = capture(args, 'band', table)
    dc = capture(args, 'constant', np.full(2048, .5)).mean() / .5
    coefficients = np.fft.rfft(table) / len(table)
    header = (Path(__file__).resolve().parents[1] / 'core/engine/dsp/classic_sample_read.h').read_text()
    block = header.split('kPlainHalfband[2][5] = {')[1].split('};')[0]
    branches = np.array([float(v) for v in re.findall(r'([.0-9]+)f', block)]).reshape(2, 5)
    frequency = 440.003097764 * 2 ** ((55 - 69) / 12)
    indices = np.arange(len(signal))
    window = np.hanning(len(signal))
    points = [1.0]
    for h in range(1, count + 1):
        omega = 2 * np.pi * h * frequency / 48000
        z = np.exp(-1j * omega)
        even, odd = np.prod((branches + z) / (1 + branches * z), axis=1)
        output_filter = abs((even + np.exp(.5j * omega) * odd) * .5)
        if h >= 116:
            # At the output filter transition, an isolated cosine excludes leakage
            # from much louder adjacent lines of the broadband probe.
            tone = .5 * np.cos(2 * np.pi * h * np.arange(len(table)) / len(table))
            signal = capture(args, f'partial-{h}', tone.astype(np.float32))
            coefficients[h] = .25
        amplitude = abs(np.sum(signal * window * np.exp(-1j * omega * indices))) / window.sum()
        gain = amplitude / (abs(coefficients[h]) * dc * output_filter)
        points.append(gain / 2 if h == count else gain)
    np.savetxt(args.directory / 'gain.txt', points, fmt='%.9f')


if __name__ == '__main__':
    main()
