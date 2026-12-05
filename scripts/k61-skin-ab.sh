#!/bin/bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Key 61: compare saved packages on the device (e.g. two skins with the same plugin binary): per package the plugin's own open
# times (open_ms_total, open_ms_total_ui of the status file) and the tab / sub-tab switch latency (mpc-tab-latency).
# usage: scripts/k61-skin-ab.sh [--rounds N] [--passes N] [--pages 1,2] --out DIR LABEL=PACKAGE_DIR [LABEL=PACKAGE_DIR ...]
#   PACKAGE_DIR  the "Safian - VST - SynthyBoy" folder of a saved build (developer log build: it writes the status file)
#   --rounds N   how many times the whole list is installed and measured, in the given order each time (default 2)
#   --passes N   passes of the tab latency walk per install (default 1); --pages which footer pages (default 1,2)
#   --out DIR    where the raw files go (outside the repository): <label>-r<round>.status, <label>-r<round>.steps, summary.txt
# Takes the device lock for the whole run, taps nothing on a screen that was not confirmed (mpc-open-screen), saves nothing on the
# device. At the end the FIRST package of the list is installed again and the test project is left open on the Play page.
# Prints one summary line per install; exit 1 with the reason when a step fails (the lock is freed, the device is left as it is).
set -u
REPO=$(cd "$(dirname "$0")/.." && pwd)
LOCK=/Users/szabi/Documents/Projects/Safian/.hw-local/mpc-tools/DEVICE-LOCK
D=root@192.168.0.30; SSHO="-o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=8"
SCREEN="python3 $REPO/.agents/skills/mpc-open-screen/mpc-screen.py"
LAT="python3 $REPO/.agents/skills/mpc-tab-latency/mpc-switch-latency.py"
rounds=2; passes=1; pages=1,2; out=; pairs=()
while [ $# -gt 0 ]; do
  case $1 in
    -h|--help) sed -n '5,14p' "$0"; exit 0 ;;
    --rounds) rounds=$2; shift 2 ;;
    --passes) passes=$2; shift 2 ;;
    --pages) pages=$2; shift 2 ;;
    --out) out=$2; shift 2 ;;
    *=*) pairs+=("$1"); shift ;;
    *) echo "k61-skin-ab: unknown argument $1 (see --help)" >&2; exit 2 ;;
  esac
done
[ -n "$out" ] && [ ${#pairs[@]} -ge 1 ] || { sed -n '5,14p' "$0" >&2; exit 2; }
for p in "${pairs[@]}"; do [ -d "${p#*=}/Plugin Skins" ] || { echo "k61-skin-ab: not a package folder: ${p#*=}" >&2; exit 2; }; done
mkdir -p "$out"
mkdir "$LOCK" 2>/dev/null || { echo "k61-skin-ab: the device lock is taken ($LOCK)" >&2; exit 3; }
trap 'rmdir "$LOCK" 2>/dev/null' EXIT
fail() { echo "k61-skin-ab: $*" >&2; exit 1; }
field() { awk -F': ' -v k="$1" '$1 == k { print $2; exit }' "$2"; }

install_open() { # package_dir: install, open the test project on the Play page, wait until the status file has the UI open time
  "$REPO/scripts/k61-install.sh" "$1" > "$out/install.log" 2>&1 || { tail -5 "$out/install.log" >&2; fail "install failed: $1"; }
  # the app restarts after an install: wait until the tool knows the screen (the splash is "unknown"), at most 2 minutes
  for _ in $(seq 1 24); do sleep 5; $SCREEN status 2>/dev/null | grep -q -e 'project selector' -e '^on ' -e 'plugin' && break; done
  sleep 25   # the selector is drawn before the app takes a project (measured: a tap right away is lost in the load)
  $SCREEN open Play > "$out/open.log" 2>&1 || { sleep 30; $SCREEN open Play > "$out/open.log" 2>&1; } || { tail -3 "$out/open.log" >&2; fail "the Play page did not open after the install of $1"; }
}

: > "$out/summary.txt"
for r in $(seq 1 "$rounds"); do
  for p in "${pairs[@]}"; do
    label=${p%%=*}; pkg=${p#*=}
    install_open "$pkg"
    sleep 5
    ssh $SSHO $D 'cat /tmp/synthyboy-overlay-status.txt' > "$out/$label-r$r.status" || fail "could not read the status file"
    $LAT --no-lock --passes "$passes" --pages "$pages" --raw "$out/$label-r$r.steps" > "$out/$label-r$r.latency.txt" 2>&1 || { tail -5 "$out/$label-r$r.latency.txt" >&2; fail "the tab latency walk failed ($label, round $r)"; }
    line="$label round $r: open_ms_total=$(field open_ms_total "$out/$label-r$r.status") open_ms_total_ui=$(field open_ms_total_ui "$out/$label-r$r.status") | $(grep -E '^(tab|sub)[a-z]*: n=' "$out/$label-r$r.latency.txt" | tr '\n' ';')"
    echo "$line" | tee -a "$out/summary.txt"
  done
done
first=${pairs[0]}
install_open "${first#*=}"
echo "k61-skin-ab: ${first%%=*} is installed again, the test project is on the Play page; raw files in $out"
