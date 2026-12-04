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


LIST_LINE = re.compile(r"^HOST_(ENGINE|NATIVE|PLAY|Q|PAD|OVERLAY) \((.*)\)$")


def list_entries():
    """[(block, what)] of every line of shell-mpc/host_list.inc, in host order (host index = position)."""
    entries = []
    for line in (ROOT / "shell-mpc/host_list.inc").read_text(encoding="utf-8").splitlines():
        m = LIST_LINE.match(line)
        if m:
            entries.append((m.group(1).lower(), m.group(2).strip('"')))
    return entries


def table(plugin):
    """[(host index, name, block, automatable, users, list entry)] of the built plugin and the committed skin. A parameter without a user is an error (the list holds only used ones)."""
    entries = list_entries()
    rows = dump(plugin)
    if len(rows) != len(entries):
        sys.exit(f"the plugin lists {len(rows)} parameters, host_list.inc {len(entries)} lines")
    skin, qlinks = skin_users()
    talk = host_params.offsets(*PLUGIN_TALK)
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
            for key, text in PLUGIN_TALK.items():
                if what == key or what == f"{key} + 0":
                    users.append("plugin:" + text)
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


# ---- the one-time compaction steps (T-111; removed with before.tsv in the clean-up step) ----

BEFORE = ROOT / "tools/host-param-map/before.tsv"
PARAMETER = re.compile(r"Parameter (\d+)")


def before_rows():
    return [line.split("\t") for line in BEFORE.read_text(encoding="utf-8").splitlines()[1:]]


def kept_old_indices():
    """Old host indices that stay on the host list: used by the skin / Q-Links, or the plugin talks to the host about them. Ascending = the new host order."""
    return [int(r[0]) for r in before_rows() if any(u.startswith(("skin:", "qlinks", "plugin:")) for u in r[4].split(";"))]


def genlist():
    """Writes shell-mpc/host_list.inc from before.tsv (one line per kept parameter, old relative order)."""
    keys = [p["key"] for p in json.loads((ROOT / "docs/params.json").read_text(encoding="utf-8"))["params"]]
    reused = {int(a): c for a, _, c in re.findall(r'\{\s*(\d+),\s*"([\w.]+)",\s*"([\w.]+)"\s*\}', (ROOT / "shell-mpc/host_param_map.h").read_text(encoding="utf-8"))}
    names = ("hostmap::kPadPressureBase", "hostmap::kOverlayIndex", "hostmap::kPlayBase", "hostmap::kQBase", "hostmap::kNativeUiBase")
    v = host_params._values(names)
    pad, play, q, nat = v[names[0]], v[names[2]], v[names[3]], v[names[4]]
    consts = native_constants()
    kept = set(kept_old_indices())
    out = []
    for r in before_rows():
        idx, block = int(r[0]), r[2]
        if idx not in kept:
            continue
        if block == "engine":
            out.append(f'HOST_ENGINE ("{reused.get(idx, keys[idx])}")')
        elif block == "pad":
            out.append(f"HOST_PAD ({idx - pad})")
        elif block == "overlay":
            out.append("HOST_OVERLAY ()")
        elif block == "play":
            out.append(f"HOST_PLAY ({idx - play})")
        elif block == "q":
            out.append(f"HOST_Q ({idx - q})")
        elif block == "native":
            offset = idx - nat
            base = max((c for c in consts if c[0] <= offset), key=lambda c: c[0])
            out.append(f"HOST_NATIVE ({base[1]} + {offset - base[0]})" if offset - base[0] else f"HOST_NATIVE ({base[1]})")
        else:
            sys.exit(f"kept parameter in block {block}: {idx}")
    path = ROOT / "shell-mpc/host_list.inc"
    head = [line for line in path.read_text(encoding="utf-8").splitlines() if line.startswith("//")]
    path.write_text("\n".join(head + out) + "\n", encoding="utf-8")
    print(f"{len(out)} lines")


def rewrite(check_only):
    """Renumbers every `Parameter N` of skin/*.json and every Q-Link value of skin/Q-Links.json from the old to the new host list. A reference to a parameter that left is an error."""
    new = {old: i for i, old in enumerate(kept_old_indices())}
    missing, total = set(), [0]

    def sub(m):
        old = int(m.group(1))
        if old not in new:
            missing.add(old)
            return m.group(0)
        total[0] += 1
        return f"Parameter {new[old]}"

    def walk(node):
        if isinstance(node, dict):
            for k, v in node.items():
                if k.startswith("Q-Link ") and isinstance(v, int):
                    if v in new:
                        node[k] = new[v]
                        total[0] += 1
                    else:
                        missing.add(v)
                else:
                    walk(v)
        elif isinstance(node, list):
            for v in node:
                walk(v)

    for path in sorted((ROOT / "skin").glob("*.json")):
        text = path.read_text(encoding="utf-8")
        if path.name == "Q-Links.json":
            data = json.loads(text)
            walk(data)
            out = json.dumps(data, indent=1, ensure_ascii=False) + "\n"
        else:
            out = PARAMETER.sub(sub, text)
        if not check_only:
            path.write_text(out, encoding="utf-8")
    if missing:
        sys.exit(f"references to parameters that are not on the new host list: {sorted(missing)}")
    print(f"{total[0]} references renumbered")


def renumber_text(paths):
    """`Parameter N` (old host number) -> `Parameter M` in prose files; a number that is not on the new list is reported and left as it is (to be reworded by hand)."""
    new = {old: i for i, old in enumerate(kept_old_indices())}
    names = {int(r[0]): r[1] for r in before_rows()}
    for path in paths:
        path = Path(path)
        text = path.read_text(encoding="utf-8")
        gone = []

        def sub(m):
            old = int(m.group(1))
            if old not in new:
                gone.append(f"{old} ({names.get(old, '?')})")
                return m.group(0)
            return f"Parameter {new[old]}"

        path.write_text(PARAMETER.sub(sub, text), encoding="utf-8")
        print(f"{path}: not on the new list: {', '.join(gone) if gone else 'none'}")


def occurrences(text, is_qlinks):
    """[(json path, number)] of every `Parameter N` / Q-Link value in a skin file."""
    found = []

    def walk(node, path):
        if isinstance(node, str):
            for i, m in enumerate(PARAMETER.finditer(node)):
                found.append((path + (i,), int(m.group(1))))
        elif isinstance(node, dict):
            for k, v in node.items():
                if is_qlinks and k.startswith("Q-Link ") and isinstance(v, int):
                    found.append((path + (k,), v))
                else:
                    walk(v, path + (k,))
        elif isinstance(node, list):
            for i, v in enumerate(node):
                walk(v, path + (i,))

    walk(json.loads(text), ())
    return found


def prove(plugin, before_ref):
    """For every occurrence of a host number in skin/*.json and Q-Links.json: the name before.tsv gives the old number (file at `before_ref`) must equal the name the built plugin answers
    for the number at the same JSON path now. Prints the counts; exits 1 on any mismatch."""
    old_names = {int(r[0]): r[1] for r in before_rows()}
    new_names = {i: name for i, name, _ in dump(plugin)}
    checked = mismatches = 0
    for path in sorted((ROOT / "skin").glob("*.json")):
        qlinks = path.name == "Q-Links.json"
        old = subprocess.run(["git", "show", f"{before_ref}:skin/{path.name}"], cwd=ROOT, check=True, capture_output=True, text=True).stdout
        before, after = occurrences(old, qlinks), occurrences(path.read_text(encoding="utf-8"), qlinks)
        if [p for p, _ in before] != [p for p, _ in after]:
            sys.exit(f"{path.name}: the occurrences are not at the same JSON paths ({len(before)} before, {len(after)} after)")
        for (where, a), (_, b) in zip(before, after):
            checked += 1
            if old_names.get(a) != new_names.get(b):
                mismatches += 1
                print(f"MISMATCH {path.name} {where}: old {a} {old_names.get(a)!r} -> new {b} {new_names.get(b)!r}")
    print(f"prove: {checked} occurrences, {mismatches} mismatches")
    sys.exit(1 if mismatches else 0)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=("table", "doc", "genlist", "rewrite", "prove", "renumber-text"))
    parser.add_argument("files", nargs="*", help="renumber-text: the prose files")
    parser.add_argument("--plugin")
    parser.add_argument("--out")
    parser.add_argument("--ref", default="HEAD", help="prove: the commit that holds the skin before the rewrite")
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    if args.command == "genlist":
        return genlist()
    if args.command == "rewrite":
        return rewrite(args.check)
    if args.command == "renumber-text":
        return renumber_text(args.files)
    if not args.plugin:
        parser.error("--plugin is required")
    if args.command == "prove":
        return prove(args.plugin, args.ref)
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
