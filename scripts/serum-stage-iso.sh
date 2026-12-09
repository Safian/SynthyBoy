#!/usr/bin/env bash
# SynthyBoy - identical-input comparison of one stage of a cumulative stages directory: the capture of the previous stage is replayed through the imported slot.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-stage-iso.sh STAGES_DIR PREV_NAME STAGE_NAME SLOT [--set module.key=value ...]
#   STAGES_DIR holds PREV_NAME.SerumPreset / ref/PREV_NAME.wav (the input) and STAGE_NAME.SerumPreset / ref/STAGE_NAME.wav (the source capture with the stage on); SLOT is the replay slot of the stage.
#   Work files go to STAGES_DIR/iso/. Prints the line of scripts/serum-iso-replay.sh (ours - source: spectrum, envelope, level, side-mid, then the level change of the stage). Needs SERUM_ROOT. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 4 ]; then sed -n '2,7p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"; prev="$2"; stage="$3"; slot="$4"; shift 4
iso="$dir/iso"; mkdir -p "$iso/ref"
cp "$dir/$stage.SerumPreset" "$iso/$stage.SerumPreset"
cp "$dir/ref/$stage.wav" "$iso/ref/$stage.wav"
cp "$dir/ref/$prev.wav" "$iso/ref/$stage-in.wav"
bash "$root/scripts/serum-iso-replay.sh" "$iso" "$iso/out" "$stage" --slot "$slot" "$@"
