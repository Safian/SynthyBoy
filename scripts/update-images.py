#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/update-images.py --device k61|xl [--no-build] [--jobs N] [--plain-only] [--list] [SCREEN...]

Full update of the hardware screen photos: builds the developer package of this checkout for the device, installs it, opens the
test project and captures every screen of scripts/screen-catalog.json with `mpc-screen.py capture` (photo, catalog record
and numbered manual together), then runs the freshness check.

  SCREEN...     only these catalog names (default: every screen)
  --no-build    the package of this checkout is already installed: capture only
  --jobs N      compile jobs of the build (default 4)
  --plain-only  only the screens the tool can open by itself (no confirm_photo, no list_open, no page_top, no status_is "yes")
  --list        print the plain and the prepared screen names and exit

Plain screens run unattended. A prepared screen (confirm_photo, list_open, page_top or a status_is "yes") shows a state the tool cannot reach or tell apart by
itself: the script prints the state its manual entry describes, waits for Enter, and the capture then asks for the screen name
after showing the photo path. Without a terminal the prepared screens are skipped and listed.
One line per screen; exit 1 when a capture failed, a screen was skipped or the freshness check still reports a screen."""
import argparse
import json
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / ".agents/skills/mpc-open-screen/mpc-screen.py"


def build(device, jobs):
    command = [str(ROOT / "scripts/slot-run.sh"), str(ROOT / f"scripts/build-{device}.sh"), "--jobs", str(jobs), "--open", "Play"]
    run = subprocess.run(command, stdin=subprocess.DEVNULL, capture_output=True, text=True)
    lines = (run.stdout + run.stderr).strip().splitlines()
    if run.returncode != 0:
        print("\n".join(lines[-25:]))
        print("update-images: build or install failed")
        return False
    print("update-images: " + next((line for line in reversed(lines) if "installed" in line), "installed"))
    return True


def capture(device, name, interactive):
    command = [sys.executable, str(TOOL), "--device", device, "capture", name]
    if interactive:
        return subprocess.run(command).returncode == 0, ""
    run = subprocess.run(command, stdin=subprocess.DEVNULL, capture_output=True, text=True)
    return run.returncode == 0, ((run.stdout + run.stderr).strip().splitlines() or [""])[-1]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--device", choices=("k61", "xl"), required=True)
    parser.add_argument("--no-build", action="store_true")
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--plain-only", action="store_true")
    parser.add_argument("--list", action="store_true")
    parser.add_argument("screens", nargs="*")
    args = parser.parse_args()

    catalog = json.loads((ROOT / "scripts/screen-catalog.json").read_text(encoding="utf-8"))["screens"]
    known = [row["name"] for row in catalog]
    unknown = [name for name in args.screens if name not in known]
    if unknown:
        parser.error("not in the catalog: " + " ".join(unknown))
    wanted = [row for row in catalog if not args.screens or row["name"] in args.screens]
    plain = [row["name"] for row in wanted if not row.get("confirm_photo") and not row.get("list_open") and not row.get("page_top") and "yes" not in row.get("status_is", {}).values()]
    prepared = [row["name"] for row in wanted if row["name"] not in plain]
    if args.list:
        print("plain: " + " ".join(plain))
        print("prepared: " + " ".join(prepared))
        return 0

    if not args.no_build and not build(args.device, args.jobs):
        return 1

    failed, skipped = [], []
    for name in plain:
        ok, last = capture(args.device, name, False)
        print(f"ok      {name}" if ok else f"FAILED  {name}: {last}", flush=True)
        if not ok:
            failed.append(name)

    if prepared and not args.plain_only:
        if not sys.stdin.isatty():
            skipped = prepared
        else:
            reference = json.loads((ROOT / "docs/usermanual/controls/controls.json").read_text(encoding="utf-8"))["screens"]
            notes = {screen["image"]: screen.get("note", "") for screen in reference}
            for name in prepared:
                print(f"\n{name}: {notes.get(name, '')}")
                if input("Prepare this state on the device, then press Enter (s to skip): ").strip().lower() == "s":
                    skipped.append(name)
                    continue
                ok, _ = capture(args.device, name, True)
                print(f"ok      {name}" if ok else f"FAILED  {name}", flush=True)
                if not ok:
                    failed.append(name)

    fresh = subprocess.run([sys.executable, str(ROOT / "scripts/screen_freshness.py")], capture_output=True, text=True)
    stale = (fresh.stdout + fresh.stderr).strip().splitlines()
    print(f"update-images: {len(plain) + len(prepared) - len(failed) - len(skipped)} captured, {len(failed)} failed, "
          f"{len(skipped)} skipped" + (": " + " ".join(skipped) if skipped else ""))
    if fresh.returncode != 0 and stale:
        print(stale[0])
    return 1 if failed or skipped or fresh.returncode != 0 else 0


if __name__ == "__main__":
    sys.exit(main())
