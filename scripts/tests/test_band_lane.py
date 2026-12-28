# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""BandLane component: one definition for every lane, counts, handles and the open rectangle agree with the plugin."""
from pathlib import Path
import re
import sys
import tempfile
import unittest

REPO_ROOT = Path(__file__).resolve().parent.parent.parent
for path in (REPO_ROOT, REPO_ROOT / "scripts"):
    if str(path) not in sys.path:
        sys.path.insert(0, str(path))

from components import style
from components.native.band_lane import band_lane as lane

MODEL = (REPO_ROOT / "shell-mpc/overlay/fx_editor_model.h").read_text()
PARAMS = (REPO_ROOT / "shell-mpc/native_ui_params.h").read_text()
BANDS = (REPO_ROOT / "shell-mpc/native_fx_bands.h").read_text()


class TestBandLane(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.definitions = lane.build_band_lane_definition(Path(self.tmp.name))

    def tearDown(self):
        self.tmp.cleanup()

    def test_counts_mirror_the_plugin(self):
        lanes, cards = re.search(r"namespace fxbands\s*\{\s*constexpr int kLanes = (\d+), kCards = (\d+)", PARAMS).groups()
        self.assertEqual((int(lanes), int(cards)), (lane.LANES, lane.CARDS))
        self.assertEqual(int(re.search(r"kStates = (\d+)", BANDS).group(1)), lane.STATES)
        self.assertEqual(int(re.search(r"kIcons = (\d+)", BANDS).group(1)), style.size("fx_chain.icon_frames"))

    def test_lanes_stand_in_the_open_rectangle_of_the_plugin(self):
        x, y, w, h = map(int, re.search(r"bandsRect\(\) noexcept \{ return \{ (\d+), kTabY \+ (\d+), (\d+), (\d+) \}", MODEL).groups())
        for _, bands, index in lane.places():
            left, top, width, height = lane.lane_rect(bands, index)
            self.assertEqual((left, width), (x, w))
            self.assertTrue(y <= top and top + height <= y + h)
        for bands in (2, 3):
            tops = [lane.lane_rect(bands, index)[1] for index in range(bands)]
            self.assertTrue(all(b - a > lane.lane_rect(bands, 0)[3] for a, b in zip(tops, tops[1:])))

    def test_every_key_of_the_definition_is_bound(self):
        maps = [{item["key"]: item["value"] for item in lane.build_band_lane_instance(*place)["handle remapping"]["map"]} for place in lane.places()[:lane.LANES]]
        used = set()
        for child in self.definitions[lane.DEFINITION]["componentsData"]:
            used |= {item["value"] for item in child["handle remapping"]["map"]} | set(child["bounds"].get("additionalInvalidatingHandles", ()))
        self.assertTrue(used <= set(maps[0]), used - set(maps[0]))
        numbers = [{int(n) for value in m.values() for n in re.findall(r"Parameter (\d+)", value)} for m in maps]
        self.assertFalse(numbers[0] & numbers[1] or numbers[1] & numbers[2])


if __name__ == "__main__":
    unittest.main()
