#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Synthetic regression tests for scripts/serum-parity.py."""

import importlib.util
import json
import math
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np
from scipy.io import wavfile

ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location("serum_parity", ROOT / "scripts" / "serum-parity.py")
PARITY = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(PARITY)


def _sine_stereo(freq_hz, sr, duration, amp=0.5, pan=0.5):
    t = np.arange(int(round(duration * sr))) / sr
    wave = amp * np.sin(2.0 * np.pi * freq_hz * t)
    left = wave * math.cos(pan * math.pi * 0.5)
    right = wave * math.sin(pan * math.pi * 0.5)
    return np.stack([left, right], axis=1).astype(np.float32)


def _write_tempo_midi(path, tempos=(500000, 250000)):
    # Format 0, 1 track, 480 PPQ
    header = struct.pack(">4sIHHH", b"MThd", 6, 0, 1, 480)
    t0 = tempos[0].to_bytes(3, "big")
    t1 = tempos[1].to_bytes(3, "big")
    events = bytearray()
    events += b"\x00\xff\x51\x03" + t0
    events += b"\x00\x90\x3c\x64"
    events += b"\x83\x60\xff\x51\x03" + t1  # delta 480
    events += b"\x83\x60\x80\x3c\x00"       # delta 480
    events += b"\x00\xff\x2f\x00"
    track = struct.pack(">4sI", b"MTrk", len(events)) + bytes(events)
    path.write_bytes(header + track)


class TestPresetParity(unittest.TestCase):
    def test_lr_swap_trap_detected(self):
        sr = 48000
        t = np.arange(sr) / sr
        ref = np.stack([0.5 * np.sin(2 * np.pi * 220 * t), 0.5 * np.sin(2 * np.pi * 440 * t)], axis=1)
        swapped = ref[:, [1, 0]]
        scores = PARITY.metrics(ref, swapped, sr)
        self.assertTrue(scores["stereo"]["lr_swap_detected"])
        passed, failures = PARITY.evaluate_thresholds(scores, {"forbid_lr_swap": True})
        self.assertFalse(passed)
        self.assertTrue(any("forbid_lr_swap" in f for f in failures))

    def test_pitch_probe_detects_detune(self):
        sr = 48000
        ref = _sine_stereo(440.0, sr, 0.5)
        detuned = _sine_stereo(440.0 * (2.0 ** (50.0 / 1200.0)), sr, 0.5)
        p = PARITY.pitch_metrics(ref, detuned, sr, 69)
        self.assertAlmostEqual(p["error_cents"], 50.0, delta=1.5)
        self.assertAlmostEqual(p["abs_error_cents"], 50.0, delta=1.5)

    def test_dropout_and_release_trap(self):
        sr = 48000
        ref = _sine_stereo(220.0, sr, 1.0)
        nat = ref.copy()
        nat[sr // 4:sr // 2] = 0.0  # 25% dropout during active note
        scores = PARITY.metrics(ref, nat, sr, notes=[[57, 100, 0, int(0.8 * sr)]])
        self.assertGreater(scores["dropout_ratio"], 0.2)
        self.assertIn("release_envelope_db", scores)

    def test_tempo_changing_midi_refused_with_constant_bpm(self):
        with tempfile.TemporaryDirectory() as tmp:
            mid = Path(tmp) / "tempo.mid"
            _write_tempo_midi(mid)
            with self.assertRaises(ValueError):
                PARITY.read_midi(mid, 48000, constant_bpm=120.0, allow_tempo_changes=False)

    def test_constant_midi_tempo_reaches_render_config(self):
        with tempfile.TemporaryDirectory() as tmp:
            mid = Path(tmp) / "tempo.mid"
            _write_tempo_midi(mid, tempos=(1_000_000, 1_000_000))
            notes, bpm = PARITY.read_midi(mid, 48000, constant_bpm=60, return_bpm=True)
            self.assertEqual((notes, bpm), ([[60, 100, 0, 96000]], 60))
            self.assertEqual(PARITY.read_midi(mid, 48000, return_bpm=True), (notes, bpm))

    def test_saved_serum_format_still_inferred(self):
        self.assertEqual(PARITY.case_format({}, Path("patch.SerumPreset")), "serum")

    def test_unknown_threshold_rejected(self):
        with self.assertRaisesRegex(ValueError, "unknown threshold"):
            PARITY.evaluate_thresholds({}, {"max_leevl_delta_db": 0.1})

    def test_existing_outputs_are_preserved(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "out").mkdir()
            existing = root / "out" / "keep.txt"
            existing.write_text("original")
            manifest = root / "manifest.json"
            manifest.write_text(json.dumps({"cases": [{"id": "test"}]}))
            proc = subprocess.run(
                [sys.executable, str(ROOT / "scripts" / "serum-parity.py"), str(manifest),
                 "--out", str(existing.parent), "--native", "unused"],
                capture_output=True, text=True,
            )
            self.assertEqual(proc.returncode, 1)
            self.assertIn("refusing to reuse", proc.stderr)
            self.assertEqual(existing.read_text(), "original")

    def test_vital_adapter_dispatch_and_threshold_exit_code(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            preset = root / "pad.vital"
            preset.write_text("{}")
            ref_wav = root / "ref.wav"
            sr = 48000
            wavfile.write(ref_wav, sr, _sine_stereo(440.0, sr, 0.2))

            vital_imp = root / "vital_imp.py"
            vital_imp.write_text(
                "#!/usr/bin/env python3\n"
                "import json, sys\n"
                "from pathlib import Path\n"
                "assert '--serum-root' not in sys.argv\n"
                "out = Path(sys.argv[sys.argv.index('--out') + 1])\n"
                "stem = Path(sys.argv[sys.argv.index('--in') + 1]).stem\n"
                "(out / f'{stem}.sbpreset').write_text('preset')\n"
                "(out / f'{stem}.report.json').write_text(json.dumps({'adapter': 'vital', 'ok': True}))\n"
            )
            vital_imp.chmod(0o755)

            native_bin = root / "native_ren.py"
            native_bin.write_text(
                "#!/usr/bin/env python3\n"
                "import sys, numpy as np\n"
                "from pathlib import Path\n"
                "from scipy.io import wavfile\n"
                "manifest = Path(sys.argv[sys.argv.index('--manifest') + 1]).read_text().strip().split('\\t')\n"
                "sr = int(sys.argv[sys.argv.index('--sr') + 1])\n"
                "t = np.arange(int(round(float(manifest[3]) * sr))) / sr\n"
                "w = 0.5 * np.sin(2 * np.pi * 880.0 * t)\n"  # 1 octave off -> fails pitch threshold
                "wavfile.write(manifest[4], sr, np.stack([w, w], axis=1).astype(np.float32))\n"
            )
            native_bin.chmod(0o755)

            manifest = root / "manifest.json"
            manifest.write_text(json.dumps({
                "cases": [{
                    "id": "vital_case",
                    "preset": "pad.vital",
                    "duration": 0.2,
                    "notes": "69:100:0:0.15",
                    "reference": "ref.wav",
                    "single_note_probe": True,
                    "thresholds": {"max_pitch_error_cents": 10.0}
                }]
            }))

            out_dir = root / "out"
            proc = subprocess.run(
                [sys.executable, str(ROOT / "scripts" / "serum-parity.py"), str(manifest),
                 "--out", str(out_dir), "--importer", str(vital_imp), "--vital-importer", str(vital_imp),
                 "--native", str(native_bin), "--serum-root", "/unused", "--rate", str(sr)],
                capture_output=True, text=True
            )
            self.assertEqual(proc.returncode, 1)
            results = json.loads((out_dir / "results.json").read_text())
            self.assertEqual(results[0]["format"], "vital")
            self.assertEqual(results[0]["import_report"], {"adapter": "vital", "ok": True})
            self.assertFalse(results[0]["passed"])


if __name__ == "__main__":
    unittest.main()
