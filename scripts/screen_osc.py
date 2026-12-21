# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Prepare a sample-based Osc B photo in the operator's disposable project."""
import json
import runpy
import sys

from screen_images import ROOT


def prepare_oscillator(dev, row, navigate, sleep, check_view):
    if str(ROOT) not in sys.path:
        sys.path.insert(0, str(ROOT))
    from components.native.choice_list import choice_list as drawer
    from components.native.host_params.host_params import parameter_numbers

    def read(path):
        return json.loads((ROOT / path).read_text(encoding="utf-8"))

    spec = row["prepare"]
    kind = spec["type"]
    family = {"Sample": "sample", "Granular": "grain"}[kind]
    choices = next(p["choices"] for p in read("docs/params.json")["params"] if p["key"] == "osc2.type")
    pack = read("content/factory-samples/contentpack.json")["id"]
    filename = "drum_loop_120bpm.wav"
    anchors = read("scripts/control-anchors.json")
    controls = anchors["screens"][f"osc-{family}-root"]
    skin = runpy.run_path(str(ROOT / "scripts/sync-control-markers.py"))["Skin"](ROOT / "skin")
    parts = skin.tab_parts("Osc B")
    positions = {}
    for control in filter(None, ("Power", "Type and source", spec["detail"])):
        path = controls[control][2]
        bounds = {rect for name, _, rect, *_ in parts if name == path}
        if len(bounds) != 1:
            raise ValueError(f"Cannot locate Osc B {control}")
        x, y, w, h = bounds.pop()
        dx, dy = anchors["origin"]
        positions[control] = (dx + x + w // 2, dy + y + h // 2)

    handles = {key: int(value.split()[-1]) for key, value in drawer._handles().items()}
    source = "kOscAbcSettings + 1"
    source_index = parameter_numbers(source)[source]
    adapter = runpy.run_path(str(ROOT / "scripts/xl-ui-test/device.py"))

    class Reader(adapter["XL"]):
        def __init__(self):
            # Reuse the caller's device, connection and lock on either model.
            self.remote = remote

    def remote(command):
        result = dev._run_remote(command, text=False)
        if result.returncode:
            raise RuntimeError(f"device dump exited {result.returncode}")
        return result.stdout

    reader = Reader()
    navigate(dev, "play1")
    navigate(dev, "oscb")
    sleep(1)
    root = {"capture_view": "oscb", "name": "oscb", "title": "Osc B"}
    initial = dev.status_fields()
    check_view(initial, root)
    slot = initial.get("instance_slot", "")
    if not slot.isdecimal() or not 0 <= int(slot) < 16:
        raise ValueError("Osc B has no visible plugin instance")

    def snapshot():
        try:
            return reader.snapshot(display=True, slot=slot)
        except adapter["Unavailable"] as error:
            raise ValueError(f"Osc B preparation needs a developer parameter dump: {error}") from error

    def tap(x, y):
        if not (0 <= x < 1280 and 0 <= y < 800):
            raise ValueError("Invalid Osc B touch position")
        dev.tap(x, y)
        sleep(.7)

    def verify_root():
        status = dev.status_fields()
        check_view(status, root)
        if status.get("instance_slot") != slot:
            raise ValueError("Osc B plugin instance changed")

    def control_tap(label):
        verify_root()
        tap(*positions[label])

    def page():
        state = snapshot()
        if not dev.on_host_choice_popup():
            raise ValueError("Expected the native source popup")
        return state

    def size(key):
        return drawer._size("choice_list." + key)

    def matches_label(label, text):
        if text == label.casefold():
            return True
        # The host elides long pack IDs in the middle, retaining both ends.
        head, dots, tail = text.partition("...")
        return (label == pack and bool(dots) and len(head) >= 5 and len(tail) >= 7
                and pack.startswith(head) and pack.endswith(tail))

    def choose(label):
        for _ in range(32):
            state = page()
            labels = [state["display"][handles[f"row{i}"]].strip().casefold() for i in range(size("rows"))]
            matches = [i for i, text in enumerate(labels) if matches_label(label, text)]
            if len(matches) == 1:
                tap(size("drawer")[2] // 2, size("row_y") + matches[0] * size("row_height") + size("row_height") // 2)
                return
            if matches or state["vst"][handles["hasNext"]] < .5:
                break
            tap(3 * size("pager_width") // 2, size("pager_y") + drawer._pager_height() // 2)
        raise ValueError(f"Cannot identify {label!r} in Osc B source list: {labels}")

    if snapshot()["engine"]["osc2.on"] < .5:
        control_tap("Power")
    control_tap("Type and source")
    for _ in range(16):
        if page()["vst"][handles["deeper"]] < .5:
            break
        x, y, w, h = size("back_arrow_rect")
        tap(x + w // 2, y + h // 2)
    else:
        raise ValueError("Cannot reach Osc B type list")
    for label in (kind, "PLUGIN CONTENT", "packs", pack, "samples", filename):
        choose(label)
    for _ in range(10):
        sleep(.4)
        state = snapshot()
        if (state["engine"]["osc2.on"] == 1 and state["engine"]["osc2.type"] == choices.index(kind)
                and state["display"][source_index].casefold() == filename[:-4].replace("_", " ")):
            break
    else:
        raise ValueError(f"Could not confirm {kind} / {filename} on Osc B")
    verify_root()
    if spec["detail"]:
        control_tap(spec["detail"])
    check_view(dev.status_fields(), row)
