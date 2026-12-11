#!/usr/bin/env python3
# SynthyBoy - measure single-lane oscillator start phases from matched reference recordings.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Use the sine/sine-fixed and saw/saw-fixed presets from serum-init-saw.py controls.
Calibration uses two independent sets of timings and keys. Verification compares a
new saw phrase and two boundary cases. Pass --phrase FILE to verify a single held-out note script.
"""

import argparse
import hashlib
import json
import subprocess
from pathlib import Path

import numpy as np
from scipy.io import wavfile

RATE = 48000


def groups(sizes, variant=0):
    keys = ((48, 55, 64, 76, 41, 59, 68, 72, 52, 61, 67, 84),
            (85, 57, 51, 43, 78, 59, 54, 71, 44, 55, 62, 69))[variant]
    notes = []
    for group, size in enumerate(sizes):
        for slot in range(size):
            i = len(notes)
            start = round(.14 + variant * .021 + group * (.46 + variant * .08) + slot * (.034 + variant * .009), 6)
            notes.append((keys[i % len(keys)], 72 + i % 31 if variant else 100, start, .24 + variant * .003 * ((i+1) % 5)))
    return notes


def stable_draws(random, fixed, notes):
    """Fit sine and cosine components of every held key in a steady window containing the probed note."""
    bounds = [(round(RATE * t), round(RATE * (t + d))) for _, _, t, d in notes]
    edges = sorted({edge for pair in bounds for edge in pair})
    turns = []
    for index, (start, end) in enumerate(bounds):
        windows = [(lo+1100, hi-2) for lo, hi in zip(edges, edges[1:]) if start <= lo and hi <= end and lo+1100 < hi-2]
        lo, hi = max(windows, key=lambda span: span[1]-span[0])
        active = [k for k, (a, b) in enumerate(bounds) if a <= lo and hi <= b]
        keys = [notes[k][0] for k in active]
        if len(set(keys)) != len(keys):
            raise ValueError('simultaneous notes need distinct pitches for a phase fit')
        n = np.arange(lo, hi)
        columns = [func(2*np.pi * 440.003097764 * 2**((key-69)/12) * n/RATE)
                   for key in keys for func in (np.cos, np.sin)]
        matrix = np.column_stack(columns + [np.ones(len(n))])
        fits = np.linalg.lstsq(matrix, np.column_stack((random[lo:hi], fixed[lo:hi])), rcond=None)[0]
        i = active.index(index) * 2
        a, b = fits[i] - 1j * fits[i+1]
        turns.append(float((np.angle(a/b) / (2*np.pi)) % 1))
    return turns


def run(cmd):
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL)


def read(path, expected_rate):
    rate, pcm = wavfile.read(path)
    if rate != expected_rate or pcm.dtype != np.float32 or pcm.ndim != 2 or pcm.shape[1] != 2:
        raise ValueError(f'expected {expected_rate} Hz float stereo audio at {path}')
    return pcm


def samples(args, kind, label, notes, native=False):
    rate = args.rate
    directory = args.out / kind
    if rate != RATE:
        directory = directory / str(rate)
    directory.mkdir(exist_ok=True, parents=True)
    preset = args.controls / kind / 'control.SerumPreset'
    spec = ','.join(':'.join(map(str, note)) for note in notes)
    duration = max(t + d for _, _, t, d in notes) + .1
    ref = directory / (label + '-ref.wav')
    meta = ref.with_suffix('.json')
    if ref.exists():
        manifest = json.loads(meta.read_text())
        recorded = [(n['note'], n['velocity'], round(n['start']*rate), round(n['hold']*rate)) for n in manifest['noteScript']]
        wanted = [(k, v, round(t*rate), round(d*rate)) for k, v, t, d in notes]
        if recorded != wanted or manifest['presetSha256'] != hashlib.sha256(preset.read_bytes()).hexdigest():
            raise ValueError(f'reference inputs changed at {ref}')
    else:
        cmd = [args.runner, '--plugin', args.plugin, '--preset', preset, '--out', ref,
               '--notes', spec, '--length', str(duration), '--allow-unchanged', '--preroll', '0']
        if rate != RATE:
            cmd += ['--sr', str(rate)]
        run(cmd)
    reference = read(ref, rate)
    if not native:
        return reference[:, 0]
    dest = directory / (label + '-' + args.tier + '.wav')
    if kind not in args.imported:
        run([args.importer, '--in', preset, '--out', directory, '--serum-root', args.library])
        args.imported.add(kind)
    batch = directory / 'notes.tsv'
    batch.write_text(f'{label}\t{directory/"control.sbpreset"}\t{spec}\t{len(reference)/rate}\t{dest}\n')
    run([args.renderer, '--manifest', batch, '--user-dir', directory, '--sr', str(rate), '--tier', args.tier])
    return reference, read(dest, rate)


def calibrate(args):
    cells = {}
    for variant in (0, 1):
        for lead in range(4):
            notes = groups([1]*lead + [4]*3, variant)
            label = f'v{variant}-lead{lead}'
            draws = stable_draws(samples(args, 'sine', label, notes), samples(args, 'sine-fixed', label, notes), notes)
            for serial, (_, _, time, _) in enumerate(notes[:12]):
                held = sum(t <= time < t+d for _, _, t, d in notes[:serial])
                cells.setdefault((held, serial), []).append(draws[serial])
    if len(cells) != 42 or min(map(len, cells.values())) < 2:
        raise ValueError('missing independent observations')
    return {'max_spread_turns': max(max(v)-min(v) for v in cells.values()),
            'draws_q32': {f'{held}:{serial}': round(float(np.float32(np.mean(v))) * 2**32)
                          for (held, serial), v in sorted(cells.items())}}


def verify_phrase(args):
    """Render one saw phrase and score stereo samples without alignment or level fitting."""
    notes = []
    for token in args.phrase.read_text().strip().split(','):
        key, velocity, start, hold = token.strip().split(':')
        note = int(key), int(velocity), float(start), float(hold)
        if not (0 <= note[0] <= 127 and 1 <= note[1] <= 127 and note[2] >= 0 and note[3] > 0):
            raise ValueError(f'invalid held-out note: {token}')
        if notes and note[2] < notes[-1][2]:
            raise ValueError('notes must be ordered by start time')
        notes.append(note)
    reference, native = samples(args, 'saw', 'holdout', notes, native=True)
    if reference.shape != native.shape:
        raise ValueError('reference and native lengths differ')
    def score(lo, hi):
        x = reference[lo:hi].astype(float)
        y = native[lo:hi].astype(float)
        error = y - x
        mismatches = np.any(reference[lo:hi].view('uint32') != native[lo:hi].view('uint32'), axis=1)
        power = np.linalg.norm(x)
        return {'frames': len(x), 'different_frames': int(mismatches.sum()),
                'relative_rms_percent': float(100 * np.linalg.norm(error) / power) if power else None,
                'peak_error': float(np.abs(error).max())}
    result = {'full': score(0, len(reference)), 'isolated_sustain': {}}
    prior_end = 0.0
    for i, (_, _, start, hold) in enumerate(notes):
        # The Init release is shorter than this guard. Exclude every other note and its tail.
        lo = round((max(start, prior_end) + .030) * args.rate)
        end = start + hold
        hi = round(min(end, notes[i+1][2] if i+1 < len(notes) else end) * args.rate)
        if hi > lo:
            result['isolated_sustain'][str(i+1)] = score(lo, hi)
        prior_end = max(prior_end, end)
    return result


def verify(args):
    if args.phrase:
        return verify_phrase(args)
    phrase = [(57,62,.137,.61), (82,84,.181,.17), (65,111,.289,.67), (49,72,.378,.21),
              (71,91,.522,.49), (45,108,.80,.35), (55,68,1.31,.125), (68,119,1.53,.145),
              (77,93,1.72,.23), (59,76,1.80,.24), (43,91,2.2,.19), (81,103,2.45,.14)]
    result = {}
    for label, notes in [('unseen', phrase), ('serial-beyond-table', groups([1]*14, 1)),
                         ('held-beyond-table', groups([5], 1))]:
        for kind in ('saw', 'saw-fixed'):
            x, y = samples(args, kind, label, notes, native=True)
            diff = y.astype(float) - x
            _, _, t, d = notes[-1]
            last = slice(round((t + 1300/RATE)*args.rate), round((t+d)*args.rate))
            result[f'{label}:{kind}'] = {'relative_rms': float(np.linalg.norm(diff)/np.linalg.norm(x.astype(float))),
                                        'last_relative_rms': float(np.linalg.norm(diff[last])/np.linalg.norm(x[last].astype(float))),
                                        'peak_error': float(np.abs(diff).max()), 'bit_exact': bool(x.tobytes() == y.tobytes())}
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    for name in ('calibrate', 'verify'):
        cmd = commands.add_parser(name)
        for option in ('runner', 'plugin', 'controls', 'out'):
            cmd.add_argument('--' + option, type=Path, required=True)
        if name == 'verify':
            for option in ('importer', 'renderer', 'library'):
                cmd.add_argument('--' + option, type=Path, required=True)
            cmd.add_argument('--rate', type=int, default=RATE, help='non-48 kHz needs a reference host accepting --sr')
            cmd.add_argument('--phrase', type=Path, help='score one saved note:velocity:start:hold script (comma separated)')
            cmd.add_argument('--tier', choices=['high', 'low'], default='high')
    args = parser.parse_args()
    if args.command == 'calibrate':
        args.rate = RATE
    args.out = args.out.resolve()
    args.out.mkdir(exist_ok=True, parents=True)
    binary = args.plugin / 'Contents' / 'MacOS' / args.plugin.stem
    sources = {key: hashlib.sha256(path.read_bytes()).hexdigest() for key, path in
               [('runner', args.runner), ('plugin', binary)]}
    provenance = args.out / 'reference-engine.json'
    if provenance.exists():
        if json.loads(provenance.read_text()) != sources:
            parser.error('reference host or plugin changed; use a new output directory')
    elif any(args.out.glob('*/*-ref.wav')):
        parser.error('existing reference WAVs have no host/plugin provenance; use a new output directory')
    else:
        provenance.write_text(json.dumps(sources, indent=2) + '\n')
    args.imported = set()
    result = (calibrate if args.command == 'calibrate' else verify)(args)
    print(json.dumps(result, indent=2, allow_nan=False))


if __name__ == '__main__':
    main()
