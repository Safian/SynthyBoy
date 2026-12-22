#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Audit SynthyBoy for dead code, orphan files, constant-false flags, and unused tokens/assets."""

from __future__ import annotations

import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def tracked_files() -> list[Path]:
    out = subprocess.check_output(["git", "-C", str(ROOT), "ls-files"], text=True)
    return [ROOT / p for p in out.splitlines() if p]


def read_all_text(files: list[Path], exts: tuple[str, ...]) -> dict[str, str]:
    texts = {}
    for p in files:
        if p.suffix in exts or p.name in ("CMakeLists.txt", "Makefile"):
            try:
                texts[p.relative_to(ROOT).as_posix()] = p.read_text(encoding="utf-8", errors="ignore")
            except OSError:
                pass
    return texts


def check_orphan_headers(files: list[Path], texts: dict[str, str]) -> tuple[list[str], list[str]]:
    """Return (completely unreferenced headers, test-only headers)."""
    prod_blob = "\n".join(v for k, v in texts.items() if "/tests/" not in k and not k.startswith("tests/"))
    test_blob = "\n".join(v for k, v in texts.items() if "/tests/" in k or k.startswith("tests/"))
    unreferenced = []
    test_only = []
    for p in files:
        rel = p.relative_to(ROOT).as_posix()
        if p.suffix not in (".h", ".hpp", ".inc"):
            continue
        if "/tests/" in rel or rel.startswith("tests/"):
            continue
        name = p.name
        in_prod = name in prod_blob
        in_test = name in test_blob
        if not in_prod and not in_test:
            unreferenced.append(rel)
        elif not in_prod and in_test:
            test_only.append(rel)
    return sorted(unreferenced), sorted(test_only)


def check_orphan_scripts(files: list[Path], texts: dict[str, str]) -> list[str]:
    """Scripts in scripts/ not referenced by any other file (excluding tests and docs)."""
    all_items = list(texts.items())
    orphans = []
    for p in files:
        rel = p.relative_to(ROOT).as_posix()
        if not rel.startswith("scripts/") or rel.startswith("scripts/tests/") or rel.startswith("scripts/hooks/"):
            continue
        if p.suffix not in (".py", ".sh"):
            continue
        name = p.name
        stem = p.stem
        # Check if referenced anywhere outside itself
        referenced = False
        for k, v in all_items:
            if k == rel:
                continue
            if name in v or (p.suffix == ".py" and re.search(rf"\b(?:import|from)\s+{re.escape(stem)}\b", v)):
                referenced = True
                break
        if not referenced:
            orphans.append(rel)
    return sorted(orphans)


def check_const_false_and_device_branches(texts: dict[str, str]) -> tuple[list[str], list[str]]:
    """Find constexpr bool = false / #if 0 dead switches and device-specific branches (isKey61)."""
    dead_switches = []
    device_branches = []
    for rel, txt in sorted(texts.items()):
        if "/tests/" in rel or rel.startswith("scripts/tests/"):
            continue
        if not rel.endswith((".h", ".hpp", ".cpp", ".c", ".inc")):
            continue
        for lineno, line in enumerate(txt.splitlines(), 1):
            s = line.strip()
            if re.search(r"\bconstexpr\s+bool\s+\w+\s*=\s*false\b", s) or re.match(r"#\s*if\s+0\b", s):
                dead_switches.append(f"{rel}:{lineno}: {s}")
            if "isKey61" in s and not s.startswith("//"):
                device_branches.append(f"{rel}:{lineno}: {s}")
    return dead_switches, device_branches


DYNAMIC_TOKEN_PREFIXES = (
    "button.size.",
    "font.file.",
    "font.style.",
    "selector.dropdown.size.",
)


def _collect_string_values(obj: object, out: set[str]) -> None:
    if isinstance(obj, str):
        out.add(obj)
    elif isinstance(obj, list):
        for item in obj:
            _collect_string_values(item, out)
    elif isinstance(obj, dict):
        for val in obj.values():
            _collect_string_values(val, out)


def check_unused_tokens(texts: dict[str, str]) -> dict[str, list[str]]:
    """Find keys in components/colors.json and components/sizes.json not referenced anywhere else."""
    # Concatenate everything except the two token files themselves
    haystack = "\n".join(
        v for k, v in texts.items()
        if k not in ("components/colors.json", "components/sizes.json")
    )
    skin_json_blob = "\n".join(
        v.lower() for k, v in texts.items() if k.startswith("skin/") and k.endswith(".json")
    )
    results = {}
    for rel, root_key in (("components/colors.json", "colors"), ("components/sizes.json", "sizes")):
        data = json.loads((ROOT / rel).read_text(encoding="utf-8"))
        entries = data.get(root_key, {})
        # Collect internal token-to-token string value references (e.g. "bg0": "theme.neon.bg0", "pad_x": "name_value.pad")
        self_value_refs: set[str] = set()
        _collect_string_values(data, self_value_refs)
        unused = []
        for key in sorted(entries):
            if key in haystack or key in self_value_refs:
                continue
            if key.startswith(DYNAMIC_TOKEN_PREFIXES):
                continue
            # Colors whose raw hex appears in skin/*.json are used by build-studio-skin.py recolouring.
            val = entries[key]
            if root_key == "colors" and isinstance(val, str) and val.startswith("#") and len(val) == 7:
                if val[1:].lower() in skin_json_blob:
                    continue
            unused.append(key)
        results[rel] = unused
    return results


def check_unused_skin_images(files: list[Path], texts: dict[str, str]) -> list[str]:
    """Find PNGs in skin/ not referenced in skin/*.json or scripts/ or components/."""
    haystack = "\n".join(v for k, v in texts.items() if k.startswith(("skin/", "components/", "scripts/", "shell-mpc/")))
    unused = []
    for p in files:
        rel = p.relative_to(ROOT).as_posix()
        if not rel.startswith("skin/") or p.suffix.lower() != ".png":
            continue
        if p.name not in haystack:
            unused.append(rel)
    return sorted(unused)


def main() -> int:
    files = tracked_files()
    texts = read_all_text(files, (".h", ".hpp", ".cpp", ".c", ".inc", ".py", ".sh", ".json", ".cmake", ".md", ".txt"))

    unreferenced_h, test_only_h = check_orphan_headers(files, texts)
    orphan_scripts = check_orphan_scripts(files, texts)
    dead_switches, device_branches = check_const_false_and_device_branches(texts)
    unused_tokens = check_unused_tokens(texts)
    unused_pngs = check_unused_skin_images(files, texts)

    print("=== 1. UNREFERENCED HEADERS (0 refs anywhere) ===")
    for x in unreferenced_h or ["(none)"]:
        print(" ", x)

    print("\n=== 2. TEST-ONLY HEADERS (referenced only in tests/) ===")
    for x in test_only_h or ["(none)"]:
        print(" ", x)

    print("\n=== 3. DEAD SWITCHES (constexpr bool = false / #if 0) ===")
    for x in dead_switches or ["(none)"]:
        print(" ", x)

    print("\n=== 4. DEVICE-SPECIFIC BRANCHES (isKey61) ===")
    for x in device_branches or ["(none)"]:
        print(" ", x)

    print("\n=== 5. UNUSED TOKENS (colors.json / sizes.json) ===")
    for rel, keys in unused_tokens.items():
        print(f"  {rel}: {len(keys)} unused")
        for k in keys[:25]:
            print("   ", k)
        if len(keys) > 25:
            print(f"    ... (+{len(keys) - 25} more)")

    print("\n=== 6. UNUSED SKIN PNGs ===")
    print(f"  {len(unused_pngs)} unused")
    for x in unused_pngs[:20]:
        print(" ", x)
    if len(unused_pngs) > 20:
        print(f"  ... (+{len(unused_pngs) - 20} more)")

    print("\n=== 7. UNREFERENCED SCRIPTS (entry points or dead scripts) ===")
    for x in orphan_scripts or ["(none)"]:
        print(" ", x)

    return 0


if __name__ == "__main__":
    sys.exit(main())
