#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Per-note gate, peak, level and pitch of a recorded note script.

Usage: note-gates.py WAV (--notes SPEC | --notes-json FILE) [--window START END]
                     [--gate PEAK] [--compare WAV] [--channel N]

SPEC is the note list of the renderers: `key:velocity:start:hold,...` (seconds).
FILE is a JSON file with a `noteScript` list of {note, velocity, start, hold}.
One line per note: key, velocity, peak, RMS in dBFS, gate (peak above --gate),
the pitch from the mean distance of rising zero crossings (meaningful for a
single periodic tone; `-` for a closed gate), and its distance in semitones
from the played key at A4 = 440 Hz. With --compare, the last column is the RMS
of the sample-wise difference to the other recording over the same window,
relative to this recording's RMS (`-` when this window is silent).
The window is measured from each note start (default 0.09 to 0.19 s).
Reads 16/24/32-bit PCM and 32/64-bit float WAV files. Exit 0, or 1 on a bad input.
"""

import argparse
import json
import math
import struct
import sys
from pathlib import Path


def read_wav(path):
    data = Path(path).read_bytes()
    if data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise ValueError(f"{path}: not a RIFF/WAVE file")
    pos, fmt, body = 12, None, None
    while pos + 8 <= len(data):
        tag, size = data[pos:pos + 4], struct.unpack_from("<I", data, pos + 4)[0]
        if tag == b"fmt ":
            fmt = struct.unpack_from("<HHIIHH", data, pos + 8)
            if fmt[0] == 0xFFFE:  # extensible: the real format is the first word of the sub-format
                fmt = (struct.unpack_from("<H", data, pos + 8 + 24)[0],) + fmt[1:]
        elif tag == b"data":
            body = data[pos + 8:pos + 8 + size]
        pos += 8 + size + (size & 1)
    if fmt is None or body is None:
        raise ValueError(f"{path}: fmt or data chunk missing")
    kind, channels, rate, _, _, bits = fmt
    if kind == 3 and bits in (32, 64):
        flat = struct.unpack(f"<{len(body) // (bits // 8)}{'f' if bits == 32 else 'd'}", body)
    elif kind == 1 and bits in (16, 32):
        code, scale = ("h", 32768.0) if bits == 16 else ("i", 2147483648.0)
        flat = [v / scale for v in struct.unpack(f"<{len(body) // (bits // 8)}{code}", body)]
    elif kind == 1 and bits == 24:
        flat = [int.from_bytes(body[i:i + 3], "little", signed=True) / 8388608.0 for i in range(0, len(body) - 2, 3)]
    else:
        raise ValueError(f"{path}: unsupported sample format {kind}/{bits}")
    return rate, channels, flat


def parse_notes(spec, json_path):
    if json_path:
        return [(int(e["note"]), int(e["velocity"]), float(e["start"]), float(e["hold"]))
                for e in json.loads(Path(json_path).read_text())["noteScript"]]
    notes = []
    for item in spec.split(","):
        key, velocity, start, hold = item.split(":")
        notes.append((int(key), int(velocity), float(start), float(hold)))
    return notes


def pitch_hz(seg, rate):
    crossings = []
    for i in range(1, len(seg)):
        if seg[i - 1] < 0.0 <= seg[i]:
            crossings.append(i - 1 + (-seg[i - 1]) / (seg[i] - seg[i - 1]))
    if len(crossings) < 2:
        return None
    return rate * (len(crossings) - 1) / (crossings[-1] - crossings[0])


def rms(values):
    return math.sqrt(sum(v * v for v in values) / len(values)) if values else 0.0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("wav")
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--notes")
    group.add_argument("--notes-json")
    parser.add_argument("--window", nargs=2, type=float, default=(0.09, 0.19), metavar=("START", "END"))
    parser.add_argument("--gate", type=float, default=1e-5, help="peak above this value counts as an open gate")
    parser.add_argument("--compare", help="second recording of the same note script")
    parser.add_argument("--channel", type=int, default=0)
    args = parser.parse_args()
    try:
        rate, channels, flat = read_wav(args.wav)
        other = read_wav(args.compare) if args.compare else None
        notes = parse_notes(args.notes, args.notes_json)
        if args.channel >= channels or (other and (other[0] != rate or args.channel >= other[1])):
            raise ValueError("channel or sample rate does not match")
    except (OSError, ValueError, KeyError) as error:
        print(f"note-gates: {error}", file=sys.stderr)
        return 1
    print("key vel peak rms_dbfs gate pitch_hz semitones_from_key" + (" rel_diff" if other else ""))
    for key, velocity, start, _ in notes:
        first, last = int((start + args.window[0]) * rate), int((start + args.window[1]) * rate)
        seg = flat[first * channels + args.channel:last * channels:channels]
        peak, level = max((abs(v) for v in seg), default=0.0), rms(seg)
        is_open = peak > args.gate
        hz = pitch_hz(seg, rate) if is_open else None
        cells = [str(key), str(velocity), f"{peak:.6f}", f"{20 * math.log10(level):.2f}" if level > 0 else "-inf",
                 "open" if is_open else "closed", f"{hz:.2f}" if hz else "-",
                 f"{12 * math.log2(hz / (440.0 * 2 ** ((key - 69) / 12))):+.2f}" if hz else "-"]
        if other:
            ref = other[2][first * other[1] + args.channel:last * other[1]:other[1]]
            count = min(len(seg), len(ref))
            cells.append(f"{rms([seg[i] - ref[i] for i in range(count)]) / level:.5f}" if level > 0 and count else "-")
        print(" ".join(cells))
    return 0


if __name__ == "__main__":
    sys.exit(main())
