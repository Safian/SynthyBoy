#!/bin/sh
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/device-tap-route.sh DEVICE OUTDIR "X Y PAGE"...
# Taps a route of points on the device (k61|xl) with mpc-screen.py: each step taps X Y only while the tool confirms PAGE (a view id or `list`),
# then saves the photo OUTDIR/step-N.png. Stops at the first step the tool refuses. The route must come from photos of the same start state;
# look at the saved photos afterwards. One summary line; exit 1 on a refused step.
set -eu
[ "$#" -ge 3 ] || { sed -n 4,7p "$0"; exit 1; }
device=$1; out=$2; shift 2
tool="$(dirname "$0")/../.agents/skills/mpc-open-screen/mpc-screen.py"
n=0
for step in "$@"; do
    n=$((n + 1))
    set -- $step
    python3 "$tool" --device "$device" tap "$1" "$2" --page "$3" >"$out/step-$n.log" 2>&1 || { echo "device-tap-route: step $n ($step) refused:"; cat "$out/step-$n.log"; exit 1; }
    sleep 1
    python3 "$tool" --device "$device" photo "$out/step-$n" >>"$out/step-$n.log" 2>&1
done
echo "device-tap-route: $n steps, photos in $out"
