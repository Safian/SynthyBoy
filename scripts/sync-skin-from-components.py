#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Generate the skin definitions and images of the registered components into skin/ (registry: components/native/skin-sync.json).

    python3 scripts/sync-skin-from-components.py            # write: replace the registered definition keys, refresh the images
    python3 scripts/sync-skin-from-components.py --check    # write nothing; unified diff + exit 1 if skin/ differs from the generator output
    python3 scripts/sync-skin-from-components.py --inpage-list-tabs none|2|all --out-dir DIR   # PROBE: a copy of the skin in DIR, the lists in the page (see write_inpage_probe)

Registry entry: {"name", "module", "builders": ["function" or "function:ARG", called as function(skins_dir[, ARG]) -> {definition key: definition dict}, ...], "target": "skin/defs_<family>.json",
"instances": [{"type": <definition key>, "expected": <module function(skin entry, index) -> the entry the component builds>, "in": ["skin/TUI.json"]}]}.
"in" lists the skin files the hand-placed instances live in (read only; default: the target file).
Kind "tabs" ("kind": "tabs", "target": "skin/TUI.json"): the builders return {tabName: tab}; each tab replaces the tab of that name in `pageData.tabs` (order kept, appended when new).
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

REGISTRY = ROOT / "components/native/skin-sync.json"


def _load_formatter():
    spec = importlib.util.spec_from_file_location("skin_format", ROOT / "scripts/skin-format.py")
    module = importlib.util.module_from_spec(spec)
    sys.modules["skin_format"] = module   # components/native/choice_list reads the template store with this very module (one `Obj` class)
    spec.loader.exec_module(module)
    return module


FORMAT = _load_formatter()
Obj = FORMAT.Obj


def to_obj(value):
    """dict -> Obj (ordered pair list) recursively, the shape skin-format.py dumps."""
    if isinstance(value, dict):
        return Obj((key, to_obj(item)) for key, item in value.items())
    if isinstance(value, (list, tuple)):
        return [to_obj(item) for item in value]
    return value


def text_of(value, indent=0):
    out = []
    FORMAT.dump(value, indent, out)
    return "".join(out)


def load_skin(path):
    return FORMAT.loads(Path(path).read_text(encoding="utf-8"))


def get(obj, key):
    return next(value for k, value in obj if k == key)


def definitions_list(data):
    return get(get(data, "componentDefinitions"), "localComponentDefinitions")


def build(entry, out_dir):
    """Run the component's builders into `out_dir`; returns {definition key: Obj}."""
    module = importlib.import_module(entry["module"])
    built = {}
    for spec in entry["builders"]:
        name, _, argument = spec.partition(":")   # "builder:defs_x.json" calls builder(out_dir, "defs_x.json"): one table-driven builder serves every skin file
        for key, definition in getattr(module, name)(out_dir, *([argument] if argument else [])).items():
            if key in built:
                raise SystemExit(f"sync-skin: {entry['name']}: definition key {key} built twice")
            built[key] = to_obj(definition)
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
    merged = registry.get("merged_definitions", {})
    owner = {}   # a generated definition lives in ONE file: the registered target; a stray copy of its key in another file is deleted
    for entry, _, built, _ in generated(registry, tmp):
        for key in built:
            owner.setdefault(key, skin_dir / Path(entry["target"]).name)
    for path in sorted(skin_dir.glob("*.json")):
        if path not in targets:
            targets[path] = (path.read_text(encoding="utf-8"), load_skin(path))
        merge_definitions(targets[path][1], merged, {key for key, target in owner.items() if target != path})   # byte-equal duplicates: dropped definitions go, their instances point at the kept one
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


INPAGE_TABS = {"2": ("Play", "LFO 1")}   # the tabs of `--inpage-list-tabs 2`; "all" is every tab


def strip_show_overlay(node):
    """Deletes the `Show Overlay -> nativeListOverlay` actions (the host popup openers) everywhere below `node`; returns how many."""
    removed = 0
    if isinstance(node, Obj):
        for index, (key, value) in enumerate(node):
            if key == "actions" and isinstance(value, list):
                kept = [item for item in value if not (isinstance(item, Obj) and dict(item).get("handler") == "Show Overlay" and dict(item).get("additionalData") == "nativeListOverlay")]
                removed += len(value) - len(kept)
                node[index] = (key, kept)
        for _, value in node:
            removed += strip_show_overlay(value)
    elif isinstance(node, list):
        for value in node:
            removed += strip_show_overlay(value)
    return removed


def write_inpage_probe(skin_dir, out_dir, mode, top=None, gated=True, gate_index=1):
    """PROBE: copies `skin_dir` to `out_dir` (must not exist) and, for `mode` 2 or all, turns every list into a part of the page: the `Show Overlay` actions of the openers are deleted (the
    `ListOpen` Button alone opens the list), `nativeListOverlay` is replaced by `nativeListPanel` (components/native/choice_list: the same drawer, no MenuOverlay, "List Close" scrim, "List Title"),
    and a panel instance, gated on "Choice List Open", is the LAST component of the chosen tabs (`2`: Play and LFO 1, `all`: every tab). `none` leaves the copy equal to `skin_dir`.
    Returns the number of tabs that got the panel."""
    skin_dir, out_dir = Path(skin_dir), Path(out_dir)
    if out_dir.exists():
        raise SystemExit(f"sync-skin: {out_dir} exists; the probe skin goes into a new directory")
    shutil.copytree(skin_dir, out_dir)
    if mode == "none":
        return 0
    module = importlib.import_module("components.native.choice_list.choice_list")
    panel, instance = to_obj(module.build_inpage_panel_definition()), to_obj(module.inpage_panel_instance (top, gated, gate_index))
    registry = json.loads(REGISTRY.read_text(encoding="utf-8"))
    target = Path(next(entry["target"] for entry in registry["components"] if entry["name"] == "choice_list")).name
    placed = 0
    for path in sorted(out_dir.glob("*.json")):
        before = path.read_text(encoding="utf-8")
        data = load_skin(path)
        strip_show_overlay(data)
        if "componentDefinitions" in dict(data):   # a definitions file
            items = definitions_list(data)
            items[:] = [item for item in items if get(item, "key") != module.BASE_POPUP]
            if path.name == target:
                apply_definitions(data, {module.INPAGE_PANEL: panel})
        if path.name == "TUI.json":
            strings = get(get(data, "pageData"), "replacementStrings")   # the popup handle names 3 choices: the host would quantise "Choice List Open" to 3 steps, not to the 2 of the panel gate
            strings[:] = [item for item in strings if get(item, "key") != module._inpage_handles()['open']]
            wanted = INPAGE_TABS.get(mode)
            for tab in get(get(data, "pageData"), "tabs"):
                if wanted is None or str(get(tab, "tabName")) in wanted:
                    get(get(tab, "componentDefinition"), "componentsData").append(copy.deepcopy(instance))
                    placed += 1
        after = text_of(data) + "\n"
        if after != before:
            path.write_text(after, encoding="utf-8")
            FORMAT.format_file(path)
    return placed


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--check", action="store_true", help="write nothing; exit 1 with a diff if skin/ differs from the generator output")
    parser.add_argument("--skin-dir", default=str(ROOT / "skin"), help="skin directory (default: the repo's skin/)")
    parser.add_argument("--inpage-list-tabs", choices=("none", "2", "all"), help="PROBE: write a copy of --skin-dir into --out-dir with the lists in the page (none: unchanged copy; 2: Play and LFO 1; all: every tab)")
    parser.add_argument("--inpage-panel-top", type=int, help="DEBUG: the y of the panel instance in the tab (default: the tab offset)")
    parser.add_argument("--inpage-gate-index", type=int, default=1, help="DEBUG: the step of IndexedEnabling/<i>/2 that shows the panel (0: shown while the list is CLOSED)")
    parser.add_argument("--inpage-ungated", action="store_true", help="DEBUG: the panel instance is always shown (what does the host draw at all)")
    parser.add_argument("--out-dir", help="the new directory of the probe skin (with --inpage-list-tabs)")
    args = parser.parse_args()
    if args.inpage_list_tabs:
        if not args.out_dir:
            parser.error("--inpage-list-tabs needs --out-dir")
        placed = write_inpage_probe(args.skin_dir, args.out_dir, args.inpage_list_tabs, args.inpage_panel_top, not args.inpage_ungated, args.inpage_gate_index)
        print(f"sync-skin: probe skin {args.inpage_list_tabs} in {args.out_dir}: nativeListPanel on {placed} tabs")
        return 0
    with tempfile.TemporaryDirectory() as tmp:
        code, out, err = run(args.skin_dir, args.check, tmp)
    sys.stdout.write(out)
    sys.stderr.write(err)
    return code


if __name__ == "__main__":
    sys.exit(main())
