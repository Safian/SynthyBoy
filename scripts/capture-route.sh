#!/usr/bin/env bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/capture-route.sh DEVICE DIR [--save PREVIOUS] NAME ["X Y PAGE"...]
# One step of a series of prepared screens: confirms the waiting gated capture PREVIOUS (its photo was looked at), taps the route to the
# next state with scripts/device-tap-route.sh and starts the gated capture of NAME (scripts/capture-gated.sh), which prints the photo
# to look at. The last screen of a series is confirmed with `scripts/capture-gated.sh save NAME DIR`. Exit 1 when a step fails.
set -euo pipefail
[ "$#" -ge 3 ] || { sed -n 4,7p "$0"; exit 1; }
here=$(dirname "$0")
device=$1; dir=$2; shift 2
if [ "$1" = "--save" ]; then
    [ "$#" -ge 3 ] || { sed -n 4,7p "$0"; exit 1; }
    "$here/capture-gated.sh" save "$2" "$dir"
    shift 2
fi
name=$1; shift
mkdir -p "$dir/route"
[ "$#" -eq 0 ] || "$here/device-tap-route.sh" "$device" "$dir/route" "$@"
"$here/capture-gated.sh" start "$device" "$name" "$dir" | tail -4
