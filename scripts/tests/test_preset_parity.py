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
        self.assertGreater(scores["dropout_windows"]["held"]["missing"], 0)
        self.assertEqual(scores["dropout_windows"]["released"]["missing"], 0)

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

    def test_stereo_lag_and_native_silence(self):
        sr = 8000
        reference = np.zeros((1600, 2))
        reference[140:160] = (1, -1)  # Mono summation would erase the timing signal.
        native = np.roll(reference, 9, axis=0)
        aligned = PARITY.aligned_waveform(reference, native, sr)
        self.assertEqual(aligned, {"lag_samples": 9, "relative_rms_percent": 0.0})
        dropped = PARITY.metrics(reference, np.zeros_like(native), sr)
        self.assertEqual(dropped["dropout_ratio"], 1.0)

    def test_fidelity_gate_checks_variation_separately_from_silent_windows(self):
        def take(width):
            return {"scores": {"spectrum_db": .1, "envelope_db": .1, "abs_level_delta_db": .1,
                               "dropout_ratio": 0, "stereo": {"side_mid_delta_db": width}}}
        targets = {"spectrum": 1, "envelope": 1, "level": 1, "side_mid": 2}
        report = PARITY.ensemble_fidelity([take(0), take(0), take(-4)], targets)
        self.assertAlmostEqual(report["p90_error_db"]["side_mid"], 3.2)
        self.assertEqual(report["failed_metrics"], ["side_mid"])
        self.assertFalse(report["passed"])

    def test_cohorts_cannot_share_content_or_waveform_gate(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            cases = [dict(id=group, cohort=group, preset=group, phase="stochastic")
                     for group in ("calibration", "holdout")]
            for case in cases:
                (root / case["preset"]).write_bytes(b"copied patch")
            with self.assertRaisesRegex(ValueError, "identical preset"):
                PARITY.validate_experiment(cases, 3, root, {})
            (root / "holdout").write_bytes(b"a different patch")
            with self.assertRaisesRegex(ValueError, "fixed phase"):
                PARITY.validate_experiment(cases, 3, root, {"max_aligned_rms_percent": 10})
            cases[1]["preset_sha256"] = "changed"
            with self.assertRaisesRegex(ValueError, "frozen source hash"):
                PARITY.validate_experiment(cases, 3, root, {})

    def test_tiers_share_reference_and_only_score_post_preroll(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            assets = root / "assets"
            assets.mkdir()
            (assets / "content").mkdir()
            sr = 8000
            wave = _sine_stereo(220, sr, .2)
            for name in ("cal", "held"):
                (assets / (name + ".sbpreset")).write_text(name)
            # Histories differ only in the discarded prefix.
            wavfile.write(root / "fixed.wav", sr, wave)
            for take in (1, 2):
                prefix = np.full_like(wave, take / 10)
                wavfile.write(root / f"full{take}.wav", sr, np.concatenate((prefix, wave)))
            runner = root / "runner"
            runner.write_text(
                "#!/usr/bin/env python3\n"
                "import sys, shutil\nfrom pathlib import Path\n"
                "def arg(name): return sys.argv[sys.argv.index(name)+1]\n"
                "base=Path(__file__).parent\n"
                "take=2 if arg('--notes').startswith('48:') else 1\n"
                "wav='fixed.wav' if arg('--id')=='cal' else f'full{take}.wav'\n"
                "shutil.copyfile(base/wav,arg('--out'))\n")
            native = root / "native"
            native.write_text(
                "#!/usr/bin/env python3\n"
                "import sys, shutil\nfrom pathlib import Path\n"
                "row=Path(sys.argv[sys.argv.index('--manifest')+1]).read_text().strip().split('\\t')\n"
                "assert (Path(sys.argv[sys.argv.index('--user-dir')+1])/'content').is_dir()\n"
                "wav='fixed.wav' if row[0]=='cal' else 'full1.wav'\n"
                "shutil.copyfile(Path(__file__).parent/wav,row[4])\n")
            for tool in (native, runner):
                tool.chmod(0o755)
            manifest = root / "cases.json"
            cases = [dict(id=i, preset=i + ".sbpreset", cohort=g, phase=p, duration=.2,
                          notes="60:96:0.02:0.1") for i, g, p in
                     (("cal", "calibration", "fixed"), ("held", "holdout", "stochastic"))]
            manifest.write_text(json.dumps({"repeats": 2, "cases": cases,
                                            "fidelity_targets_db": {"spectrum": 1, "envelope": 1, "level": 1, "side_mid": 2},
                                            "lead_ins": {"duration": .2, "notes": ["", "48:32:0:0.05"]}}))
            out = root / "out"
            subprocess.run([sys.executable, str(ROOT / "scripts/serum-parity.py"), str(manifest),
                            "--out", str(out), "--native", str(native), "--reference-runner", str(runner),
                            "--tier", "both", "--rate", str(sr), "--preset-root", str(assets)],
                           capture_output=True, text=True, check=True)
            rows = json.loads((out / "results.json").read_text())
            self.assertEqual(len(rows), 8)
            for i in range(0, len(rows), 2):
                self.assertEqual(rows[i]["reference_sha256"], rows[i+1]["reference_sha256"])
                self.assertEqual(rows[i]["scores"]["relative_rms_percent"], 0)
            report = json.loads((out / "ensemble.json").read_text())
            self.assertEqual(len(report["groups"]), 4)
            self.assertTrue(all(g["fidelity_passed_cases"] == 1 for g in report["groups"]))
            held = next(case for case in report["cases"] if case["id"] == "held")
            self.assertEqual(held["reference"]["distinct_pcm"], 1)
            self.assertNotEqual(rows[4]["reference_sha256"], rows[6]["reference_sha256"])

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
