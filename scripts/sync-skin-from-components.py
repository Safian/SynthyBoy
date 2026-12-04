#!/usr/bin/env python3
"""Generate the skin definitions and images of the registered components into skin/ (registry: components/native/skin-sync.json).

    python3 scripts/sync-skin-from-components.py            # write: replace the registered definition keys, refresh the images
    python3 scripts/sync-skin-from-components.py --check    # write nothing; unified diff + exit 1 if skin/ differs from the generator output

Registry entry: {"name", "module", "builders": [function(skins_dir) -> {definition key: definition dict}, ...], "target": "skin/defs_<family>.json",
"instances": [{"type": <definition key>, "expected": <module function(skin entry, index) -> the entry the component builds>, "in": ["skin/TUI.json"]}]}.
"in" lists the skin files the hand-placed instances live in (read only; default: the target file).
Builders write their pictures into the `skins_dir` they get; only pictures whose pixels differ are copied into skin/.
Optional "transform": "<module function>(files, built)": runs once after every component was applied, on ALL skin/*.json files ({file name: data}; `built`: every builder's
definitions); "templates": "<module function>() -> keys" lists the builder definitions that are not written into the skin (the transform clones them); used by
choice_list (one popup per title, the openers retyped). Only the registered keys of `componentDefinitions.localComponentDefinitions` are replaced (same list position, appended when new); the file is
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
    for name in entry["builders"]:
        for key, definition in getattr(module, name)(out_dir).items():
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
    # definitions that exist only to be copied (components/native/choice_list/templates.json) are not written into the skin: the transform clones them from the builders
    skip = set()
    for entry in registry["components"]:
        if "templates" in entry:
            skip |= set(getattr(importlib.import_module(entry["module"]), entry["templates"])())
    all_built = {}
    for entry, module, built, out in generated(registry, tmp):
        target = skin_dir / Path(entry["target"]).name
        if target not in targets:
            targets[target] = (target.read_text(encoding="utf-8"), load_skin(target))
        data = targets[target][1]
        all_built.update(built)
        apply_definitions(data, {key: copy.deepcopy(value) for key, value in built.items() if key not in skip})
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
    for entry in registry["components"]:
        if "transform" not in entry:
            continue
        for path in sorted(skin_dir.glob("*.json")):
            if path.name != "Q-Links.json" and path not in targets:
                targets[path] = (path.read_text(encoding="utf-8"), load_skin(path))
        getattr(importlib.import_module(entry["module"]), entry["transform"])({path.name: pair[1] for path, pair in targets.items()}, copy.deepcopy(all_built))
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
