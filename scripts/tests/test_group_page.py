# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The grouped control pages of the skin (`panel.skin_group_pages`, components/sizes.json): a group is a caption, a keyline under it that ends at the right
edge of the group's last control, and its controls. The Env page's bottom row (`envNativeFullFields`) is the first page built this way."""
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO_ROOT))
from components.native.host_params import host_params  # noqa: E402

ENV_HANDLES = host_params.parameters("kEnvView", *(f"kEnvFields + {i}" for i in range(11)))
fixture = (Path(__file__).resolve().parent / "fixtures" / "env_full_fields.json").read_text(encoding="utf-8")
for field, handle in ENV_HANDLES.items():
    fixture = fixture.replace("{" + field + "}", handle)
FIXTURE = json.loads(fixture)
ORDER = ["Env Native Caption 1", "Env Native Rule 1", "Env Native Attack", "Env Native Decay", "Env Native Sustain", "Env Native Release",
         "Env Native Caption 2", "Env Native Rule 2", "Env Native Attack Curve", "Env Native Decay Curve", "Env Native Release Curve",
         "Env Native Caption 3", "Env Native Rule 3", "Env Native Delay", "Env Native Hold", "Env Native Beats", "Env Native Retrig"]


def rect(part):
    return [int(v) for v in part["bounds"]["bounds"].split()]


class GroupPageTest(unittest.TestCase):
    def build(self):
        from components.native.panel import panel
        with tempfile.TemporaryDirectory() as tmp:
            return panel.group_pages(tmp, "defs_env.json")

    def test_env_page_is_the_reviewed_definition(self):
        definitions = self.build()
        self.assertEqual(list(definitions), ["envNativeFullFields"])
        definition = definitions["envNativeFullFields"]
        self.assertEqual({k: v for k, v in definition.items() if k != "componentsData"}, FIXTURE["frame"])
        parts = definition["componentsData"]
        self.assertEqual([p["componentData"]["name"] for p in parts], ORDER)
        for part in parts:
            self.assertEqual(part, FIXTURE["parts"][part["componentData"]["name"]], part["componentData"]["name"])

    def test_other_file_has_no_page(self):
        from components.native.panel import panel
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(panel.group_pages(tmp, "defs_lfo.json"), {})

    def test_header_is_caption_and_rule_to_the_last_control(self):
        from components.native.panel import panel
        caption, rule = panel.group_header_parts("Env Native", 1, "ADSR", 18, 482, caption_y=402, rule_y=432, caption_width=76, gate=ENV_HANDLES["kEnvView"])
        self.assertEqual(caption, FIXTURE["parts"]["Env Native Caption 1"])
        self.assertEqual(rule, FIXTURE["parts"]["Env Native Rule 1"])
        _, wide = panel.group_header_parts("Env Native", 2, "SHAPE", 530, 874, caption_y=402, rule_y=432, caption_width=100, gate=ENV_HANDLES["kEnvView"])
        self.assertEqual(rect(wide), [530, 432, 344, 1])
        self.assertEqual(wide["componentData"]["name"], "Env Native Rule 2")

    def test_rule_ends_at_the_last_control_of_each_group(self):
        parts = {p["componentData"]["name"]: p for p in self.build()["envNativeFullFields"]["componentsData"]}
        for index, last in ((1, "Env Native Release"), (2, "Env Native Release Curve"), (3, "Env Native Retrig")):
            x, _, width, height = rect(parts[f"Env Native Rule {index}"])
            self.assertEqual(x, rect(parts[f"Env Native Caption {index}"])[0])
            group_right = max(rect(parts[name])[0] + rect(parts[name])[2] for name in ORDER[ORDER.index(f"Env Native Rule {index}") + 1:ORDER.index(last) + 1])
            self.assertEqual(x + width, group_right)
            self.assertEqual(height, 1)

    def test_multisample_envelope_uses_the_env_cells_where_the_plugin_expects_them(self):
        """The multisample envelope page is the Env band: the Env dial cell at the Env band's height, and each member where the plugin's cell table has its field."""
        import re
        from components.native.panel import panel
        from components.style import size
        row = size("panel.skin_group_pages")["oscMultiEnvFields"]
        env = size("panel.skin_group_pages")["envNativeFullFields"]
        self.assertEqual((row["caption_y"], row["rule_y"]), (env["caption_y"], env["rule_y"]))
        members = [m for group in row["groups"] for m in group["members"]]
        self.assertEqual({m["type"] for m in members if "caption" in m}, {"envNativeDial"})
        header = (REPO_ROOT / "shell-mpc" / "native_osc_detail.h").read_text(encoding="utf-8")
        body = re.search(r"kEnvelopeCells\[\] = \{(.*?)\};", header, re.S).group(1)
        cells = {int(f): [int(x), int(y), int(w), int(h)] for f, x, y, w, h in re.findall(r"\{ (\d+), (\d+), (\d+), (\d+), (\d+) \}", body)}
        self.assertEqual(cells, {int(m["handle"].rsplit("+", 1)[1]): m["bounds"] for m in members})
        with tempfile.TemporaryDirectory() as tmp:
            self.assertIn("oscMultiEnvFields", panel.group_pages(tmp, "defs_osc.json"))

    def test_table_names_handles_by_symbol(self):
        text = (REPO_ROOT / "components" / "sizes.json").read_text(encoding="utf-8")
        start = text.index('"panel.skin_group_pages"')
        row = text[start:text.index('"file": "defs_env.json"', start) + 4000]
        self.assertIn("kEnvView", row)
        self.assertIn("kEnvFields + 10", row)
        self.assertNotIn("Parameter 37", row)

    def test_skin_is_generated_and_guarded(self):
        check = subprocess.run([sys.executable, "scripts/sync-skin-from-components.py", "--check"], cwd=REPO_ROOT, capture_output=True, text=True)
        self.assertEqual(check.returncode, 0, check.stdout[-2000:])
        hand = subprocess.run([sys.executable, "scripts/skin-shapes.py", "--hand", "--names", "0", "--min", "1"], cwd=REPO_ROOT, capture_output=True, text=True)
        self.assertNotIn("envNativeFullFields", hand.stdout)
        keys = [entry["key"] for entry in json.loads((REPO_ROOT / "skin" / "defs_env.json").read_text(encoding="utf-8"))["componentDefinitions"]["localComponentDefinitions"]]
        for kept in ("envScreen", "envScreenTop", "envHeader"):  # the hand-kept definitions of the file stay beside the generated page
            self.assertIn(kept, keys)
        guard = subprocess.run([sys.executable, "scripts/tests/run_py_test.py", "test_skin_sync.py"], cwd=REPO_ROOT, capture_output=True, text=True)
        self.assertEqual(guard.returncode, 0, (guard.stdout + guard.stderr)[-2000:])


class GroupCardTest(unittest.TestCase):
    """The block pages (Master, Tuning, Voice): a block of `panel.skin_block_cards` with `group` is the header of a control group, the controls keep their places in skin/TUI.json."""

    def caption_style(self):
        from components.native.panel import panel
        return panel.group_header_parts("", 1, "", 0, 0, caption_y=0, rule_y=0, caption_width=0, gate="")[0]["componentData"]["data"]["textStyle"]

    def test_group_card_is_a_caption_and_a_rule_to_the_last_control_of_its_block(self):
        from components.native.panel import panel
        from components.style import size
        rows = {key: row for key, row in size("panel.skin_block_cards").items() if row.get("group")}
        self.assertEqual({row["file"] for row in rows.values()}, {"defs_master.json", "defs_tuning.json", "defs_voice.json"})
        tabs = json.loads((REPO_ROOT / "skin" / "TUI.json").read_text(encoding="utf-8"))["pageData"]["tabs"]
        placed = 0
        for tab in tabs:
            parts = tab["componentDefinition"]["componentsData"]
            for block in parts:
                key = block["componentData"]["type"]
                if key not in rows:
                    continue
                placed += 1
                bx, by, bw, bh = rect(block)
                inside = [rect(p) for p in parts if p is not block and p["componentData"]["type"] != "Image" and bx <= rect(p)[0] and rect(p)[0] + rect(p)[2] <= bx + bw
                          and by < rect(p)[1] and rect(p)[1] + rect(p)[3] <= by + bh]
                with tempfile.TemporaryDirectory() as tmp:
                    caption, rule = panel.block_cards(tmp, rows[key]["file"])[key]["componentsData"]
                self.assertEqual(caption["componentData"]["data"]["textStyle"], self.caption_style(), key)
                self.assertEqual(caption["componentData"]["data"]["text"], rows[key]["title"])
                x, y, width, height = rect(rule)
                self.assertEqual((x, height), (rect(caption)[0], 1), key)
                if key == "masterNativeBlock_tuning":
                    # The centred Tuning controls use their native hit rectangles inside the shared header margins.
                    self.assertEqual(sorted(inside), [[856, 120, 232, 202], [1104, 136, 150, 168]])
                    geometry = size("panel.group_card")
                    self.assertEqual((x, x + width), (geometry["inset"] + geometry["caption_inset"], bw - geometry["inset"]))
                    continue
                self.assertEqual(bx + x + width, max(r[0] + r[2] for r in inside), key)
                self.assertEqual(bx + x, min(r[0] for r in inside) + size("panel.group_card")["caption_inset"], key)
        self.assertEqual(placed, len(rows))

    def test_lfo_group_captions_are_group_captions_with_a_rule_to_the_last_control(self):
        entries = json.loads((REPO_ROOT / "skin" / "defs_lfo.json").read_text(encoding="utf-8"))["componentDefinitions"]["localComponentDefinitions"]
        parts = {p["componentData"]["name"]: p for e in entries if e["key"] == "lfoNativeFullEditor" for p in e["value"]["componentsData"]}
        groups = (("1", "LFO 1 Native Timing Rule", "LFO 1 Native Timing"), ("Mode", "LFO 1 Native Mode Rule", "LFO 1 Native 1-3.11.0"), ("2", "LFO 1 Native Motion Rule", "LFO 1 Native 1-3.19.0"))
        for suffix, rule, control in groups:
            cx, cy, cw, ch = rect(parts[control])
            x, y, width, height = rect(parts[rule])
            self.assertEqual((x + width, height), (cx + cw, 1), rule)
            self.assertLess(y, cy)
            caption = parts[f"LFO 1 Native Group {suffix}"]
            self.assertEqual(caption["bounds"]["additionalInvalidatingHandles"], parts[rule]["bounds"]["additionalInvalidatingHandles"])
            self.assertEqual(caption["componentData"]["data"]["textStyle"], self.caption_style(), suffix)
            self.assertEqual((rect(caption)[0], rect(caption)[1] + 30), (x, y), suffix)
        direction = rect(parts["LFO 1 Native 1-3.16.0"])
        mono = rect(parts["LFO 1 Native 1-3.19.0"])
        self.assertLess(rect(parts["LFO 1 Native Motion Rule"])[1], direction[1])
        self.assertLessEqual(direction[0] + direction[2], mono[0])
        self.assertEqual(parts["LFO 1 Native 1-3.9.0"]["bounds"]["additionalInvalidatingHandles"],
                         parts["LFO 1 Native Timing Rule"]["bounds"]["additionalInvalidatingHandles"])
        self.assertEqual([parts[f"LFO 1 Native Detail AMOUNT{suffix}"]["bounds"]["additionalInvalidatingHandles"][-1].split("/Parameter")[0]
                          for suffix in (" unavailable", "")], ["RangedEnabling/0/2/5", "RangedEnabling/3/4/5"])


if __name__ == "__main__":
    unittest.main()
