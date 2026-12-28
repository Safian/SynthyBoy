#!/usr/bin/env bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Usage: scripts/capture-gated.sh start DEVICE SCREEN DIR   start `mpc-screen.py capture SCREEN` in the background and wait until it asks
#                                                           for the confirmation (or ends); prints its output, which names the photo to inspect
#        scripts/capture-gated.sh save SCREEN DIR           confirm: the photo is saved and published; prints the result
#        scripts/capture-gated.sh reject SCREEN DIR         refuse: nothing is saved
#
# For a prepared screen captured without a terminal (an agent looks at the photo between start and save). DIR is a scratch folder outside
# the repository for the log and the gate file. Needs pty-gate (shared agent tools) on PATH or in ~/.agents/tools.
# Exit codes: 0 done, 1 the capture failed or was refused, 2 usage.

set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
gate_tool="$(command -v pty-gate || echo "$HOME/.agents/tools/pty-gate")"

check_name() {
    [[ "$1" =~ ^[a-zA-Z0-9_]+$ ]] || { echo "Invalid screen name" >&2; exit 2; }
}
case "${1-}" in
    start)
        [ $# -eq 4 ] || { sed -n '5,7p' "$0"; exit 2; }
        device=$2; name=$3; dir=$4
        check_name "$name"
        mkdir -p "$dir"
        rm -f "$dir/$name.log" "$dir/$name.exit" "$dir/$name.gate" "$dir/$name.gate.reject"
        ( rc=0
          "$gate_tool" --prompt 'Enter [a-z0-9_]+ to save' --answer "$name" --gate "$dir/$name.gate" --log "$dir/$name.log" --timeout 900 -- \
              python3 "$root/.agents/skills/mpc-open-screen/mpc-screen.py" --device "$device" capture "$name" </dev/null || rc=$?
          echo "$rc" > "$dir/$name.exit.tmp"
          mv "$dir/$name.exit.tmp" "$dir/$name.exit" ) >/dev/null 2>&1 &
        for _ in $(seq 1 1200); do
            { [ -f "$dir/$name.exit" ] || grep -q 'to save' "$dir/$name.log" 2>/dev/null; } && break
            sleep 0.1
        done
        if [ -f "$dir/$name.log" ]; then cat "$dir/$name.log"; fi
        [ ! -f "$dir/$name.exit" ] || exit "$(cat "$dir/$name.exit")"
        grep -q 'to save' "$dir/$name.log" || { echo "capture-gated: no confirmation prompt" >&2; exit 1; }
        ;;
    save|reject)
        [ $# -eq 3 ] || { sed -n '5,7p' "$0"; exit 2; }
        name=$2; dir=$3
        check_name "$name"
        if [ "$1" = save ]; then touch "$dir/$name.gate"; else touch "$dir/$name.gate.reject"; fi
        for _ in $(seq 1 1800); do [ -f "$dir/$name.exit" ] && break; sleep 0.1; done
        [ -f "$dir/$name.exit" ] || { echo "capture-gated: timed out waiting for $name" >&2; exit 1; }
        tail -1 "$dir/$name.log"
        [ "$1" = save ] && exit "$(cat "$dir/$name.exit")"
        exit 1
        ;;
    *) sed -n '5,7p' "$0"; exit 2 ;;
esac
