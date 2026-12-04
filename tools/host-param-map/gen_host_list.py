#!/usr/bin/env python3
# One-time (T-111, removed in the clean-up step): writes shell-mpc/host_list.inc from tools/host-param-map/before.tsv (the layout before the compaction).
# Kept = used by the skin / Q-Links, or the plugin talks to the host about it (the Q proxies, the overlay instance, the Play proxies, the pad pressure, the content undo revision).
import json, re, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "tools/host-param-map"))
import host_param_map as m
from components.native.host_params import host_params

keys = [p["key"] for p in json.loads((ROOT / "docs/params.json").read_text())["params"]]
hdr = (ROOT / "shell-mpc/host_param_map.h").read_text()
reused = {int(a): c for a, b, c in re.findall(r'\{\s*(\d+),\s*"([\w.]+)",\s*"([\w.]+)"\s*\}', hdr)}
rows = [l.rstrip("\n").split("\t") for l in (ROOT / "tools/host-param-map/before.tsv").read_text().splitlines()[1:]]
names = ("hostmap::kEngineHeadCount", "hostmap::kLiveBase", "hostmap::kPadPressureBase", "hostmap::kOverlayIndex", "hostmap::kPlayBase", "hostmap::kQBase", "hostmap::kNativeUiBase", "hostmap::kEngineTailBase")
v = host_params._values(names)
pad, over, play, q, nat = (v["hostmap::kPadPressureBase"], v["hostmap::kOverlayIndex"], v["hostmap::kPlayBase"], v["hostmap::kQBase"], v["hostmap::kNativeUiBase"])
consts = [(val, n) for val, n in m.native_constants() if n not in ("kFxLayoutLast",) ]
def keep(users):
    return any(u.startswith(("skin:", "qlinks", "plugin:")) for u in users.split(";"))
out, counts = [], {}
def owner(offset):
    best = None
    for val, n in consts:
        if val <= offset: best = (val, n)
        else: break
    return best
for idx, name, block, auto, users in rows:
    idx = int(idx)
    if not keep(users): continue
    counts[block] = counts.get(block, 0) + 1
    if block == "engine":
        out.append(f'HOST_ENGINE ("{reused.get(idx, keys[idx])}")')
    elif block == "pad": out.append(f"HOST_PAD ({idx - pad})")
    elif block == "overlay": out.append("HOST_OVERLAY ()")
    elif block == "play": out.append(f"HOST_PLAY ({idx - play})")
    elif block == "q": out.append(f"HOST_Q ({idx - q})")
    elif block == "native":
        off = idx - nat
        val, n = owner(off)
        out.append(f"HOST_NATIVE ({n} + {off - val})" if off - val else f"HOST_NATIVE ({n})")
    else: sys.exit(f"kept parameter in block {block}: {idx} {name}")
header = """// SynthyBoy - MPC shell: the host parameter list. One line per parameter the host sees, in host order (host index = line number counted from 0).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// A parameter is on this list only if something uses it: a skin definition or a Q-Link binds it, or the plugin talks to the host about it (the Q proxies, the Play proxies and selectors, the pad pressure,
// the overlay instance, the content undo revision). The state of every other parameter travels in the chunk; the host never sees it.
// The skin binds `Parameter N` with N = the host index. THE APPEND RULE: a new host parameter is appended at the END of this file, never inserted or reordered; the skin numbers never move. A parameter that
// leaves is deleted together with its last user (the later lines then move up: scripts/skin-format.py is not enough, run the renumbering in docs/dsp-knowledge/host-parameters.md).
// The line says what the parameter is: HOST_ENGINE (engine key), HOST_NATIVE (an offset of the native UI bank, native_ui_params.h), HOST_PLAY (index in play::kParams), HOST_Q (Q proxy), HOST_PAD, HOST_OVERLAY.
"""
(ROOT / "shell-mpc/host_list.inc").write_text(header + "\n".join(out) + "\n")
print(len(out), counts)
