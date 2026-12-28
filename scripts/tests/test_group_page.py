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

from components.style import size  # noqa: E402

ENV_PAGE = size("panel.skin_group_pages")["envNativeFullFields"]


def handle(symbol):
    return host_params.parameters(symbol)[symbol]


def order():
    """The part names of the Env page, from its row of `panel.skin_group_pages`."""
    names = []
    for index, group in enumerate(ENV_PAGE["groups"], start=1):
        names += [f"Env Native Caption {index}", f"Env Native Rule {index}"] + [f"Env Native {m['name']}" for m in group["members"]]
    return names


def rect(part):
    return [int(v) for v in part["bounds"]["bounds"].split()]


class GroupPageTest(unittest.TestCase):
    def build(self):
        from components.native.panel import panel
        with tempfile.TemporaryDirectory() as tmp:
            return panel.group_pages(tmp, "defs_env.json")

    def test_env_page_places_the_members_of_the_table(self):
        definitions = self.build()
        self.assertEqual(list(definitions), ["envNativeFullFields"])
        definition = definitions["envNativeFullFields"]
        self.assertTrue(definition["ignoreMousePresses"])
        parts = definition["componentsData"]
        self.assertEqual([p["componentData"]["name"] for p in parts], order())
        parts = {p["componentData"]["name"]: p for p in parts}
        gate = f"IndexedEnabling/1/2/{handle(ENV_PAGE['gate'])}"
        for part in parts.values():
            self.assertEqual(part["bounds"]["additionalInvalidatingHandles"], [gate], part["componentData"]["name"])
        for member in (m for group in ENV_PAGE["groups"] for m in group["members"]):
            part = parts[f"Env Native {member['name']}"]
            self.assertEqual((part["componentData"]["type"], rect(part)), (member["type"], member["bounds"]))
            self.assertEqual(part["bounds"]["acceptsHWFocus"], "Yes")
            data = handle(member["handle"])
            expected = [{"key": "Data", "value": data}]
            if "caption" in member:
                expected.append({"key": "Caption", "value": f"WithName[{member['caption']}]/{data}"})
            self.assertEqual(part["handle remapping"]["map"], expected, member["name"])

    def test_other_file_has_no_page(self):
        from components.native.panel import panel
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(panel.group_pages(tmp, "defs_lfo.json"), {})

    def test_header_is_caption_and_rule_to_the_last_control(self):
        from components.native.panel import panel
        view = handle("kEnvView")
        inset = size("text.label_inset")   # the text of the caption starts on the line
        caption, rule = panel.group_header_parts("Env Native", 1, "ADSR", 18, 482, caption_y=402, rule_y=432, caption_width=76, gate=view)
        self.assertEqual((caption["componentData"]["name"], caption["componentData"]["data"]["text"]), ("Env Native Caption 1", "ADSR"))
        self.assertEqual(rect(caption), [18 - inset, 402, 76 + inset, size("panel.group_caption.height")])
        self.assertEqual(rect(rule), [18, 432, 464, 1])
        _, wide = panel.group_header_parts("Env Native", 2, "SHAPE", 530, 874, caption_y=402, rule_y=432, caption_width=100, gate=view)
        self.assertEqual(rect(wide), [530, 432, 344, 1])
        self.assertEqual(wide["componentData"]["name"], "Env Native Rule 2")

    def test_rule_ends_at_the_last_control_of_each_group(self):
        parts = {p["componentData"]["name"]: p for p in self.build()["envNativeFullFields"]["componentsData"]}
        for index, group in enumerate(ENV_PAGE["groups"], start=1):
            x, _, width, height = rect(parts[f"Env Native Rule {index}"])
            self.assertEqual(x, rect(parts[f"Env Native Caption {index}"])[0] + size("text.label_inset"))
            members = [rect(parts[f"Env Native {m['name']}"]) for m in group["members"]]
            self.assertEqual(x, min(r[0] for r in members))
            self.assertEqual(x + width, max(r[0] + r[2] for r in members))
            self.assertEqual(height, 1)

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

    def test_group_card_is_a_caption_and_a_rule_over_the_controls_of_its_block(self):
        from components.native.focus_stops import focus_order
        from components.native.panel import panel
        rows = {key: row for key, row in size("panel.skin_block_cards").items() if row.get("group")}
        inset = size("text.label_inset")
        # a block higher than its caption holds its controls; a header alone is checked as a definition
        holding = {key for key, row in rows.items() if row["size"][1] > size("panel.group_caption.height") + size("panel.group_card")["rule_y"]}
        for key, row in rows.items():
            with tempfile.TemporaryDirectory() as tmp:
                caption, rule = panel.block_cards(tmp, row["file"])[key]["componentsData"]
            self.assertEqual(caption["componentData"]["data"]["textStyle"], self.caption_style(), key)
            self.assertEqual(caption["componentData"]["data"]["text"], row["title"])
            self.assertEqual(rect(caption)[0] + inset, rect(rule)[0], key)
            self.assertEqual(rect(rule)[2:], [row["size"][0], 1], key)
        containers = []
        for path in sorted((REPO_ROOT / "skin").glob("*.json")):
            if path.name != "TUI.json" and not path.name.startswith("defs_"):
                continue
            data = focus_order.strip_plain(json.loads(path.read_text(encoding="utf-8")))
            containers += [tab["componentDefinition"]["componentsData"] for tab in data.get("pageData", {}).get("tabs", [])]
            containers += [e["value"]["componentsData"] for e in data.get("componentDefinitions", {}).get("localComponentDefinitions", [])]
        placed = set()
        for parts in containers:
            for block in parts:
                key = block["componentData"]["type"]
                if key not in rows:
                    continue
                placed.add(key)
                if key not in holding:
                    continue
                bx, by, bw, bh = rect(block)
                inside = [rect(p) for p in parts if p is not block and p["componentData"]["type"] != "Image" and bx <= rect(p)[0] and rect(p)[0] + rect(p)[2] <= bx + bw
                          and by < rect(p)[1] and rect(p)[1] + rect(p)[3] <= by + bh]
                with self.subTest(block=key, at=(bx, by)):
                    self.assertTrue(inside)
                    # the rule stands on the page grid: its controls start at its left edge or stand in its middle
                    left, right = min(r[0] for r in inside) - bx, bx + bw - max(r[0] + r[2] for r in inside)
                    self.assertTrue(left == 0 or left == right, f"free space left {left}, right {right}")
        self.assertEqual(placed, set(rows))

    def test_lfo_group_captions_are_group_captions_with_a_rule_to_the_last_control(self):
        entries = json.loads((REPO_ROOT / "skin" / "defs_lfo.json").read_text(encoding="utf-8"))["componentDefinitions"]["localComponentDefinitions"]
        parts = {p["componentData"]["name"]: p for e in entries if e["key"] == "lfoNativeFullEditor" for p in e["value"]["componentsData"]}
        groups = (("1", "LFO 1 Native Timing Rule", "LFO 1 Native Timing"), ("Mode", "LFO 1 Native Mode Rule", "LFO 1 Native 1-3.11.0"), ("2", "LFO 1 Native Motion Rule", "LFO 1 Native 1-3.19.0"))
        for suffix, rule, control in groups:
            with self.subTest(group=suffix):
                cx, cy, cw, ch = rect(parts[control])
                x, y, width, height = rect(parts[rule])
                self.assertEqual((x + width, height), (cx + cw, 1), rule)
                self.assertLess(y, cy)
                caption = parts[f"LFO 1 Native Group {suffix}"]
                self.assertEqual(caption["bounds"]["additionalInvalidatingHandles"], parts[rule]["bounds"]["additionalInvalidatingHandles"])
                self.assertEqual(caption["componentData"]["data"]["textStyle"], self.caption_style(), suffix)
                self.assertEqual((rect(caption)[0] + size("text.label_inset"), rect(caption)[1] + size("panel.group_card")["rule_y"]), (x, y), suffix)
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
