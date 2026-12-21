#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/update-images.py --device k61|xl [--no-build] [--jobs N] [--plain-only] [--list] [--all | SCREEN...]

Refresh stale hardware screen photos: builds the developer package of this checkout for the device, installs it, opens the
test project and captures selected screens from scripts/screen-catalog.json with `mpc-screen.py capture` (photo, catalog record
and numbered manual together), then runs the freshness check.

  SCREEN...     recapture these catalog names even when fresh (default: stale screens)
  --all         explicitly recapture the full catalog
  --no-build    the package of this checkout is already installed: capture only
  --jobs N      compile jobs of the build (default 4)
  --plain-only  only the screens the tool can open by itself (no confirm_photo, no list_open, no page_top, no status_is "yes")
  --list        print the plain and the prepared screen names and exit
  --catalog     list views, preparation flags and manual notes without a device (default: all)
  --prepared    show only prepared screens in --catalog

Plain screens run unattended. A prepared screen (confirm_photo, list_open, page_top or a status_is "yes") shows a state the tool cannot reach or tell apart by
itself: the script prints the state its manual entry describes, waits for Enter, and the capture then asks for the screen name
after showing the photo path. Without a terminal the prepared screens are skipped and listed.
One line per screen; exit 1 when a capture failed, a screen was skipped or the freshness check still reports a screen."""
import argparse
from contextlib import redirect_stderr, redirect_stdout
import importlib.util
import io
import json
import subprocess
import sys
import time
from pathlib import Path

import screen_capture
import screen_freshness

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / ".agents/skills/mpc-open-screen/mpc-screen.py"


def load_mpc_screen():
    spec = importlib.util.spec_from_file_location("mpc_screen", TOOL)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def build(device, jobs):
    command = [str(ROOT / "scripts/slot-run.sh"), str(ROOT / "scripts/build-and-install.sh"), device, "--jobs", str(jobs), "--open", "Play"]
    run = subprocess.run(command, stdin=subprocess.DEVNULL, capture_output=True, text=True)
    lines = (run.stdout + run.stderr).strip().splitlines()
    if run.returncode != 0:
        print("\n".join(lines[-25:]))
        print("update-images: build or install failed")
        return False
    print("update-images: " + next((line for line in reversed(lines) if "installed" in line), "installed"))
    return True


def capture(mpc_screen, dev, device, name, interactive, prepare=False):
    def run():
        screen_capture.capture(dev, device, name, False, mpc_screen.TOOLS, mpc_screen.SHOT_DIR,
                               mpc_screen.navigate, time.sleep, prepare=prepare)

    if interactive:
        try:
            run()
            return True, ""
        except (OSError, ValueError, SystemExit) as error:
            print(f"mpc-screen: capture failed: {error}", flush=True)
            return False, str(error)
    buf = io.StringIO()
    try:
        with redirect_stdout(buf), redirect_stderr(buf):
            run()
        return True, ((buf.getvalue().strip().splitlines()) or [""])[-1]
    except (OSError, ValueError, SystemExit) as error:
        lines = buf.getvalue().strip().splitlines()
        return False, str(error) or (lines[-1] if lines else "")


def manual_notes():
    reference = json.loads((ROOT / "docs/usermanual/controls/controls.json").read_text(encoding="utf-8"))
    return {screen["image"]: screen.get("note", "") for screen in reference["screens"]}


def preparation_flags(row):
    flags = [key for key in ("confirm_photo", "list_open", "page_top") if row.get(key)]
    if "yes" in row.get("status_is", {}).values():
        flags.append("status_is")
    return flags


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--device", choices=("k61", "xl"))
    parser.add_argument("--no-build", action="store_true")
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--plain-only", action="store_true")
    parser.add_argument("--all", action="store_true")
    display = parser.add_mutually_exclusive_group()
    display.add_argument("--list", action="store_true")
    display.add_argument("--catalog", action="store_true")
    parser.add_argument("--prepared", action="store_true")
    parser.add_argument("screens", nargs="*")
    args = parser.parse_args()

    if not (args.device or args.catalog or args.list):
        parser.error("--device is required for capture")
    if args.prepared and not args.catalog:
        parser.error("--prepared requires --catalog")
    catalog = json.loads((ROOT / "scripts/screen-catalog.json").read_text(encoding="utf-8"))["screens"]
    known = [row["name"] for row in catalog]
    unknown = [name for name in args.screens if name not in known]
    if unknown:
        parser.error("not in the catalog: " + " ".join(unknown))
    if args.all and args.screens:
        parser.error("--all cannot be combined with screen names")
    selected = set(known if args.all or (args.catalog and not args.screens) else args.screens)
    if not selected and not args.catalog:
        selected, _, _ = screen_freshness.photo_requirements(screen_freshness.default_base(), catalog)
    wanted = [row for row in catalog if row["name"] in selected]
    plain, prepared = [], []
    notes = manual_notes() if args.catalog else {}
    for row in wanted:
        name = row["name"]
        flags = preparation_flags(row)
        (prepared if flags else plain).append(name)
        if args.catalog and (flags or not args.prepared):
            if row.get("pending"):
                flags.append("pending")
            note = " ".join(notes.get(name, "").splitlines())
            print(f'{name} | view {row.get("capture_view")} | {",".join(flags)} | {note}')
    if args.catalog:
        return 0
    if args.list:
        print("plain: " + " ".join(plain))
        print("prepared: " + " ".join(prepared))
        return 0

    can_capture = plain or (prepared and not args.plain_only and sys.stdin.isatty())
    if can_capture and not args.no_build and not build(args.device, args.jobs):
        return 1

    failed, skipped = [], []
    if can_capture:
        mpc_screen = load_mpc_screen()
        tab_order = {view: idx for idx, (view, _, _, _) in enumerate(mpc_screen.TABS)}
        view_of = {row["name"]: row.get("capture_view") for row in wanted}
        plain_ordered = sorted(plain, key=lambda n: tab_order.get(view_of.get(n), 999))
        dev = mpc_screen.Device(mpc_screen.PROFILES[args.device])
        with dev.open_session():
            for name in plain_ordered:
                ok, last = capture(mpc_screen, dev, args.device, name, False)
                print(f"ok      {name}" if ok else f"FAILED  {name}: {last}", flush=True)
                if not ok:
                    failed.append(name)

            if prepared and not args.plain_only:
                if not sys.stdin.isatty():
                    skipped = prepared
                else:
                    notes = manual_notes()
                    automatic = {row["name"] for row in wanted if row.get("prepare")}
                    for name in prepared:
                        print(f"\n{name}: {notes.get(name, '')}")
                        prompt = "Prepare this state on the device, then press Enter (s to skip): "
                        if name in automatic:
                            prompt = "Enter for manual capture, a to change Osc B in disposable Sbtest, s to skip: "
                        answer = input(prompt).strip().lower()
                        if answer == "s":
                            skipped.append(name)
                            continue
                        ok, _ = capture(mpc_screen, dev, args.device, name, True, prepare=name in automatic and answer == "a")
                        print(f"ok      {name}" if ok else f"FAILED  {name}", flush=True)
                        if not ok:
                            failed.append(name)
    elif prepared and not args.plain_only and not sys.stdin.isatty():
        skipped = prepared

    fresh = subprocess.run([sys.executable, str(ROOT / "scripts/screen_freshness.py")], capture_output=True, text=True)
    stale = (fresh.stdout + fresh.stderr).strip().splitlines()
    print(f"update-images: {len(plain) + (0 if args.plain_only else len(prepared)) - len(failed) - len(skipped)} captured, {len(failed)} failed, "
          f"{len(skipped)} skipped" + (": " + " ".join(skipped) if skipped else ""))
    if fresh.returncode != 0 and stale:
        print(stale[0])
    return 1 if failed or skipped or fresh.returncode != 0 else 0


if __name__ == "__main__":
    sys.exit(main())
