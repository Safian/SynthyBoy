#!/usr/bin/env python3
# SynthyBoy - the host parameter map: for every parameter the host sees, its index, name, block and users.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The map of the host parameter list (shell-mpc/host_param_map.h), driven by the plugin itself.

    python3 tools/host-param-map/host_param_map.py table  --plugin <built plugin in a plugin folder> [--out table.tsv]
    python3 tools/host-param-map/host_param_map.py doc    --plugin <...> [--out docs/dsp-knowledge/host-parameters.md | --check]

`table` prints one line per host parameter: index, name (what effGetParamName answers, from tools/host-param-map/dump_host_params.cpp), block, automatable,
users. Users: `skin:<files>` (a `Parameter N` in skin/*.json), `qlinks` (skin/Q-Links.json), `plugin:<what>` (the plugin talks to the host about the
parameter: the Q proxies, the overlay instance value, the Play proxies, the pad pressure, the content undo revision; or the code names the native UI constant
the handle belongs to), `none`. `doc` renders the committed page docs/dsp-knowledge/host-parameters.md; with --check it only compares (a ctest entry runs it).
"""
import argparse
import difflib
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


def blocks(total):
    """[(first, last, block name)] of the host list, from the hostmap constants."""
    names = ("hostmap::kEngineHeadCount", "hostmap::kLiveBase", "hostmap::kPadPressureBase", "hostmap::kOverlayIndex", "hostmap::kPlayBase", "hostmap::kQBase",
             "hostmap::kNativeUiBase", "hostmap::kEngineTailBase")
    v = host_params._values(names)
    return [
        (0, v[names[0]] - 1, "engine"), (v[names[1]], v[names[2]] - 1, "live"), (v[names[2]], v[names[3]] - 1, "pad"), (v[names[3]], v[names[4]] - 1, "overlay"),
        (v[names[4]], v[names[5]] - 1, "play"), (v[names[5]], v[names[6]] - 1, "q"), (v[names[6]], v[names[7]] - 1, "native"), (v[names[7]], total - 1, "tail"),
    ]


def skin_users():
    """({N: sorted skin files}, {N: ...Q-Links.json}) of every `Parameter N` string in skin/*.json and every Q-Link value."""
    skin, qlinks = {}, {}
    pattern = re.compile(r"Parameter (\d+)")
    for path in sorted((ROOT / "skin").glob("*.json")):
        if path.name == "Q-Links.json":
            data = json.loads(path.read_text(encoding="utf-8"))
            stack = [data]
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


def native_constants():
    """[(value, name)] of the BASE constants among the top-level `constexpr int k...` of shell-mpc/native_ui_params.h (offsets inside the native UI bank), sorted by value.
    A constant that only ever appears behind the first term of another definition (`kOscDetail + kOscDetailHandles`) is a size, not a place, and is left out."""
    text = (ROOT / "shell-mpc/native_ui_params.h").read_text(encoding="utf-8")
    top, rhs = [], {}
    depth = 0
    for line in text.splitlines():
        if depth == 1:
            m = re.match(r"constexpr int (k\w+)\s*=\s*([^;]*);", line)
            if m:
                top.append(m.group(1))
                rhs[m.group(1)] = m.group(2)
        depth += line.count("{") - line.count("}")
    # depth 1 is the body of `namespace synthyboy_mpc::nativeui {`; nested namespaces are depth 2
    later, first = set(), set()
    for name, expression in rhs.items():
        terms = re.findall(r"\bk\w+", expression)
        if terms:
            first.add(terms[0])
            later.update(terms[1:])
    sizes = later - first
    values = host_params.offsets(*top)
    return sorted(((values[name], name) for name in top if name not in sizes))


def code_names(constants):
    """The constant names that code outside shell-mpc/native_ui_params.h, the tests and the other native_*.h layout headers names."""
    files = [p for p in (ROOT / "shell-mpc").rglob("*") if p.suffix in (".h", ".cpp") and "tests" not in p.parts and p.name != "native_ui_params.h"]
    corpus = "\n".join(p.read_text(encoding="utf-8", errors="ignore") for p in files)
    return {name for _, name in constants if re.search(r"\b" + name + r"\b", corpus)}


def classify(rows, plugin_talk):
    """[(index, name, block, automatable, users)]."""
    spans = blocks(len(rows))
    skin, qlinks = skin_users()
    consts = native_constants()
    used_names = code_names(consts)
    native_base = host_params.native_ui_base()
    result = []
    for index, name, automatable in rows:
        block = next(b for first, last, b in spans if first <= index <= last)
        users = []
        if index in skin:
            users.append("skin:" + ",".join(f.replace("defs_", "").replace(".json", "") for f in skin[index]))
        if index in qlinks:
            users.append("qlinks")
        if block in ("q", "overlay", "play", "pad"):
            users.append("plugin:" + block)
        elif block == "native":
            offset = index - native_base
            owner = None
            for value, cname in consts:
                if value <= offset:
                    owner = cname
                else:
                    break
            if offset in plugin_talk:
                users.append("plugin:" + plugin_talk[offset])
            elif owner is not None and owner in used_names:
                users.append("plugin-code:" + owner)
        result.append((index, name, block, automatable, ";".join(users) if users else "none"))
    return result


# the native UI handles the plugin itself reports to the host as host history (audioMasterBeginEdit / Automate / EndEdit): the host needs them though no skin binds them
PLUGIN_TALK = {"kContentUndoRev": "content undo revision"}


def plugin_talk_offsets():
    names = tuple(PLUGIN_TALK)
    values = host_params.offsets(*names)
    return {values[name]: PLUGIN_TALK[name] for name in names}


def table(plugin):
    return classify(dump(plugin), plugin_talk_offsets())


def tsv(rows):
    return "index\tname\tblock\tautomatable\tusers\n" + "".join("\t".join(str(c) for c in row) + "\n" for row in rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=("table", "doc"))
    parser.add_argument("--plugin", required=True)
    parser.add_argument("--out")
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    rows = table(args.plugin)
    text = tsv(rows)
    if args.command == "doc":
        sys.exit("doc: rendered after the compaction (phase C)")
    if args.out:
        Path(args.out).write_text(text, encoding="utf-8")
    else:
        sys.stdout.write(text)


if __name__ == "__main__":
    main()
