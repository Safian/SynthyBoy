#!/bin/bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Key 61: install a saved package, wait until the app is up again, open the test project and one screen, optionally take its picture.
# usage: scripts/k61-install-open.sh PACKAGE_DIR SCREEN [PHOTO_OUT]
#   PACKAGE_DIR  the "Safian - VST - SynthyBoy" folder of a saved build (developer log build: the screen check needs its status file)
#   SCREEN       a tab name or view id of mpc-open-screen ("Play", "LFO 9")
#   PHOTO_OUT    path without extension: PHOTO_OUT.png is what the owner sees
# The caller holds the device lock. Taps nothing on a screen that was not confirmed (mpc-open-screen), saves nothing on the device.
# Prints the last line of the screen tool; exit 1 when the install fails or the screen does not open (the tool's message says why).
set -u
case ${1:-} in -h|--help|"") sed -n '5,11p' "$0"; exit 0 ;; esac
[ $# -ge 2 ] || { sed -n '5,11p' "$0" >&2; exit 2; }
. "$(dirname "$0")/k61-screen-lib.sh" || exit 1
. "$REPO/scripts/device-env.sh" || exit 1
pkg=$1; target=$2; photo=${3:-}
SB_DEVICE_LOCK_HELD=1 device_lock_acquire k61 || exit 1
log=$(mktemp) || exit 1
trap 'rm -f "$log"' EXIT
SB_DEVICE_LOCK_HELD=1 "$REPO/scripts/k61-install.sh" "$pkg" > "$log" 2>&1 || { tail -5 "$log" >&2; echo "k61-install-open: install failed: $pkg" >&2; exit 1; }
# the app restarts after an install: wait until the tool knows the screen (the splash is "unknown"), at most 2 minutes
for _ in $(seq 1 24); do sleep 5; screen status 2>/dev/null | grep -q -e 'project selector' -e 'plugin' && break; done
sleep 25   # the selector is drawn before the app takes a project (measured: a tap right away is lost in the load)
args=(open "$target"); [ -n "$photo" ] && args+=(--photo "$photo")
screen "${args[@]}" > "$log" 2>&1 || { sleep 30; screen "${args[@]}" > "$log" 2>&1; }
rc=$?
tail -1 "$log"
exit $rc
