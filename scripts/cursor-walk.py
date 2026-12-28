#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Walk the hardware cursor over a plugin page of a device and list the control it stands on after each press.

usage: cursor-walk.py start|stop --device xl|k61     restart the app with / without the hardware control shim (loses unsaved work)
       cursor-walk.py walk SCREEN... --device D [--keys "right*20 down*3"] [--from X,Y] [--out DIR]
       cursor-walk.py order TAB                          the order of the stops of a tab of skin/TUI.json (no device)
walk needs five presses or more on two places or more (the page without a ring is the darkest value of each pixel over its pictures). It opens each SCREEN, taps --from (a point that gives a control the focus) when given, presses the keys (up, down, left, right, enter) and names
the control whose focus ring is on the picture, with the plugin's view after the press; --out keeps the pictures.
The shim and the injector come from the device tools (MPC_TOOLS: hwctl for the Key 61, hwctl-xl for the XL)."""
import argparse
import gzip
import importlib.util
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import time

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
# Notes of the cursor keys and of their centre key on the MPC XL on the Private port of its controller, read from the presses of the keys (the Key 61 has no cursor keys); a release is a Note Off.
KEYS = {"right": 0x4F, "left": 0x4E, "up": 0x4C, "down": 0x4D, "enter": 0x6F}
SHIM = {"k61": "hwctl", "xl": "hwctl-xl"}
BIN, FIFO = "/tmp/hwctl-bin", "/tmp/hwctl/hw_0_0_1.fifo"
DROP = "/run/systemd/system/acvs.service.d"
SETTLE_S = 0.35
RING_MIN = 20   # grey levels: the ring of a dropdown shows in its corners only
TOP = 110   # the plugin page starts under the title bar


def tools():
    return Path(os.environ.get("MPC_TOOLS") or subprocess.check_output([sys.executable, str(ROOT / "scripts/workspace_path.py"), "mpc-tools"], text=True).strip())


class Device:
    def __init__(self, name):
        self.name = name
        self.host = subprocess.check_output(["bash", str(ROOT / "scripts/device-env.sh"), name], text=True).strip()
        self.options = subprocess.check_output(["bash", str(ROOT / "scripts/device-env.sh"), "--ssh-options"], text=True).split()

    def run(self, command, data=None):
        done = subprocess.run(["ssh", *self.options, self.host, command], input=data, capture_output=True, timeout=120)
        if done.returncode:
            raise SystemExit(f"cursor-walk: {self.name}: {done.stderr.decode(errors='replace').strip() or done.returncode}")
        return done.stdout


def shim(device, on):
    if on:
        folder = tools() / SHIM[device.name]
        for name in ("hwshim.so", "hwsend"):
            device.run(f"mkdir -p {BIN} && cat > {BIN}/{name}.new && chmod +x {BIN}/{name}.new && mv {BIN}/{name}.new {BIN}/{name}", (folder / name).read_bytes())
        device.run(f"mkdir -p {DROP} && printf '[Service]\\nEnvironment=LD_PRELOAD={BIN}/hwshim.so\\n' > {DROP}/hwctl.conf && rm -rf /tmp/hwctl && systemctl daemon-reload && systemctl restart acvs")
    else:
        device.run(f"rm -f {DROP}/hwctl.conf; rmdir {DROP} 2>/dev/null; systemctl daemon-reload && systemctl restart acvs")


def wait_open(name, seconds=90):
    """After a restart: the test project is open and the plugin answers."""
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        time.sleep(3)
        if not subprocess.run([sys.executable, str(ROOT / ".agents/skills/mpc-open-screen/mpc-screen.py"), "--device", name, "open"], capture_output=True, timeout=60).returncode:
            return 0
    raise SystemExit(f"cursor-walk: {name}: the plugin did not open within {seconds} s of the restart")


def skin():
    page = json.loads((ROOT / "skin/TUI.json").read_text(encoding="utf-8"))
    page = page.get("pageData", page)
    definitions = {}
    for path in [ROOT / "skin/TUI.json", *sorted((ROOT / "skin").glob("defs_*.json"))]:
        data = json.loads(path.read_text(encoding="utf-8"))
        data = data.get("pageData", data)
        data = data.get("componentDefinitions", data)
        definitions.update({item["key"]: item["value"] for item in data.get("localComponentDefinitions", [])})
    return page["tabs"], definitions


def resolve(parent, bounds):
    from scripts.validate_synthyboy_skin import _resolve_rect
    return _resolve_rect(parent, bounds)


def stops(tab, definitions):
    """Every focus stop of a tab in the order of the file: (names from the tab down, rectangle)."""
    found = []

    def walk(entries, rect, path):
        for entry in entries:
            data, bounds = entry["componentData"], entry["bounds"]
            if "bounds" not in bounds:
                continue
            here = resolve(rect, bounds)
            names = path + [data.get("name", "")]
            if data.get("type") == "Focus":
                found.append((path, here))
            elif data.get("type") in definitions:
                walk(definitions[data["type"]]["componentsData"], here, names)
    walk(tab["componentDefinition"]["componentsData"], (0, 0, 1280, 628), [])
    return found


def ring_at(change, places):
    """The stop on whose outline the picture differs from the resting page: `change` is how much brighter each pixel is. The ring lies on the inner edge of its rectangle; a stop is as good as the worst of its four corners
    (the picture of a dropdown covers the rest of its ring) and as its sides."""
    best = (0, None)
    for names, (x, y, w, h) in places:
        x0, y0, x1, y1 = max(round(x), 0), round(y) + TOP, min(round(x + w), 1280), round(y + h) + TOP
        if x1 - x0 < 16 or y1 - y0 < 16 or y1 > 800:
            continue
        corners = [change[r:r + 8, c:c + 8].max() for r in (y0, y1 - 8) for c in (x0, x1 - 8)]
        outside = change[max(y0 - 6, 0):y0 - 2, x0:x1], change[y1 + 2:y1 + 6, x0:x1]
        score = float(min(corners)) - max((float(part.mean()) for part in outside if part.size), default=0) * 4
        sides = min(change[y0:y0 + 4, x0:x1].max(axis=0).mean(), change[y1 - 4:y1, x0:x1].max(axis=0).mean())
        score += float(sides)
        if score > best[0]:
            best = (score, (names, (x0, y0, x1 - x0, y1 - y0)))
    return best


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=("start", "stop", "walk", "order"))
    parser.add_argument("screens", nargs="*")
    parser.add_argument("--device", choices=("xl", "k61"))
    parser.add_argument("--keys", default="right*20")
    parser.add_argument("--from", dest="start")
    parser.add_argument("--out", type=Path)
    options = parser.parse_args()
    if options.command == "order":
        tabs, definitions = skin()
        for tab in tabs:
            if tab["tabName"] in options.screens:
                for names, rect in stops(tab, definitions):
                    print(" ".join(f"{round(value):4d}" for value in rect), " > ".join(names))
                break
        return 0
    if options.device is None:
        parser.error("name the device: --device xl or k61")
    if options.device == "k61":
        parser.error("the Key 61 has no cursor keys")
    device = Device(options.device)
    if options.command in ("start", "stop"):
        shim(device, options.command == "start")
        return wait_open(options.device)
    keys = [name for item in options.keys.split() for name in [item.split("*")[0]] * int((item.split("*") + ["1"])[1])]
    spec = importlib.util.spec_from_file_location("mpc_screen", ROOT / ".agents/skills/mpc-open-screen/mpc-screen.py")
    screen = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(screen)
    rotation = screen.DEVICES[options.device]["rotation"] if hasattr(screen, "DEVICES") else screen.PROFILES[options.device]["rotation"]
    tabs, definitions = skin()
    touch = {"xl": "/tmp/xtouch", "k61": "/tmp/mtouch"}[options.device]
    for name in options.screens:
        tab = next((tab for tab in tabs if tab["tabName"].lower() == name.lower()), None) or parser.error(f"no tab {name!r} in the skin")
        places = list({tuple(rect): (names, rect) for names, rect in reversed(stops(tab, definitions))}.values())
        subprocess.run([sys.executable, str(ROOT / ".agents/skills/mpc-open-screen/mpc-screen.py"), "--device", options.device, "open", name], check=True, stdout=subprocess.DEVNULL, timeout=40)
        if options.start:
            device.run(f"{touch} tap {options.start.replace(',', ' ')}")
            time.sleep(0.5)
        shot = "for c in /dev/dri/card*; do /tmp/drmgrab $c 2>/dev/null >/tmp/w.raw && [ -s /tmp/w.raw ] && break; done; gzip -1 -c /tmp/w.raw > /tmp/cursor-walk/%d.gz; grep -m1 '^state:' /tmp/synthyboy-overlay-status.txt > /tmp/cursor-walk/%d.txt; grep -m1 '^view:' /tmp/synthyboy-overlay-status.txt >> /tmp/cursor-walk/%d.txt"
        lines = ["rm -rf /tmp/cursor-walk; mkdir -p /tmp/cursor-walk", shot % (0, 0, 0)]
        for index, key in enumerate(keys, 1):
            note = f"{KEYS[key]:02x}"
            lines += [f"{BIN}/hwsend -f {FIFO} -d 40 '90 {note} 7f' '80 {note} 00'", f"sleep {SETTLE_S}", shot % (index, index, index)]
        device.run("\n".join(lines))
        import io
        import tarfile
        archive = tarfile.open(fileobj=io.BytesIO(device.run("cd /tmp/cursor-walk && tar cf - . && rm -rf /tmp/cursor-walk /tmp/w.raw")))
        files = {Path(member.name).name: archive.extractfile(member).read() for member in archive if member.isfile()}
        print(f"== {name}")
        pictures = [screen.decode_raw(gzip.decompress(files[f"{index}.gz"]), rotation) for index in range(len(keys) + 1)]
        frames = np.stack([np.asarray(picture, dtype=np.int16)[:, :, 1] for picture in pictures])
        rest = np.sort(frames, axis=0)[1]   # the ring is brighter than the page; a cursor that stays on one control must not become part of the resting page
        for index, key in enumerate(["-"] + keys):
            picture = pictures[index]
            score, place = ring_at(np.maximum(frames[index] - rest, 0), places)
            state = " ".join(re.sub(r"^\w+: *", "", line)[:40] for line in files[f"{index}.txt"].decode().splitlines())
            where = f"{place[1][0]:4d} {place[1][1]:4d} {place[1][2]:4d} {place[1][3]:4d}  {' > '.join(place[0])}" if place and score >= RING_MIN else f"no ring ({score:.0f})"
            print(f"{index:3d} {key:6s} {where}   [{state}]")
            if options.out:
                options.out.mkdir(parents=True, exist_ok=True)
                picture.save(options.out / f"{name.replace(' ', '_')}-{index:02d}.png")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
