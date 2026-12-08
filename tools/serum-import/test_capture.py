# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Integration test for the capture pipeline with a synthetic stereo reference source."""
import importlib.util
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest import mock
import wave

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("capture", ROOT / "scripts" / "serum-capture.py")
capture = importlib.util.module_from_spec(spec)
spec.loader.exec_module(capture)
PACKER, NATIVE = map(Path, sys.argv[1:3])
del sys.argv[1:3]


def reference(command, **kwargs):
    key, velocity, _, hold = command[command.index("--notes") + 1].split(":")
    frames = round(float(command[command.index("--length") + 1]) * capture.RATE)
    gate = round(float(hold) * capture.RATE)
    with wave.open(str(command[command.index("--out") + 1]), "wb") as out:
        out.setparams((2, 2, capture.RATE, 0, "NONE", ""))
        # Distinguish release, velocity layer, root and both stereo channels.
        levels = bytearray()
        for i in range(frames):
            scale = int(velocity) * (1 if i < gate else 0.25)
            value = round(scale * 80 * math.cos(i * int(key) * .001))
            levels.extend(struct.pack("<hh", value, -value // 2))
        out.writeframes(levels)


class CaptureTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        preset = self.root / "example.SerumPreset"
        preset.touch()
        self.args = SimpleNamespace(preset=preset, out=self.root / "bundle", packer=PACKER.resolve(),
                                    reference_runner=preset, keys="60,64", velocities="32,100",
                                    hold=.1, tail=.1, bpm=120, playing=False)

    def test_grid_and_native_audio(self):
        run = subprocess.run
        def dispatch(args, **kwargs):
            if args[0] == self.args.preset:
                return reference(args, **kwargs)
            return run(args, **kwargs)
        with mock.patch.object(capture.subprocess, "run", side_effect=dispatch):
            capture.capture(self.args)
        content = self.args.out / "content" / "instruments"
        self.assertEqual(len(list(content.rglob("*.wav"))), 4)
        mapping = next(content.rglob("*.sfz")).read_text()
        self.assertEqual(mapping.count("<region>"), 8)
        self.assertIn("pitch_keycenter=60 lokey=60 hikey=62 lovel=1 hivel=66", mapping)
        self.assertIn("pitch_keycenter=64 lokey=63 hikey=64 lovel=67 hivel=127", mapping)
        rows = []
        for id_, note in (("soft", "60:66:0:0.1"), ("hard", "60:67:0:0.1"),
                          ("early", "64:100:0:0.04"), ("outside", "59:100:0:0.1")):
            rows.append(f"{id_}\t{self.args.out}/capture.sbpreset\t{note}\t0.2\t{self.root}/{id_}.wav")
        manifest = self.root / "notes.tsv"
        manifest.write_text("\n".join(rows) + "\n")
        run([NATIVE, "--manifest", manifest, "--user-dir", self.args.out, "--tier", "high"], check=True)

        def rms(name, start, end, channel=0):
            data = (self.root / (name + ".wav")).read_bytes()
            # ref_render writes an IEEE float32 stereo RIFF data chunk.
            offset = data.index(b"data") + 8
            xs = [x[channel] for x in struct.iter_unpack("<ff", data[offset + start*8:offset + end*8])]
            return math.sqrt(sum(x*x for x in xs) / len(xs))

        low = rms("soft", 500, 3000)
        high = rms("hard", 500, 3000)
        self.assertAlmostEqual(high, 100*80/32768/math.sqrt(2), delta=.003)
        self.assertAlmostEqual(low / high, .32, delta=.01)
        self.assertAlmostEqual(rms("hard", 500, 3000, 1) / high, .5, delta=.01)
        self.assertAlmostEqual(rms("early", 2600, 4200) / high, .25, delta=.01)
        self.assertEqual(rms("early", 7500, 9400), 0)
        self.assertEqual(rms("outside", 500, 3000), 0)

    def test_failure_does_not_publish(self):
        with mock.patch.object(capture.subprocess, "run", side_effect=subprocess.CalledProcessError(1, "runner")):
            with self.assertRaises(subprocess.CalledProcessError):
                capture.capture(self.args)
        self.assertEqual(list(self.root.iterdir()), [self.args.preset])

    def test_publisher_preserves_existing_empty_directory(self):
        package = self.root / "ready"
        package.mkdir()
        (package / "capture.sbpreset").touch()
        self.args.out.mkdir()
        with self.assertRaises(FileExistsError):
            capture.publish(package, self.args.out)
        self.assertTrue((package / "capture.sbpreset").is_file())
        self.assertEqual(list(self.args.out.iterdir()), [])

    def test_bad_release_bounds_are_rejected_before_publication(self):
        sfz = self.root / "capture.sfz"
        with wave.open(str(self.root / "zone.wav"), "wb") as wav:
            wav.setparams((2, 2, capture.RATE, 0, "NONE", ""))
            wav.writeframes(bytes(480 * 4))
        for region in ("trigger=release offset=480", "end=500", "offset=200 end=100"):
            with self.subTest(region=region):
                sfz.write_text(f"<region> sample=zone.wav key=60 {region}\n")
                result = subprocess.run([PACKER, sfz, self.args.out, "invalid", "480"], capture_output=True)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(b"outside the capture WAV", result.stderr)
                self.assertFalse(self.args.out.exists())

    def test_existing_output_and_oversized_grid(self):
        self.args.out.mkdir()
        with self.assertRaisesRegex(ValueError, "already exists"):
            capture.capture(self.args)
        self.args.hold = 60
        self.args.velocities = ",".join(map(str, range(1,128)))
        with self.assertRaisesRegex(ValueError, "decoded-frame"):
            capture.capture(self.args)


if __name__ == "__main__":
    unittest.main()
