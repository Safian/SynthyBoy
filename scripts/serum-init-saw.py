#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Capture fresh Serum Init references once, then score any number of native builds.

Usage: serum-init-saw.py capture DIR --runner RUNNER --plugin PLUGIN.vst3 --preset INIT.SerumPreset
       serum-init-saw.py measure DIR OUT --importer BIN --renderer BIN --serum-root LIBRARY
       serum-init-saw.py controls DIR OUT --importer BIN --renderer BIN --serum-root LIBRARY --runner RUNNER --plugin PLUGIN.vst3
OUT must be a new directory. No source presets, plug-ins or WAVs belong in git.
"""
import argparse
from copy import deepcopy
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

import numpy as np
from scipy.io import wavfile

RATE = 48000
START = 4800
OFF = 43200
FRAMES = 96000
# Independent notes, including an unseen pitch and velocity; offsets span one control period.
NOTES = ((36, 54, 0), (48, 96, 7), (60, 100, 0), (60, 100, 8),
         (60, 100, 16), (60, 100, 24), (67, 83, 11), (72, 113, 19), (84, 69, 31))


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def write_json(path, data):
    path.write_text(json.dumps(data, indent=2, allow_nan=False) + '\n')


def cases():
    rows = {}
    for key, velocity, offset in NOTES:
        for ending, frame in [('hold', 81600), (str(offset), OFF + offset)]:
            name = f'{key}-{velocity}-{ending}'
            rows[name] = f'{key}:{velocity}:{START / RATE}:{(frame - START) / RATE:.12f}'
    return rows


def capture(args):
    out = args.directory.resolve()
    exe = args.plugin / 'Contents' / 'MacOS' / args.plugin.stem
    sources = {'rate': RATE, 'frames': FRAMES, 'runner': sha(args.runner), 'plugin': sha(exe),
               'preset': sha(args.preset), 'notes': cases()}
    if out.exists():
        manifest = json.loads((out / 'manifest.json').read_text())
        if manifest['sources'] != sources:
            raise ValueError('capture inputs changed; choose another directory')
        verify(out, manifest)
        print(f'Reusing {len(cases())} verified reference renders')
        return
    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage = Path(tmp) / 'capture'
        stage.mkdir()
        (stage / 'Init.SerumPreset').write_bytes(args.preset.read_bytes())
        base = [args.runner, '--plugin', args.plugin, '--length', '2', '--preroll', '0', '--timeout', '30']
        hashes = {}
        for name, notes in cases().items():
            path = stage / f'{name}.wav'
            subprocess.run([*base, '--notes', notes, '--out', path, '--id', name], check=True)
            hashes[name] = sha(path)
        # Compare actual fresh startup to the file imported into SynthyBoy.
        ctl = stage / 'reloaded.wav'
        subprocess.run([*base, '--notes', cases()['60-100-0'], '--out', ctl, '--id', 'control',
                        '--preset', args.preset, '--allow-unchanged'], check=True)
        a, b = read(ctl), read(stage / '60-100-0.wav')
        if a.tobytes() != b.tobytes():
            raise ValueError('supplied preset does not reproduce the fresh Serum Init')
        write_json(stage / 'manifest.json', {'sources': sources, 'wav_sha256': hashes})
        stage.rename(out)


def verify(ref, manifest):
    if (sha(ref / 'Init.SerumPreset') != manifest['sources']['preset']
            or manifest['sources']['notes'] != cases() or set(manifest['wav_sha256']) != set(cases())):
        raise ValueError('reference preset or note sequence changed')
    for name, digest in manifest['wav_sha256'].items():
        if sha(ref / f'{name}.wav') != digest:
            raise ValueError(f'changed reference WAV: {name}')


def read(path):
    rate, x = wavfile.read(path)
    if rate != RATE or x.dtype != np.float32 or x.shape != (FRAMES, 2):
        raise ValueError(f'incompatible capture: {path}')
    return x


def response(released, held, off):
    if not np.array_equal(released[:off], held[:off]):
        raise ValueError('held and released renders diverge before note-off')
    differs = np.any(np.abs(released[off:] - held[off:]) > 1e-6, axis=1)
    return int(np.argmax(differs)) if np.any(differs) else None


def release_envelope(released, held, off):
    # Project onto the held carrier over 0.5 ms windows for the 15 ms Init release.
    signals = [audio[off:off + 720].astype(float).reshape(30, 48) for audio in (released, held)]
    short, long = signals
    energy = np.sum(long * long, axis=1)
    if np.any(energy == 0):
        raise ValueError('silent held control during release')
    return np.sum(short * long, axis=1) / energy


def measure(args):
    from serum_pcm_compare import compare_pcm
    ref = args.directory.resolve()
    out = args.out.resolve()
    manifest = json.loads((ref / 'manifest.json').read_text())
    verify(ref, manifest)
    out.mkdir(parents=True, exist_ok=False)
    subprocess.run([args.importer, '--in', ref / 'Init.SerumPreset', '--out', out,
                    '--serum-root', args.serum_root], check=True)
    report = json.loads((out / 'Init.report.json').read_text())
    if report['missing_files']:
        raise ValueError('source content missing: ' + str(report['missing_files']))
    result = {'importer': sha(args.importer), 'renderer': sha(args.renderer),
              'references': sha(ref / 'manifest.json'), 'tiers': {}}
    for tier in args.tiers:
        dest = out / tier
        dest.mkdir()
        batch = dest / 'notes.tsv'
        batch.write_text(''.join(f'{name}\t{out / "Init.sbpreset"}\t{notes}\t2\t{dest / (name + ".wav")}\n'
                                 for name, notes in cases().items()))
        subprocess.run([args.renderer, '--manifest', batch, '--user-dir', out, '--tier', tier,
                        '--sr', str(RATE)], check=True)
        tier_result = {}
        for key, vel, offset in NOTES:
            prefix = f'{key}-{vel}-'
            name = prefix + str(offset)
            a, b = [d / (name + '.wav') for d in (ref, dest)]
            x, y = read(a), read(b)
            # Fixed-range steady comparison, with no phase, gain or time alignment.
            xs, ys = (z[9600:38400].astype(float) for z in (x, y))
            off = OFF + offset
            x_held, y_held = [read(d / (prefix + 'hold.wav')) for d in (ref, dest)]
            envelope_error = release_envelope(y, y_held, off) - release_envelope(x, x_held, off)
            tier_result[name] = {**compare_pcm(a, b),
                'release_envelope_rmse': float(np.sqrt(np.mean(envelope_error**2))),
                'held_level_delta_db': float(10 * np.log10(np.mean(ys**2) / np.mean(xs**2))),
                'held_relative_rms': float(np.sqrt(np.mean((ys-xs)**2) / np.mean(xs**2))),
                'source_off_samples': response(x, x_held, off),
                'native_off_samples': response(y, y_held, off)}
        result['tiers'][tier] = tier_result
    write_json(out / 'scores.json', result)
    print(out / 'scores.json')


def controls(args):
    """Distinguish static gain, initial phase and frequency response on the same Init."""
    from serum_preset_tool import load_preset, save_preset
    ref = args.directory.resolve()
    manifest = json.loads((ref / 'manifest.json').read_text())
    verify(ref, manifest)
    sources = manifest['sources']
    if (sha(args.runner) != sources['runner']
            or sha(args.plugin / 'Contents' / 'MacOS' / args.plugin.stem) != sources['plugin']):
        raise ValueError('control runner or plugin differs from the reference capture')
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    prefix, fmt, base = load_preset(ref / 'Init.SerumPreset')
    result = {}
    for kind in ('saw', 'saw-fixed', 'sine', 'sine-fixed', 'dc'):
        for master in ((0.125, 0.25, 0.5, 1.0) if kind == 'dc' else (None,)):
            label = kind if master is None else f'{kind}-{master}'
            dest = out / label
            dest.mkdir()
            state = deepcopy(base)
            wt = state['Oscillator0']['WTOsc0']
            if kind.endswith('fixed'):
                wt['plainParams']['kParamRandomPhase'] = 0.0
            if kind.startswith('sine') or kind == 'dc':
                table = np.ones(2048) if kind == 'dc' else np.sin(np.arange(2048) * (2 * np.pi / 2048))
                wt.pop('relativePathToWT', None)
                wt.update(embeddedWTData=(0.5 * table).tolist(), numChannels=1, numFrames=2048)
            if master is not None:
                state['Global0']['plainParams']['kParamMasterVolume'] = master
            preset = dest / 'control.SerumPreset'
            save_preset(preset, prefix, fmt, state)
            subprocess.run([args.importer, '--in', preset, '--out', dest, '--serum-root', args.serum_root],
                           check=True)
            if json.loads((dest / 'control.report.json').read_text())['missing_files']:
                raise ValueError(f'missing source content in {label}')
            rows = {tier: {} for tier in args.tiers}
            for key in ((60,) if kind == 'dc' else (36, 60, 84)):
                notes = f'{key}:100:0.1:0.8'
                original = dest / f'{key}-reference.wav'
                subprocess.run([args.runner, '--plugin', args.plugin, '--preset', preset, '--out', original,
                                '--allow-unchanged', '--notes', notes, '--length', '2', '--preroll', '0'],
                               check=True)
                for tier in args.tiers:
                    native = dest / f'{key}-{tier}.wav'
                    batch = dest / 'notes.tsv'
                    batch.write_text(f'{key}\t{dest / "control.sbpreset"}\t{notes}\t2\t{native}\n')
                    subprocess.run([args.renderer, '--manifest', batch, '--user-dir', dest, '--tier', tier,
                                    '--sr', str(RATE)], check=True)
                    x, y = (read(p)[9600:38400, 0].astype(float) for p in (original, native))
                    if kind == 'dc':
                        # A change of master level settles after the note begins on the source.
                        # Absolute 0.65–0.80 s is stable for every measured setting.
                        late = slice(21600, 28800)
                        rows[tier][key] = {'settled_dc_gain_delta_db': float(20 * np.log10(y[late].mean() / x[late].mean())),
                                     'early_dc_gain_delta_db': float(20 * np.log10(y[:240].mean() / x[:240].mean()))}
                    else:
                        frequency = 440 * 2 ** ((key - 69) / 12)
                        window = np.hanning(len(x)) * np.exp(-2j * np.pi * frequency * np.arange(len(x)) / RATE)
                        ratio = np.dot(y, window) / np.dot(x, window)
                        rows[tier][key] = {'fundamental_gain_delta_db': float(20 * np.log10(abs(ratio))),
                                     'fundamental_phase_delta_deg': float(np.angle(ratio, deg=True))}
            result[label] = rows
    write_json(out / 'controls.json', {'references': sha(ref / 'manifest.json'), 'renderer': sha(args.renderer),
                                      'importer': sha(args.importer), 'controls': result})


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    cmds = parser.add_subparsers(dest='command', required=True)
    cap = cmds.add_parser('capture')
    cap.add_argument('directory', type=Path)
    for k in ('runner', 'plugin', 'preset'):
        cap.add_argument('--' + k, type=Path, required=True)
    meas = cmds.add_parser('measure')
    ctrl = cmds.add_parser('controls')
    for cmd in (meas, ctrl):
        cmd.add_argument('directory', type=Path)
        cmd.add_argument('out', type=Path)
        for k in ('importer', 'renderer', 'serum-root'):
            cmd.add_argument('--' + k, type=Path, required=True)
    for k in ('runner', 'plugin'):
        ctrl.add_argument('--' + k, type=Path, required=True)
    for cmd in (meas, ctrl):
        cmd.add_argument('--tiers', nargs='+', choices=('high', 'low'), default=['high', 'low'])
    args = parser.parse_args()
    {'capture': capture, 'controls': controls, 'measure': measure}[args.command](args)


if __name__ == '__main__':
    main()
