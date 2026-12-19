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

case "${1-}" in
    start)
        [ $# -eq 4 ] || { sed -n '5,7p' "$0"; exit 2; }
        device=$2; name=$3; dir=$4
        mkdir -p "$dir"
        rm -f "$dir/$name.log" "$dir/$name.exit"
        ( "$gate_tool" --prompt 'Enter [a-z0-9_]+ to save' --answer "$name" --gate "$dir/$name.gate" --log "$dir/$name.log" --timeout 900 -- \
              python3 "$root/.agents/skills/mpc-open-screen/mpc-screen.py" --device "$device" capture "$name" </dev/null >/dev/null 2>&1
          echo $? > "$dir/$name.exit" ) >/dev/null 2>&1 &
        for _ in $(seq 1 60); do
            { [ -f "$dir/$name.exit" ] || grep -q 'to save' "$dir/$name.log" 2>/dev/null; } && break
            sleep 2
        done
        cat "$dir/$name.log"
        [ ! -f "$dir/$name.exit" ] || exit "$(cat "$dir/$name.exit")"
        ;;
    save|reject)
        [ $# -eq 3 ] || { sed -n '5,7p' "$0"; exit 2; }
        name=$2; dir=$3
        [ "$1" = save ] && touch "$dir/$name.gate" || touch "$dir/$name.gate.reject"
        for _ in $(seq 1 90); do [ -f "$dir/$name.exit" ] && break; sleep 2; done
        tail -1 "$dir/$name.log"
        [ "$1" = save ] && exit "$(cat "$dir/$name.exit")"
        exit 1
        ;;
    *) sed -n '5,7p' "$0"; exit 2 ;;
esac
