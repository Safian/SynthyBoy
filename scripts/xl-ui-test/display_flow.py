#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Probe the live MPC display with eight virtual MIDI notes in the disposable Sbtest project."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager, nullcontext
from pathlib import Path
import re
import shlex
import subprocess
import time

from PIL import Image, ImageChops

from device import NoOverlayPlane, Unavailable, screen_workflow, ssh_options, wait_until
from inventory import inventory
from run import DEVICES, Runner, directory_lock, write
from screen_capture import baked_oscillator
from shard import MODELS, hardware_device

# Upright coordinates. Play uses the ENV plot from env_ui.h and play_rows.h.
# The other regions follow the native graph frames in scripts/control-anchors.json
# and include the screen origin of (0, 110).
GRAPH = {
    "play1": (460, 194, 820, 452),
    "osca": (4, 178, 1276, 346),
    "oscb": (4, 178, 1276, 346),
    "filter1": (8, 178, 1272, 512),
    "lfo1": (8, 190, 964, 554),
}
DEFAULT_VIEWS = ("play1", "osca", "filter1", "lfo1")
CHORD = (48, 52, 55, 59, 62, 65, 69, 72)
PORT = 0


def check_tool(path, elf_machine):
    with path.open("rb") as stream:
        header = stream.read(20)
    if (len(header) != 20 or header[:4] != b"\x7fELF" or header[5] != 1
            or int.from_bytes(header[18:20], "little") != elf_machine):
        raise ValueError(f"{path} is not a compatible little-endian Linux MPC binary")


@contextmanager
def stage_tool(device, path):
    directory = device.remote("mktemp -d /tmp/sb-display-flow.XXXXXX").decode().strip()
    if not re.fullmatch(r"/tmp/sb-display-flow\.[A-Za-z0-9]+", directory):
        raise RuntimeError("unexpected device staging path")
    target = directory + "/seqnote"
    try:
        with path.open("rb") as stream:
            subprocess.run(
                ["ssh", *ssh_options(), *device.control_options, device.host,
                 f"umask 077; cat > {target} && chmod 700 {target}"],
                stdin=stream, capture_output=True, check=True, timeout=20,
            )
        yield target
    finally:
        device.remote(f"rm -f {target}; rmdir {directory}")


def midi_client(device):
    text = device.remote("cat /proc/asound/seq/clients").decode()
    hits = re.findall(r'^Client\s+(\d+)\s*:\s*"MPC 3"[^\n]*\n(.*?)(?=^Client|\Z)',
                      text, re.MULTILINE | re.DOTALL)
    if len(hits) != 1:
        raise Unavailable("expected one MPC 3 ALSA sequencer client")
    client, ports = hits[0]
    if not re.search(rf"^\s*Port\s+{PORT}\s*:", ports, re.MULTILINE):
        raise Unavailable(f"MPC 3 ALSA sequencer port {PORT} is unavailable")
    return int(client)


def read_state(runner, view):
    state = runner.dev.status()
    top = state.get("page_top", "0" if view == "play1" else None)
    if state.get("view") != view or state.get("state") != "visible" or top != "0":
        raise RuntimeError(f"{view}: expected visible root, got {state.get('view')}/{state.get('page_top')}")
    return state


def await_state(runner, view, matches, description, timeout=4):
    return wait_until(lambda: read_state(runner, view), matches, time.monotonic() + timeout,
                      lambda state: Unavailable(f"{view}: {description}, held={state.get('held_keys')}, "
                                                f"frames={state.get('gpu_helper_frames')}"))


def capture(runner, view, name, record, held=None):
    before = read_state(runner, view)
    dev = runner.dev
    host = dev.image()
    try:
        overlay = dev.overlay()
        alpha = overlay.getchannel("A")
        composed = dev.compose(host, overlay)
    except NoOverlayPlane:
        alpha = Image.new("L", host.size)
        composed = host
    after = read_state(runner, view)
    files = {}
    for kind, image in (("primary", host), ("composite", composed), ("alpha", alpha)):
        path = f"{view}.{name}.{kind}.png"
        image.save(runner.out / path)
        files[kind] = path
    record[name] = {"files": files, "before": before, "after": after}
    if before.get("instance_slot") != after.get("instance_slot"):
        raise RuntimeError("the visible plugin instance changed during the grab")
    if held is not None and (before.get("held_keys") != str(held) or after.get("held_keys") != str(held)):
        raise Unavailable(f"{view}: the expected {held} held notes did not enclose the complete frame grab")
    return composed, alpha, after


def changed_pixels(first, second, box):
    channels = ImageChops.difference(first.crop(box), second.crop(box)).split()
    red, green, blue = channels
    return sum(ImageChops.lighter(ImageChops.lighter(red, green), blue).histogram()[9:])


def run_view(runner, view, sender, client, hold, record):
    runner.root(view)
    await_state(runner, view, lambda s: s.get("held_keys") == "0", "requires no pre-existing held notes")
    quiet, _, idle = capture(runner, view, "quiet", record, held=0)
    command = shlex.join([sender, str(client), str(PORT), str(hold), *(str(note) for note in CHORD)])
    with ThreadPoolExecutor(max_workers=1) as pool:
        sending = pool.submit(runner.dev.remote, command, timeout=hold + 10)
        await_state(runner, view, lambda s: s.get("held_keys") == str(len(CHORD)),
                    "virtual MIDI did not reach the visible plugin")
        first, alpha1, first_state = capture(runner, view, "active1", record, held=len(CHORD))
        first_frames = int(first_state["gpu_helper_frames"])
        if not baked_oscillator(first_state):
            wait_until(lambda: read_state(runner, view),
                       lambda s: s.get("held_keys") == str(len(CHORD)) and int(s["gpu_helper_frames"]) > first_frames,
                       time.monotonic() + 2, lambda _: RuntimeError("GPU frame counter did not advance during the chord"))
        second, alpha2, second_state = capture(runner, view, "active2", record, held=len(CHORD))
        sending.result()
    release = await_state(runner, view, lambda s: s.get("held_keys") == "0",
                          "virtual note releases were not observed")
    record["released"] = release
    box = GRAPH[view]
    record["metrics"] = {
        "graph_box": box,
        "quiet_to_active_changed_pixels": changed_pixels(quiet, first, box),
        "active_to_active_changed_pixels": changed_pixels(first, second, box),
        "active_frames_with_graph_alpha": sum(bool(alpha.crop(box).getbbox()) for alpha in (alpha1, alpha2)),
        "active_frames_with_baked_graph": sum(baked_oscillator(s) for s in (first_state, second_state)),
        "gpu_failures_delta": int(release["gpu_failures"]) - int(idle["gpu_failures"]),
        "output_peak_during_grabs": max(float(s["output_peak"])
                                       for name in ("active1", "active2")
                                       for s in (record[name]["before"], record[name]["after"])),
    }
    active = [record[name][when] for name in ("active1", "active2") for when in ("before", "after")]
    if any(s.get("instance_slot") != idle.get("instance_slot") for s in (*active, release)):
        raise RuntimeError("the visible plugin instance changed during the chord")
    if any(s.get("renderer") != "gpu" for s in active) or record["metrics"]["gpu_failures_delta"] != 0:
        raise RuntimeError("GPU renderer inactive or failure counter changed during the view")
    if not record["metrics"]["output_peak_during_grabs"] > 0:
        raise Unavailable("no plugin-to-host output peak during the active frame grabs")
    if record["metrics"]["active_frames_with_baked_graph"] == 2:
        raise Unavailable("held notes left this oscillator on its baked graph. A moving source is needed for animation")
    if record["metrics"]["active_frames_with_graph_alpha"] < 2:
        raise Unavailable("active frames did not both show graph pixels on the overlay plane")
    if not record["metrics"]["active_to_active_changed_pixels"]:
        raise Unavailable("the two active graph samples matched at the 8/255 pixel threshold")


def run_probe(runner, sender, client, hold, report, views):
    cases = report["cases"]
    for view in views:
        record = {"view": view}
        cases.append(record)
        try:
            run_view(runner, view, sender, client, hold, record)
            record["status"] = "PASS"
        except (Unavailable, RuntimeError, ValueError, OSError, subprocess.SubprocessError, KeyError) as error:
            record.update(status="NOT_RUN" if isinstance(error, Unavailable) else "FAIL", error=str(error))
        runner.alive()
        write(runner.out / "results.json", report)
        print(view, record["status"], record.get("error", ""), flush=True)

    if "lfo1" not in views:
        return
    record = {"view": "master", "check": "previous LFO plot region has no overlay alpha"}
    cases.append(record)
    try:
        runner.root("master")
        _, alpha, _ = capture(runner, "master", "after-lfo", record, held=0)
        lfo_observed = cases[-2].get("metrics", {}).get("active_frames_with_graph_alpha", 0) > 0
        record["status"] = "PASS" if lfo_observed and not alpha.crop(GRAPH["lfo1"]).getbbox() else "NOT_RUN"
        if record["status"] == "NOT_RUN":
            record["error"] = ("Master has alpha in the previous LFO region" if lfo_observed
                               else "no preceding LFO graph was confirmed on the overlay plane")
    except (Unavailable, RuntimeError, ValueError, OSError, subprocess.SubprocessError) as error:
        record.update(status="NOT_RUN" if isinstance(error, Unavailable) else "FAIL", error=str(error))
    print("master", record["status"], record.get("error", ""), flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--device", choices=MODELS, required=True)
    parser.add_argument("--tui", type=Path, required=True, help="exact installed Plugin Skins/TUI.json")
    parser.add_argument("--out", type=Path, required=True, help="new directory for PNGs and results.json")
    parser.add_argument("--note-tool", type=Path, required=True, help="compatible seqnote binary for the MPC")
    parser.add_argument("--host")
    parser.add_argument("--tool-dir")
    parser.add_argument("--remote-tui")
    parser.add_argument("--drm-card", type=int)
    parser.add_argument("--hold", type=float, default=8, help="seconds to hold each chord, between 4 and 15")
    parser.add_argument("--view", action="append", choices=GRAPH, help="measure only the selected views")
    parser.add_argument("--no-lock", action="store_true", help="use only when the caller holds the shared MPC lock")
    args = parser.parse_args()
    if not 4 <= args.hold <= 15:
        parser.error("--hold must be between 4 and 15 seconds")
    model = MODELS[args.device]
    args.remote_tui = args.remote_tui or model.tui
    args.capture_overlay = True
    args.out.mkdir(parents=True, exist_ok=False)
    report = {"device": args.device, "notes": CHORD, "cases": [],
              "limits": "Virtual MIDI. Peak is plugin-to-host output. No analog audio or crackle measurement."}
    try:
        check_tool(args.note_tool, model.elf_machine)
        tabs, controls = inventory(args.tui)
        device = hardware_device(args, parser)
        runner = Runner(args, tabs, controls, device)
        name = "k61" if args.device == "key61" else args.device
        lock = nullcontext() if args.no_lock else directory_lock(Path(screen_workflow()["TOOLS"]) / DEVICES[name][3])
        with lock, device.connection():
            runner.boot()
            with stage_tool(device, args.note_tool) as sender:
                run_probe(runner, sender, midi_client(device), args.hold, report, args.view or DEFAULT_VIEWS)
    except (Unavailable, RuntimeError, ValueError, OSError, subprocess.SubprocessError, KeyError) as error:
        report["error"] = str(error)
        print(f"Display probe stopped: {error}", flush=True)
    finally:
        write(args.out / "results.json", report)
    return int(bool(report.get("error")) or any(c["status"] != "PASS" for c in report["cases"]))


if __name__ == "__main__":
    raise SystemExit(main())
