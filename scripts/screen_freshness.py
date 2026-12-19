#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Check hardware photos against the visible UI inputs that changed since --base."""

import argparse
from contextlib import contextmanager, nullcontext
from fnmatch import fnmatchcase
import hashlib
import io
import json
from pathlib import Path
import re
import subprocess
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[1]
CATALOG = "scripts/screen-catalog.json"
PACKAGE_PROOF = "Content/screen-photo-build.json"
SKIN_ARCHIVES = "mpc-package/skins/"
IMAGE_DIR = "docs/screens/"
CAPTURE_VERSION = 1

# Runtime files specific to one family. Shared renderer, input, and native
# binding code reaches every screen unless its ownership is declared here.
FAMILIES = {
    "play": ("Play",),
    "osc": ("Osc [A-D]", "Noise", "Play"),
    "wavetable": ("Osc [A-D]", "Play"),
    "env": ("Env *", "Play"),
    "lfo": ("LFO *", "RND *", "Play"),
    "shape": ("LFO *", "RND *", "Play"),
    "fx": ("FX",),
    "filter": ("Filter *", "Note", "Velo"),
    "mod": ("Mod",),
    "macro": ("Macros",),
    "mixer": ("Mix",),
    "master": ("Master", "Tuning"),
    "tuning": ("Tuning",),
    "voice": ("Voice",),
}

def digest(data):
    return hashlib.sha256(data).hexdigest()


def json_bytes(value):
    return (json.dumps(value, sort_keys=True, ensure_ascii=False, separators=(",", ":")) + "\n").encode()


def git(*args):
    return subprocess.check_output(["git", "-C", str(ROOT), *args], stderr=subprocess.DEVNULL)


class Snapshot:
    """Read the real checkout or a Git tree without changing the index."""

    def __init__(self, process, entries):
        self.process = process
        self.entries = entries
        self.cache = {}

    def read(self, path):
        if path not in self.entries:
            return None
        if path not in self.cache:
            if self.process is None:
                file = ROOT / path
                self.cache[path] = file.read_bytes() if file.is_file() else None
            else:
                self.process.stdin.write(self.entries[path] + b"\n")
                self.process.stdin.flush()
                header = self.process.stdout.readline().split()
                if len(header) != 3 or header[1] != b"blob":
                    raise ValueError(f"Cannot read Git blob for {path}")
                count = int(header[2])
                self.cache[path] = self.process.stdout.read(count)
                if self.process.stdout.read(1) != b"\n":
                    raise ValueError(f"Incomplete Git blob for {path}")
        return self.cache[path]


@contextmanager
def snapshot(rev=None):
    if rev is None:
        files = git("ls-files", "-z", "--cached", "--others", "--exclude-standard")
        yield Snapshot(None, {p.decode(): None for p in files.split(b"\0") if p})
    else:
        entries = {}
        for record in git("ls-tree", "-r", "-z", rev).split(b"\0"):
            if record:
                info, name = record.split(b"\t", 1)
                _, kind, oid = info.split()
                if kind == b"blob":
                    entries[name.decode()] = oid
        with subprocess.Popen(["git", "-C", str(ROOT), "cat-file", "--batch"],
                              stdin=subprocess.PIPE, stdout=subprocess.PIPE) as process:
            try:
                yield Snapshot(process, entries)
            finally:
                process.stdin.close()


def read_catalog():
    return json.loads((ROOT / CATALOG).read_text(encoding="utf-8"))


def strings(value):
    if isinstance(value, str):
        yield value
    elif isinstance(value, dict):
        for item in value.values():
            yield from strings(item)
    elif isinstance(value, list):
        for item in value:
            yield from strings(item)


def optional_json(data):
    return json.loads(data) if data else {}


class Skin:
    """Fingerprint one tab family and the definitions, assets and mappings it uses."""

    def __init__(self, read, names):
        self.read = read
        self.names = names
        self.page = optional_json(read("TUI.json")).get("pageData", {})
        self.qlinks = optional_json(read("Q-Links.json"))
        self.tabs = self.page.get("tabs", [])
        self.definitions = {}
        self.asset_hashes = {}
        self.load_definitions(self.page.get("componentDefinitions", {}), set())

    def load_definitions(self, section, seen):
        for path in section.get("importFiles", []):
            if path in seen:
                continue
            seen.add(path)
            imported = optional_json(self.read(path))
            self.load_definitions(imported.get("componentDefinitions", imported), seen)
        self.definitions.update((row["key"], row["value"]) for row in section.get("localComponentDefinitions", []))

    def fingerprint(self, pattern):
        tabs = [tab for tab in self.tabs if fnmatchcase(tab.get("tabName", ""), pattern)]
        queue = list(strings(tabs))
        definitions = {}
        assets = {}
        seen = set()
        while queue:
            value = queue.pop()
            if value in seen:
                continue
            seen.add(value)
            if value in self.definitions:
                definitions[value] = self.definitions[value]
                queue.extend(strings(definitions[value]))
            if value in self.names and not value.endswith(".json"):
                if value not in self.asset_hashes:
                    data = self.read(value)
                    self.asset_hashes[value] = digest(data) if data is not None else None
                assets[value] = self.asset_hashes[value]
        keys = {(tab.get("fnKeyIndex", 0) + 1, tab.get("fnKeySubIndex", 0) + 1) for tab in tabs}
        mappings = self.qlinks.get("Screen Mode Q-Links", {})
        return {
            "page": {k: v for k, v in self.page.items() if k not in ("tabs", "componentDefinitions", "replacementStrings")},
            "tabs": tabs,
            "definitions": definitions,
            "assets": assets,
            "strings": [row for row in self.page.get("replacementStrings", []) if row["key"] in seen],
            "qlinks": [row for row in mappings.get("map", []) if (row.get("Tab"), row.get("SubTab")) in keys],
            "program_qlinks": self.qlinks.get("Program Mode Q-Links"),
        }


def source_family(path):
    if path in ("components/colors.json", "components/sizes.json", "core/src/param_table.cpp",
                "core/src/params.cpp", "core/include/synthyboy/params.h"):
        return ("*",)
    if path in ("core/include/synthyboy/env_display.h", "core/src/env_display.cpp"):
        return FAMILIES["env"]
    if path in ("core/include/synthyboy/lfo_display.h", "core/src/lfo_display.cpp"):
        return FAMILIES["lfo"]
    if path.startswith(("shell-mpc/native_targets", "shell-mpc/overlay/native_mod_targets")):
        return ("Env *", "LFO *", "RND *", "Filter *", "Note", "Velo", "Mod", "Macros")
    item = Path(path)
    if item.suffix not in (".h", ".hpp", ".cpp", ".c", ".inc", ".json", ".ttf", ".glsl", ".vert", ".frag"):
        return ()
    if "/tests/" in path:
        return ()
    if path.startswith("shell-mpc/overlay/gpu/"):
        return ()   # the renderer infrastructure (protocol, scene builder, cell hash) reaches every screen alike: a change there renews no photo by itself
    if not (path.startswith(("shell-mpc/ui/", "shell-mpc/overlay/", "shell-mpc/native_"))
            or item.name in ("synthyboy_mpc.cpp", "host_param_map.h", "play_params.h") and path.startswith("shell-mpc/")):
        return ()
    name = item.stem.removeprefix("native_")
    for prefix, patterns in FAMILIES.items():
        if re.match(rf"{prefix}(?:_|$)", name):
            return patterns
    return ("*",)


def fingerprints(tree, rows):
    names = {path[5:] for path in tree.entries if path.startswith("skin/")}
    native = Skin(lambda path: tree.read("skin/" + path), names)
    files = []
    for path in sorted(tree.entries):
        if families := source_family(path):
            if (data := tree.read(path)) is not None:
                files.append((path, families, digest(json_bytes(json.loads(data)) if path.endswith(".json") else data)))
    selected = (tree.read(SKIN_ARCHIVES + "active-skin.txt") or b"").decode().strip()
    archive_data = tree.read(SKIN_ARCHIVES + selected) if selected else None
    with (zipfile.ZipFile(io.BytesIO(archive_data)) if archive_data else nullcontext()) as archive:
        themed = None
        if archive is not None:
            prefix = "Plugin Skins/"
            names = set(archive.namelist())
            def read_archive(path):
                member = prefix + path
                return archive.read(member) if member in names else None
            themed = Skin(read_archive, {path[len(prefix):] for path in names if path.startswith(prefix)})
            tokens = [digest(json_bytes(json.loads(archive.read(path)))) for path in ("colors.json", "sizes.json") if path in names]
        output = {}
        computed = {}
        for row in rows:
            pattern = row["skin_tabs"]
            if pattern not in computed:
                tab_names = {tab["tabName"] for tab in native.tabs if fnmatchcase(tab["tabName"], pattern)}
                scoped = {"native": native.fingerprint(pattern),
                          "runtime": {path: hash_ for path, families, hash_ in files
                                      if any(fnmatchcase(tab, family) for family in families for tab in tab_names)}}
                if themed:
                    scoped["theme"] = (selected, tokens, themed.fingerprint(pattern))
                computed[pattern] = digest(json_bytes(scoped))
            output[row["name"]] = computed[pattern]
        return output


def default_base():
    head = git("rev-parse", "HEAD").decode().strip()
    for ref in ("origin/develop", "origin/main", "develop", "main"):
        try:
            base = git("merge-base", "HEAD", ref).decode().strip()
        except subprocess.CalledProcessError:
            continue
        if base != head:
            return base
        break
    try:
        return git("rev-parse", "--verify", "HEAD^").decode().strip()
    except subprocess.CalledProcessError:
        # A fresh public snapshot has no previous layout.
        return "HEAD"


def unlisted_tabs(previous, current, rows):
    def tabs(tree):
        page = optional_json(tree.read("skin/TUI.json")).get("pageData", {})
        return {tab["tabName"]: tab for tab in page.get("tabs", [])}
    before = tabs(previous)
    patterns = [row["skin_tabs"] for row in rows]
    return sorted(name for name, tab in tabs(current).items()
                  if tab != before.get(name) and not any(fnmatchcase(name, pattern) for pattern in patterns))


def sha256_field(capture, field):
    return isinstance(value := capture.get(field), str) and re.fullmatch(r"[a-f0-9]{64}", value) is not None


def verified_capture(row, ui, photo):
    capture = row.get("capture", {})
    return (row.get("pending") is not True and isinstance(capture, dict) and capture.get("version") == CAPTURE_VERSION
            and capture.get("device") in ("k61", "xl")
            and capture.get("screen") == row.get("name")
            and capture.get("view") == row.get("capture_view")
            and capture.get("page_top") == row.get("page_top", 0)
            and capture.get("list_open", False) == row.get("list_open", False)
            and capture.get("status_is", {}) == row.get("status_is", {})
            and sha256_field(capture, "package_sha256")
            and isinstance(capture.get("receipt"), str) and re.fullmatch(r"[a-f0-9]{32}", capture["receipt"]) is not None
            and isinstance(capture.get("source"), str) and re.fullmatch(r"[a-f0-9]{40,64}", capture["source"]) is not None
            and capture.get("ui_sha256") == ui
            and photo is not None and capture.get("photo_sha256") == digest(photo))


def renewed_capture(row, old_row, ui, photo):
    # A legacy JPEG must change after a UI change. Once stamped, identical
    # pixels can come from a fresh shot of a different verified build.
    if not verified_capture(old_row, ui, photo):
        return False
    return (row["capture"]["receipt"] != old_row["capture"]["receipt"]
            and row["capture"]["package_sha256"] != old_row["capture"]["package_sha256"])


def check(base):
    rows = read_catalog()["screens"]
    with snapshot(base) as previous, snapshot() as current:
        tabs = unlisted_tabs(previous, current, rows)
        before = fingerprints(previous, rows)
        after = fingerprints(current, rows)
        old_rows = {row["name"]: row for row in optional_json(previous.read(CATALOG)).get("screens", [])}
        failures = []
        for row in rows:
            name = row["name"]
            changed = name not in old_rows or before[name] != after[name]
            if not changed and "capture" not in row and row.get("pending") is not True:
                continue
            path = f"{IMAGE_DIR}{name}.jpg"
            photo = current.read(path)
            if not verified_capture(row, after[name], photo):
                failures.append(name)
            elif changed and photo == previous.read(path) and not renewed_capture(row, old_rows.get(name, {}), before[name], photo):
                failures.append(name)
    if tabs:
        print("Register and capture new or changed MPC screens for tabs: " + ", ".join(tabs), file=sys.stderr)
    if failures:
        print("Fresh verified MPC photos required for: " + ", ".join(failures), file=sys.stderr)
        print("Build and install the current package, then use mpc-screen.py capture SCREEN.", file=sys.stderr)
    if tabs or failures:
        return 1
    print("MPC screen photos are current for the changed UI.")
    return 0


def restamp():
    """After a change of the fingerprint rule: a stored capture keeps its record when its screen's inputs under the CURRENT rule are the same at
    the commit it was taken from and now; only then its ui_sha256 is rewritten (the photo and its receipt stay)."""
    catalog = read_catalog()
    rows = catalog["screens"]
    with snapshot() as current:
        now = fingerprints(current, rows)
    kept, stale, cache = [], [], {}
    for row in rows:
        capture = row.get("capture")
        if not isinstance(capture, dict) or capture.get("dirty_ui") is not False or capture.get("ui_sha256") == now[row["name"]]:
            continue
        source = capture.get("source", "")
        try:
            if source not in cache:
                with snapshot(source) as old:
                    cache[source] = fingerprints(old, rows)
        except (subprocess.CalledProcessError, OSError, ValueError):
            cache[source] = None
        if cache[source] is not None and cache[source][row["name"]] == now[row["name"]]:
            capture["ui_sha256"] = now[row["name"]]
            kept.append(row["name"])
        else:
            stale.append(row["name"])
    (ROOT / CATALOG).write_text(json.dumps(catalog, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"restamped {len(kept)} captures; inputs changed since the capture (photo stays stale): {', '.join(stale) or 'none'}")
    return 0


def build_inputs():
    rows = read_catalog()["screens"]
    head = git("rev-parse", "HEAD").decode().strip()
    with snapshot() as current, snapshot(head) as committed:
        current_ui = fingerprints(current, rows)
        return {"version": CAPTURE_VERSION, "source": head, "dirty_ui": current_ui != fingerprints(committed, rows),
                "screens": current_ui}


def stamp_package(package, before):
    if build_inputs() != before:
        raise ValueError("MPC UI inputs changed during this build. Build the package again.")
    shared = [path for path in (package / "Plugin Skins").rglob("*")
              if path.is_file() and not path.name.startswith("._") and path.name != ".DS_Store"]
    shared.extend(package / path for path in ("Content/colors.json", "Content/sizes.json", "version.xml"))
    file_hashes = {path.relative_to(package).as_posix(): digest(path.read_bytes()) for path in sorted(shared)}
    binaries = {}
    for arch in ("arm32", "arm64"):
        plugin = package / f"VST/synthyboy-{arch}.so"
        if plugin.is_file():
            helper = package / f"VST/synthyboy-overlay-gpu-{arch}"
            binaries[arch] = {path.relative_to(package).as_posix(): digest(path.read_bytes())
                              for path in (plugin, helper)}
    if not binaries or not shared:
        raise ValueError("A hardware photo package needs its native skin and renderer")
    metadata = {**before, "skin_files": file_hashes, "binaries": binaries}
    (package / PACKAGE_PROOF).write_bytes(json_bytes(metadata))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    action = parser.add_mutually_exclusive_group()
    action.add_argument("--base", help="the commit before the UI work")
    action.add_argument("--restamp", action="store_true", help="after a rule change: keep the captures whose inputs are unchanged under the current rule")
    action.add_argument("--build-inputs", type=Path, help="save current UI fingerprints for a hardware build")
    action.add_argument("--stamp-package", type=Path, help="write photo provenance into a validated full package")
    parser.add_argument("--inputs", type=Path, help="the saved --build-inputs of this package")
    options = parser.parse_args()
    if bool(options.inputs) != bool(options.stamp_package):
        parser.error("--stamp-package requires --inputs")
    try:
        if options.restamp:
            return restamp()
        if options.build_inputs:
            options.build_inputs.write_bytes(json_bytes(build_inputs()))
            return 0
        if options.stamp_package:
            stamp_package(options.stamp_package, json.loads(options.inputs.read_bytes()))
            return 0
        return check(options.base or default_base())
    except (OSError, KeyError, ValueError, zipfile.BadZipFile, subprocess.CalledProcessError) as error:
        print(f"MPC screen photo check failed: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
