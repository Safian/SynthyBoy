#!/usr/bin/env bash
# SynthyBoy - scan one module key of an identical-input stage replay and print the stage score per value.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-replay-scan.sh WORK_DIR STAGE SLOT MODULE.KEY V1 [V2 ...] [-- EXTRA_REPLAY_ARG ...]
#   WORK_DIR is the iso directory of a stage (ref/<STAGE>-in.wav, ref/<STAGE>.wav, out/imp-<STAGE>/*.sbpreset), SLOT the instance slot of the replay, MODULE.KEY the key set to every value.
#   Prints "VALUE spectrum envelope level side_mid" per value (ours minus source, dB). Needs build-dev/tools/preset-render/synthyboy_fx_replay. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 5 ]; then sed -n '2,7p' "$0"; [ $# -ge 1 ] && exit 0 || exit 1; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
work="$1"; stage="$2"; slot="$3"; key="$4"; shift 4
values=()
while [ $# -gt 0 ] && [ "$1" != "--" ]; do values+=("$1"); shift; done
[ "${1:-}" = "--" ] && shift
preset="$(ls "$work"/out/imp-"$stage"/*.sbpreset | head -1)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
for v in "${values[@]}"; do
    rm -f "$tmp/o.wav"
    "$root/build-dev/tools/preset-render/synthyboy_fx_replay" "$preset" "$slot" "$work/ref/$stage-in.wav" "$tmp/o.wav" --bpm 120 "$@" "$key=$v" > /dev/null 2>&1 || { echo "replay failed at $v" >&2; exit 1; }
    s="$(python3 "$root/scripts/serum-fx-probe.py" compare "$work/ref/$stage.wav" "$tmp/o.wav" | tr -d ' ",{}\n')"
    echo "$v $s"
done
