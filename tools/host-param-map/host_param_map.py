#!/usr/bin/env python3
# SynthyBoy - the host parameter map: for every parameter the host sees, its index, name, block and users.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The map of the host parameter list (shell-mpc/host_list.inc), driven by the built plugin itself.

    python3 tools/host-param-map/host_param_map.py table --plugin <built plugin in a plugin folder> [--out table.tsv]
    python3 tools/host-param-map/host_param_map.py doc   --plugin <...> [--check]      # docs/dsp-knowledge/host-parameters.md
    python3 tools/host-param-map/host_param_map.py native-offsets --out old.txt     # the offset of every HOST_NATIVE line (take it BEFORE deleting handles from native_ui_params.h)
    python3 tools/host-param-map/host_param_map.py renumber --old old.txt --deleted 648-679,712 [--apply]   # after the header edit: rewrite the HOST_NATIVE lines so each names the same handle (deleted: OLD offsets)
    python3 tools/host-param-map/host_param_map.py retire-slots --deleted 19-36,60 [--apply]   # after choice list slots were deleted from choice_list_slots.h (OLD slot numbers): renumber components/native/choice_list/titles.json
    python3 tools/host-param-map/host_param_map.py slots                             # every choice list slot: its Data handle (table entry, host index) and its opener (host index, -1 = not on the host list)
    python3 tools/host-param-map/host_param_map.py unlisted                          # the native UI handles that are internal ids only (not on the host list), by family: family, offset in it, count

`table` prints one line per host parameter: index, name (what effGetParamName answers, from tools/host-param-map/dump_host_params.cpp), block, automatable,
users, the line of host_list.inc. Users: `skin:<files>` (a `Parameter N` in skin/*.json), `qlinks` (skin/Q-Links.json), `plugin:<what>` (the plugin talks to the host
about the parameter: the Q proxies, the overlay instance, the Play proxies, the pad pressure, the content undo revision). A parameter without a user is an error:
delete its line from host_list.inc. `doc` renders the committed page docs/dsp-knowledge/host-parameters.md; with --check it only compares (ctest host_parameters_doc).
"""
import argparse
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from components.native.host_params import host_params  # noqa: E402

MPC_SDK = Path("/Users/szabi/.local/share/local-worker/ext/mpc-sdk")
DOC = ROOT / "docs/dsp-knowledge/host-parameters.md"
# the native UI handles the plugin itself reports to the host as host history (audioMasterBeginEdit / Automate / EndEdit): the host needs them though no skin binds them
PLUGIN_TALK = {"kContentUndoRev": "content undo revision"}
LIST_LINE = re.compile(r"^HOST_(ENGINE|NATIVE|PLAY|Q|PAD|OVERLAY) \((.*)\)$")


def sdk_dir():
    import os
    return Path(os.environ.get("MPC_SDK") or os.environ.get("MPC_SDK_DIR") or MPC_SDK)


def dump(plugin):
    """[(index, name, automatable)] of the built plugin."""
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "dump_host_params"
        subprocess.run(["c++", "-std=c++17", "-w", "-I", str(sdk_dir() / "framework"), str(ROOT / "tools/host-param-map/dump_host_params.cpp"), "-o", str(exe)], check=True)
        out = subprocess.run([str(exe), str(plugin)], check=True, capture_output=True, text=True).stdout
    rows = []
    for line in out.splitlines():
        index, name, automatable = line.split("\t")
        rows.append((int(index), name, int(automatable)))
    return rows


def skin_users():
    """({N: sorted skin files}, {N: ...Q-Links.json}) of every `Parameter N` string in skin/*.json and every Q-Link value."""
    skin, qlinks = {}, {}
    pattern = re.compile(r"Parameter (\d+)")
    for path in sorted((ROOT / "skin").glob("*.json")):
        if path.name == "Q-Links.json":
            stack = [json.loads(path.read_text(encoding="utf-8"))]
            while stack:
                node = stack.pop()
                if isinstance(node, dict):
                    for key, value in node.items():
                        if key.startswith("Q-Link ") and isinstance(value, int):
                            qlinks[value] = True
                        else:
                            stack.append(value)
                elif isinstance(node, list):
                    stack.extend(node)
            continue
        for number in set(pattern.findall(path.read_text(encoding="utf-8"))):
            skin.setdefault(int(number), set()).add(path.name)
    return {n: sorted(f) for n, f in skin.items()}, qlinks


def list_entries():
    """[(block, what)] of every line of shell-mpc/host_list.inc, in host order (host index = position)."""
    entries = []
    for line in (ROOT / "shell-mpc/host_list.inc").read_text(encoding="utf-8").splitlines():
        m = LIST_LINE.match(line)
        if m:
            entries.append((m.group(1).lower(), m.group(2).strip('"')))
    return entries


def table(plugin):
    """[(host index, name, block, automatable, users, list entry)] of the built plugin and the committed skin."""
    entries = list_entries()
    rows = dump(plugin)
    if len(rows) != len(entries):
        sys.exit(f"the plugin lists {len(rows)} parameters, host_list.inc {len(entries)} lines")
    skin, qlinks = skin_users()
    result = []
    for (index, name, automatable), (block, what) in zip(rows, entries):
        users = []
        if index in skin:
            users.append("skin:" + ",".join(f.replace("defs_", "").replace(".json", "") for f in skin[index]))
        if index in qlinks:
            users.append("qlinks")
        if block in ("q", "overlay", "play", "pad"):
            users.append("plugin:" + block)
        elif block == "native":
            users += [f"plugin:{text}" for key, text in PLUGIN_TALK.items() if what in (key, f"{key} + 0")]
        if not users:
            sys.exit(f"host parameter {index} ({name!r}, {what}) has no user: delete its line from shell-mpc/host_list.inc")
        result.append((index, name, block, automatable, ";".join(users), what))
    return result


def tsv(rows):
    return "index\tname\tblock\tautomatable\tusers\tentry\n" + "".join("\t".join(str(c) for c in row) + "\n" for row in rows)


def render_doc(rows):
    """The page docs/dsp-knowledge/host-parameters.md: one row per host parameter."""
    counts = {}
    for row in rows:
        counts[row[2]] = counts.get(row[2], 0) + 1
    out = ["# Host parameter list",
           "",
           "Generated by `python3 tools/host-param-map/host_param_map.py doc --plugin <built plugin>` from the built plugin (`effGetParamName`, `effCanBeAutomated`), `shell-mpc/host_list.inc` and the skin; "
           "a ctest entry (`host_parameters_doc`) checks that it is current. Do not edit it by hand.",
           "",
           f"The MPC host sees {len(rows)} parameters, only those something uses: a skin definition or a Q-Link binds it (`skin:<files>`, `qlinks`), or the plugin talks to the host about it (`plugin:`). "
           "The state of every other parameter travels in the chunk. The skin's `Parameter N` is the host index below. "
           "A new host parameter is appended at the end of `shell-mpc/host_list.inc`, never inserted or reordered; skin numbers never move.",
           "",
           "Per block: " + ", ".join(f"{k} {v}" for k, v in counts.items()) + ".",
           "",
           "| host index | name | block | automatable | users | list entry |",
           "|---:|---|---|:-:|---|---|"]
    out += [f"| {i} | {n.replace('|', '/')} | {b} | {a} | {u} | `{w}` |" for i, n, b, a, u, w in rows]
    return "\n".join(out) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=("table", "doc", "unlisted", "native-offsets", "renumber", "slots", "retire-slots"))
    parser.add_argument("--plugin")
    parser.add_argument("--out")
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--old")
    parser.add_argument("--deleted", default="")
    parser.add_argument("--apply", action="store_true")
    args = parser.parse_args()
    if args.command == "unlisted":
        runs = host_params.unlisted_handles()
        for family, relative, count, first, last in runs:
            print(f"{family}\t+{relative}\t{count}\t(offsets {first}..{last})")
        print(f"total\t\t{sum(r[2] for r in runs)}")
        return
    if args.command == "retire-slots":
        deleted = set()
        for part in filter(None, args.deleted.split(",")):
            first, _, last = part.partition("-")
            deleted |= set(range(int(first), int(last or first) + 1))
        path = ROOT / "components/native/choice_list/titles.json"
        data = json.loads(path.read_text(encoding="utf-8"))
        shift = lambda slot: slot - sum(1 for d in deleted if d < slot)
        data["slots"] = {str(shift(int(k))): v for k, v in data["slots"].items() if int(k) not in deleted}
        data["slotsWithStateDependentCppTitle"] = [shift(k) for k in data["slotsWithStateDependentCppTitle"] if k not in deleted]
        if args.apply:
            path.write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
        print(f"titles.json: {len(data['slots'])} slots after deleting {len(deleted)}{'' if args.apply else ' (dry run)'}")
        return
    if args.command == "slots":
        entries = re.findall(r"^    \{ (.*?) \},$", (ROOT / "shell-mpc/choice_list_slots.h").read_text(encoding="utf-8"), re.M)
        data, opener = host_params.slot_handles(), host_params.slot_parameters()
        for slot, (entry, d, o) in enumerate(zip(entries, data, opener)):
            print(f"{slot}\t{entry}\tdata {d}\topener {o}")
        return
    if args.command == "native-offsets":
        text = "".join(f"{o}\n" for o in host_params.host_list_native_offsets())
        Path(args.out).write_text(text, encoding="utf-8") if args.out else sys.stdout.write(text)
        return
    if args.command == "renumber":
        deleted = []
        for part in filter(None, args.deleted.split(",")):
            first, _, last = part.partition("-")
            deleted += range(int(first), int(last or first) + 1)
        old = [int(x) for x in Path(args.old).read_text(encoding="utf-8").split()]
        changed, total, _ = host_params.renumber_host_list(old, deleted, args.apply)
        print(f"{changed} of {total} HOST_NATIVE lines {'rewritten' if args.apply else 'would be rewritten'}")
        return
    if not args.plugin:
        parser.error("--plugin is required for table and doc")
    rows = table(args.plugin)
    if args.command == "doc":
        text = render_doc(rows)
        if args.check:
            if not DOC.exists() or DOC.read_text(encoding="utf-8") != text:
                sys.exit(f"{DOC.relative_to(ROOT)} is not current: python3 tools/host-param-map/host_param_map.py doc --plugin <built plugin>")
            print(f"{DOC.relative_to(ROOT)} is current ({len(rows)} parameters)")
        else:
            DOC.write_text(text, encoding="utf-8")
        return
    text = tsv(rows)
    if args.out:
        Path(args.out).write_text(text, encoding="utf-8")
    else:
        sys.stdout.write(text)


if __name__ == "__main__":
    main()
