#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Generate the skin definitions and images of the registered components into skin/ (registry: components/native/skin-sync.json).

    python3 scripts/sync-skin-from-components.py            # write: replace the registered definition keys, refresh the images
    python3 scripts/sync-skin-from-components.py --check    # write nothing; unified diff + exit 1 if skin/ differs from the generator output

Registry entry: {"name", "module", "builders": ["function" or "function:ARG", called as function(skins_dir[, ARG]) -> {definition key: definition dict}, ...], "target": "skin/defs_<family>.json",
"instances": [{"type": <definition key>, "expected": <module function(skin entry, index) -> the entry the component builds>, "in": ["skin/TUI.json"]}]}.
"in" lists the skin files the hand-placed instances live in (read only; default: the target file).
Kind "tabs" ("kind": "tabs", "target": "skin/TUI.json"): the builders return {tabName: tab}; each tab replaces the tab of that name in `pageData.tabs` (order kept, appended when new).
Registry key "gate_strings" ({"gate": "function", "strings": "function", "in": "skin/TUI.json"}): sets the `replacementStrings` entry of the key `gate()` returns to the value `strings()` returns (the popup gate of `components/native/choice_list`).
Registry key "opener_definitions" ({"keys": [definition key, ...], "actions": "function"}): hand-kept definitions (nobody generates them) that open a list: their `actions` are set to what the component
function `actions(definition as plain JSON)` returns, in whichever skin file they live.
Last, over the whole skin: the stops of the hardware cursor (components/native/focus_stops/focus_stops.py), the dimmed twins of the controls without effect (components/native/ignored/ignored.py), the Q-Link banks (components/native/qlink/qlink.py): the bank areas of every tab and the action that chooses the bank of a touched cell, and the containers of the stops, spread over the page so the cursor goes in rows (components/native/focus_stops/focus_order.py).
Builders write their pictures into the `skins_dir` they get; only pictures whose pixels differ are copied into skin/.
Only the registered keys of `componentDefinitions.localComponentDefinitions` are replaced (same list position, appended when new); the file is
dumped with skin-format.py's own formatter, so every other byte stays. Instances placed by hand inside larger definitions are only checked.
"""
import argparse
import copy
import difflib
import importlib
import importlib.util
import json
import shutil
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
for path in (ROOT, ROOT / "scripts"):
    if str(path) not in sys.path:
        sys.path.insert(0, str(path))

from components.native import choice_strings  # noqa: E402
from components.native.focus_stops import focus_order, focus_stops  # noqa: E402
from components.native.ignored import ignored  # noqa: E402
from components.native.qlink import qlink  # noqa: E402

REGISTRY = ROOT / "components/native/skin-sync.json"


def _load_formatter():
    spec = importlib.util.spec_from_file_location("skin_format", ROOT / "scripts/skin-format.py")
    module = importlib.util.module_from_spec(spec)
    sys.modules["skin_format"] = module   # components/native/choice_list reads the template store with this very module (one `Obj` class)
    spec.loader.exec_module(module)
    return module


FORMAT = _load_formatter()
Obj = FORMAT.Obj


LABEL_KEY_ORDER = ("version", "textStyle", "type", "handleName", "text")   # SDK ui-reference 6.3 "Key order"; 1.9: the documented order is the safest one for the parser


def to_obj(value):
    """dict -> Obj (ordered pair list) recursively, the shape skin-format.py dumps. The data of a Label is written in the key order of the SDK."""
    if isinstance(value, dict):
        component = value.get("componentData")
        if isinstance(component, dict) and component.get("type") == "Label" and isinstance(component.get("data"), dict):
            data = component["data"]
            ordered = {key: data[key] for key in LABEL_KEY_ORDER if key in data}
            ordered.update({key: item for key, item in data.items() if key not in ordered})
            value = {**value, "componentData": {**component, "data": ordered}}
        return Obj((key, to_obj(item)) for key, item in value.items())
    if isinstance(value, (list, tuple)):
        return [to_obj(item) for item in value]
    return value


def text_of(value, indent=0):
    out = []
    FORMAT.dump(value, indent, out)
    return "".join(out)


def load_skin(path):
    """A skin file without the Q-Link banks, the dimmed twins and the wrappers of single buttons (components/native/qlink, ignored and focus_stops write them after everything else)."""
    path = Path(path)
    wrappers = focus_stops.wrappers_of(FORMAT.loads((path.parent / focus_stops.DEFINITIONS).read_text(encoding="utf-8")))
    return focus_stops.strip(ignored.strip(qlink.strip(focus_order.strip(FORMAT.loads(path.read_text(encoding="utf-8"))))), wrappers)


def get(obj, key):
    return next(value for k, value in obj if k == key)


def definitions_list(data):
    return get(get(data, "componentDefinitions"), "localComponentDefinitions")


def with_dial_focus_rings(definition):
    from components.native.level.level import with_dial_focus_rings as rings
    return rings(definition)


def build(entry, out_dir):
    """Run the component's builders into `out_dir`; returns {definition key: Obj}."""
    module = importlib.import_module(entry["module"])
    built = {}
    for spec in entry["builders"]:
        name, _, argument = spec.partition(":")   # "builder:defs_x.json" calls builder(out_dir, "defs_x.json"): one table-driven builder serves every skin file
        for key, definition in getattr(module, name)(out_dir, *([argument] if argument else [])).items():
            if key in built:
                raise SystemExit(f"sync-skin: {entry['name']}: definition key {key} built twice")
            built[key] = to_obj(with_dial_focus_rings(definition))
    return module, built


def apply_definitions(data, built):
    items = definitions_list(data)
    for key, definition in built.items():
        for item in items:
            if get(item, "key") == key:
                for index, (k, _) in enumerate(item):
                    if k == "value":
                        item[index] = ("value", definition)
                break
        else:
            items.append(Obj([("key", key), ("value", definition)]))


def apply_tabs(data, built):
    """Registry kind "tabs": replace the tab with the same `tabName` in `pageData.tabs` (same list position, appended when new)."""
    tabs = get(get(data, "pageData"), "tabs")
    for name, tab in built.items():
        for index, existing in enumerate(tabs):
            if str(get(existing, "tabName")) == name:
                tabs[index] = tab
                break
        else:
            tabs.append(tab)


def merge_definitions(node, merged, stray=frozenset()):
    """Registry `merged_definitions` {dropped key: kept key}: delete the dropped local definitions (and the `stray` keys: generated elsewhere) and re-point every component of such a type (`componentData.type`) at the kept one."""
    if isinstance(node, Obj):
        for index, (key, value) in enumerate(node):
            if key == "localComponentDefinitions" and isinstance(value, list):
                node[index] = (key, [item for item in value if get(item, "key") not in merged and get(item, "key") not in stray])
            elif key == "type" and isinstance(value, str) and value in merged:
                node[index] = (key, merged[value])
        for _, value in node:
            merge_definitions(value, merged, stray)
    elif isinstance(node, list):
        for value in node:
            merge_definitions(value, merged, stray)


def find_instances(node, type_name, found):
    if isinstance(node, Obj):
        pairs = dict(node)
        data = pairs.get("componentData")
        if isinstance(data, Obj) and dict(data).get("type") == type_name and "handle remapping" in pairs:
            found.append(node)
        for _, value in node:
            find_instances(value, type_name, found)
    elif isinstance(node, list):
        for value in node:
            find_instances(value, type_name, found)
    return found


def check_instances(entry, module, data, skin_dir):
    problems = []
    for spec in entry.get("instances", []):
        found = []
        for name in spec.get("in", ()):
            find_instances(load_skin(skin_dir / Path(name).name), spec["type"], found)
        if "in" not in spec:
            find_instances(data, spec["type"], found)
        for index, instance in enumerate(found):
            expected = text_of(to_obj(getattr(module, spec["expected"])(json.loads(text_of(instance), object_pairs_hook=dict), index)))
            actual = text_of(instance)
            if expected != actual:
                name = dict(dict(instance)["componentData"]).get("name")
                problems.append("".join(difflib.unified_diff(actual.splitlines(True), expected.splitlines(True),
                                                             f"skin instance {name}", f"{entry['name']} expected", n=2)))
    return problems


def same_pixels(left, right):
    from PIL import Image
    a, b = Image.open(left).convert("RGBA"), Image.open(right).convert("RGBA")
    return a.size == b.size and a.tobytes() == b.tobytes()


_GENERATED = {}


def generated(registry, tmp):
    """[(entry, module, built definitions, picture directory)] of every component with builders. The generator output does not depend on skin/, so one process
    generates it once (the tests call `run` for many mutated skin copies); `tmp` keeps the pictures."""
    if "components" not in _GENERATED:
        result = []
        for entry in registry["components"]:
            out = Path(tmp) / entry["name"]
            out.mkdir()
            if entry.get("builders"):
                module, built = build(entry, out)
                result.append((entry, module, built, out))
        _GENERATED["components"] = result
    return _GENERATED["components"]


def run(skin_dir, check, tmp):
    """Sync (or, with `check`, only compare) `skin_dir` with the generator output; returns (exit code, stdout text, stderr text)."""
    skin_dir = Path(skin_dir)
    registry = json.loads(REGISTRY.read_text(encoding="utf-8"))
    problems, targets, wrote = [], {}, []
    for entry, module, built, out in generated(registry, tmp):
        target = skin_dir / Path(entry["target"]).name
        if target not in targets:
            targets[target] = (target.read_text(encoding="utf-8"), load_skin(target))
        data = targets[target][1]
        (apply_tabs if entry.get("kind") == "tabs" else apply_definitions)(data, {key: copy.deepcopy(value) for key, value in built.items()})
        if entry.get("kind") == "tabs":
            # The Play tab is hand placed except for the source-bound oscillator panel.
            play = next(tab for tab in get(get(data, "pageData"), "tabs") if get(tab, "tabName") == "Play")
            parts = get(get(play, "componentDefinition"), "componentsData")
            old = [i for i, part in enumerate(parts) if get(get(part, "componentData"), "name").startswith("Play Native OSC ")]
            if not old or old != list(range(old[0], old[-1] + 1)):
                raise ValueError("Expected a contiguous Play oscillator panel")
            parts[old[0]:old[-1] + 1] = [to_obj(part) for part in module.play_osc_controls()]
            # The Mod tab is hand placed except for the page of one slot.
            mod = next(tab for tab in get(get(data, "pageData"), "tabs") if get(tab, "tabName") == "Mod")
            parts = get(get(mod, "componentDefinition"), "componentsData")
            old = [i for i, part in enumerate(parts) if get(get(part, "componentData"), "name").startswith(module.MOD_SLOT_PREFIX)]
            if not old or old != list(range(old[0], old[-1] + 1)):
                raise ValueError("Expected a contiguous modulation slot page")
            parts[old[0]:old[-1] + 1] = [to_obj(part) for part in module.mod_slot_controls()]
        problems += check_instances(entry, module, data, skin_dir)
        for image in sorted(out.glob("*.png")):
            current = skin_dir / image.name
            if current.exists() and same_pixels(image, current):
                continue
            if check:
                problems.append(f"{entry['name']}: picture {image.name} {'differs from' if current.exists() else 'is missing in'} {skin_dir}\n")
            else:
                shutil.copyfile(image, current)
                wrote.append(image.name)
    tui_target = skin_dir / "TUI.json"
    if tui_target not in targets:
        targets[tui_target] = (tui_target.read_text(encoding="utf-8"), load_skin(tui_target))
    apply_choice_strings(targets[tui_target][1])
    for entry, module, _, _ in generated(registry, tmp):
        if "gate_strings" in entry:
            target = skin_dir / Path(entry["gate_strings"]["in"]).name
            if target not in targets:
                targets[target] = (target.read_text(encoding="utf-8"), load_skin(target))
            apply_gate_strings(entry, module, targets[target][1])
    tui_target = skin_dir / "TUI.json"
    if tui_target not in targets:
        targets[tui_target] = (tui_target.read_text(encoding="utf-8"), load_skin(tui_target))
    apply_choice_strings(targets[tui_target][1])
    for entry, module, _, _ in generated(registry, tmp):
        if "opener_definitions" in entry:
            for path in sorted(skin_dir.glob("defs_*.json")):
                if path not in targets:
                    targets[path] = (path.read_text(encoding="utf-8"), load_skin(path))
                set_opener_definitions(targets[path][1], entry["opener_definitions"], getattr(module, entry["opener_definitions"]["definition"]))
    merged = registry.get("merged_definitions", {})
    owner = {}   # a generated definition lives in ONE file: the registered target; a stray copy of its key in another file is deleted
    for entry, _, built, _ in generated(registry, tmp):
        for key in built:
            owner.setdefault(key, skin_dir / Path(entry["target"]).name)
    for path in sorted(skin_dir.glob("*.json")):
        if path not in targets:
            targets[path] = (path.read_text(encoding="utf-8"), load_skin(path))
        merge_definitions(targets[path][1], merged, {key for key, target in owner.items() if target != path})   # byte-equal duplicates: dropped definitions go, their instances point at the kept one
    files = {target.name: data for target, (_, data) in targets.items()}
    focus_stops.apply(files, to_obj, skin_dir)
    ignored.apply(files, to_obj)
    qlink.apply(files, to_obj)
    focus_order.apply(files, to_obj)
    for target, (before, data) in targets.items():
        after = text_of(data) + "\n"
        if after == before:
            continue
        if check:
            problems.insert(0, "".join(difflib.unified_diff(before.splitlines(True), after.splitlines(True), f"{target.name} (skin)", f"{target.name} (generated)")))
        else:
            target.write_text(after, encoding="utf-8")
            FORMAT.format_file(target)
            wrote.append(target.name)
    if check:
        if problems:
            return 1, "\n".join(problems), "sync-skin: skin differs from the component generators; run python3 scripts/sync-skin-from-components.py\n"
        return 0, "sync-skin: skin matches the generators\n", ""
    return 0, "sync-skin: wrote " + (", ".join(wrote) if wrote else "nothing (already in sync)") + "\n", ""



def set_opener_definitions(data, spec, definition_of):
    """Registry key `opener_definitions`: the `actions` and parts of the listed hand-kept definitions of `data`."""
    for item in definitions_list(data):
        if get(item, "key") in spec["keys"]:
            value = get(item, "value")
            value[:] = to_obj(definition_of(json.loads(text_of(value), object_pairs_hook=dict)))


def apply_choice_strings(data):
    """Sync mirrored choice-list replacementStrings in TUI.json from C++ single sources."""
    strings = get(get(data, "pageData"), "replacementStrings")
    expected = choice_strings.expected_replacement_strings()
    by_key = {get(item, "key"): item for item in strings}
    for key, value in expected.items():
        if key in by_key:
            get(by_key[key], "value")[:] = value
        else:
            strings.append(to_obj({"key": key, "value": value}))


def apply_gate_strings(entry, module, data):
    """Registry key `gate_strings`: sets the `replacementStrings` entry of the popup gate handle."""
    spec = entry["gate_strings"]
    page = get(data, "pageData")
    gate = getattr(module, spec["gate"])()
    value = getattr(module, spec["strings"])()
    strings = get(page, "replacementStrings")
    strings[:] = [item for item in strings if get(item, "key") != gate]
    if value is not None:
        strings.insert(0, to_obj({"key": gate, "value": value}))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--check", action="store_true", help="write nothing; exit 1 with a diff if skin/ differs from the generator output")
    parser.add_argument("--skin-dir", default=str(ROOT / "skin"), help="skin directory (default: the repo's skin/)")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        code, out, err = run(args.skin_dir, args.check, tmp)
    sys.stdout.write(out)
    sys.stderr.write(err)
    return code


if __name__ == "__main__":
    sys.exit(main())
