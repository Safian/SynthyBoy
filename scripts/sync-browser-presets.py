#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Rebuild the generated factory content from content/presets, without a plugin build.

Writes presets/index.json, the file list of presets/contentpack.json, browser-presets/*.xpl and browser-presets.sha256.
The XML envelope and the host fields of the state are taken from the .xpl files already in browser-presets, which must
all agree on them; the preset's own state comes from its .sbpreset. A change of the plugin version, the plugin path or
the host fields needs a set dumped by the plugin instead.

An MPC project stores the position of its preset in this list and shows the name of the file at that position. So the
presets named in content/preset-order.txt keep their places; new ones follow at the end, by group and name.
--lock adds them to that file (a release does this). A rename changes the line in place.

Usage: python3 scripts/sync-browser-presets.py [--content DIR] [--check | --lock]
"""

import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import sys

ALPHABET = ".ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+"
# The groups, in the order in which presets not yet in ORDER are numbered.
GROUPS = ("Sub", "Reese", "Wobble", "Neuro", "Midbass", "Lead", "Arp", "Pluck", "Keys", "Pad", "Riser", "FX")
# Program 0, the default sound: the first file, outside the groups. The MPC loads the first preset into a new plugin.
INIT = {"meta": {"name": "Init", "category": ""}, "state": {"format": "synthyboy-state", "version": 1, "params": {}}}
ORDER = Path(__file__).resolve().parent.parent / "content/preset-order.txt"
PRESET_KEYS = ("mpcProgram", "mpcProgramName", "format", "version", "params", "content")
HEADER_SIZE = 160
FNV_OFFSET = 0xcbf29ce484222325


def fnv1a64(data, value=FNV_OFFSET):
    for byte in data:
        value = ((value ^ byte) * 0x100000001b3) & 0xffffffffffffffff
    return value


def decode_state(encoded):
    """JUCE's length-prefixed, least-significant-bit-first base64."""
    count, data = encoded.split(".", 1)
    value = 0
    for position, char in enumerate(data):
        value |= ALPHABET.index(char) << (6 * position)
    return value.to_bytes((len(data) * 6 + 7) // 8, "little")[:int(count)]


def encode_state(raw):
    value = int.from_bytes(raw, "little")
    chars = "".join(ALPHABET[(value >> (6 * position)) & 63] for position in range((len(raw) * 8 + 5) // 6))
    return f"{len(raw)}.{chars}"


def read_presets(folder):
    """[(relative path, file bytes, document)] sorted by path."""
    found = sorted((p.relative_to(folder).as_posix(), p) for p in folder.rglob("*.sbpreset"))
    if not found:
        raise ValueError(f"no .sbpreset files below {folder}")
    presets = []
    for relative, path in found:
        raw = path.read_bytes()
        presets.append((relative, raw, json.loads(raw)))
    if len({doc["meta"]["name"] for _, _, doc in presets}) != len(presets):
        raise ValueError("duplicate preset names")
    for relative, _, doc in presets:
        group = relative.split("/")[0]
        if group not in GROUPS or doc["meta"]["category"] != group:
            raise ValueError(f"{relative}: folder and category must be the same, one of {', '.join(GROUPS)}")
    return presets


def read_order():
    """The preset names with a fixed place, first to last."""
    lines = ORDER.read_text(encoding="utf-8").splitlines()
    names = [line for line in lines if line and not line.startswith("#")]
    if len(set(names)) != len(names):
        raise ValueError(f"{ORDER.name}: a name is listed twice")
    return names


def read_template(folder):
    """(envelope text with {preset} and {state} holes, bank header, host state fields) shared by every .xpl."""
    templates = []
    for path in sorted(folder.glob("*.xpl")):
        text = path.read_bytes().decode("utf-8")
        state = re.search(r"<state>(.*?)</state>", text, re.S).group(1)
        raw = decode_state(state)
        fields = {k: v for k, v in json.loads(raw[HEADER_SIZE:]).items() if k not in PRESET_KEYS}
        envelope = re.sub(r"<preset>.*?</preset>", "<preset>{preset}</preset>", text, flags=re.S)
        envelope = envelope.replace(f"<state>{state}</state>", "<state>{state}</state>")
        # the program count (offset 24) and the chunk length (the last word) are computed
        header = raw[:24] + bytes(4) + raw[28:HEADER_SIZE - 4]
        templates.append((envelope, header, json.dumps(fields)))
    if not templates or any(t != templates[0] for t in templates):
        raise ValueError(f"{folder}: the .xpl files are missing or differ in their envelope or host fields")
    envelope, header, fields = templates[0]
    return envelope, header, json.loads(fields)


def build_index(presets):
    lines = []
    listing = FNV_OFFSET
    for relative, raw, doc in presets:
        entry = {
            "path": relative, "name": doc["meta"]["name"], "category": doc["meta"]["category"],
            "group": relative.split("/")[0], "size": len(raw), "hash": "%016x" % fnv1a64(raw),
            "format_version": int(doc["version"]), "state_version": int(doc["state"]["version"]),
        }
        lines.append(json.dumps(entry, ensure_ascii=False, separators=(",", ":")))
        listing = fnv1a64(relative.encode("utf-8") + b"\0" + str(len(raw)).encode("ascii") + b"\n", listing)
    head = '{"index_version":1,"count":%d,"listing_hash":"%016x","presets":[\n' % (len(lines), listing)
    return (head + ",\n".join(lines) + "\n]}\n").encode("utf-8")


def build_manifest(current, presets, index):
    manifest = json.loads(current)
    manifest["description"] = re.sub(r"^\d+", str(len(presets)), manifest["description"])
    files = [(relative, raw) for relative, raw, _ in presets] + [("index.json", index)]
    manifest["files"] = [{"path": path, "sha256": hashlib.sha256(raw).hexdigest(), "size": len(raw)}
                         for path, raw in sorted(files)]
    return (json.dumps(manifest, ensure_ascii=False, indent=2) + "\n").encode("utf-8")


def build(content):
    """{path relative to the content folder: bytes} of every generated file."""
    presets = read_presets(content / "presets")
    envelope, header, host = read_template(content / "browser-presets")
    index = build_index(presets)
    out = {"presets/index.json": index,
           "presets/contentpack.json": build_manifest((content / "presets/contentpack.json").read_bytes(), presets, index)}
    # The program number is the position in the index; the file number is the fixed place, then the browser groups.
    programs = [(number, doc) for number, (_, _, doc) in enumerate(presets, 1)]
    place = {name: number for number, name in enumerate(read_order())}
    missing = sorted(place.keys() - {doc["meta"]["name"] for _, doc in programs})
    if missing:
        raise ValueError(f"released presets are missing, which moves the ones after them: {', '.join(missing)}")
    programs.sort(key=lambda p: (place.get(p[1]["meta"]["name"], len(place)),
                                 GROUPS.index(p[1]["meta"]["category"]), p[1]["meta"]["name"].lower()))
    for number, (program, doc) in enumerate([(0, INIT)] + programs):
        group, name = doc["meta"]["category"], doc["meta"]["name"]
        state = {"mpcProgram": program, "mpcProgramName": name, **doc["state"], **host}
        chunk = json.dumps(state, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
        bank = header[:24] + struct.pack(">I", len(presets) + 1) + header[28:] + struct.pack(">I", len(chunk)) + chunk
        escaped = name.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
        text = envelope.replace("{preset}", escaped).replace("{state}", encode_state(bank))
        stem = re.sub(r'[<>:"/\\|?*\x00-\x1f]', "-", f"{group}-{name}" if group else name)
        out[f"browser-presets/{number:03d}-{stem}.xpl"] = text.encode("utf-8")
    receipt = sorted(p for p in out if p.endswith((".xpl", "contentpack.json")))
    out["browser-presets.sha256"] = "".join(
        f"{hashlib.sha256(out[p]).hexdigest()}  {p}\n" for p in receipt).encode("utf-8")
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--content", type=Path, default=Path(__file__).resolve().parent.parent / "content")
    parser.add_argument("--check", action="store_true", help="compare with the files on disk and write nothing")
    parser.add_argument("--lock", action="store_true", help="give the new presets their fixed places in content/preset-order.txt")
    args = parser.parse_args()
    if args.lock and (args.check or args.content.resolve() != ORDER.parent):
        parser.error("--lock works on the repository's own content and not with --check")
    try:
        out = build(args.content)
        if args.lock:
            fixed = set(read_order())
            shown = [p.split("/")[1][:-4].split("-")[-1] for p in out if p.endswith(".xpl")][1:]
            new = [name for name in shown if name not in fixed]
            with ORDER.open("a", encoding="utf-8") as file:
                file.writelines(name + "\n" for name in new)
            print(f"{ORDER.name}: {len(new)} added, {len(fixed) + len(new)} fixed")
        stale = [p for p in (args.content / "browser-presets").glob("*.xpl") if f"browser-presets/{p.name}" not in out]
        changed = [p for p, data in out.items()
                   if not (args.content / p).is_file() or (args.content / p).read_bytes() != data]
        if args.check:
            for path in changed + [f"browser-presets/{p.name}" for p in stale]:
                print(f"differs: {path}", file=sys.stderr)
            if changed or stale:
                return 1
        else:
            for path in stale:
                path.unlink()
            for path in changed:
                (args.content / path).write_bytes(out[path])
    except (OSError, ValueError, KeyError, AttributeError) as error:
        parser.exit(1, f"sync-browser-presets: {error}\n")
    count = sum(p.endswith(".xpl") for p in out)
    state = "current" if args.check else f"{len(changed)} written, {len(stale)} removed"
    print(f"sync-browser-presets: {count} presets, {state}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
