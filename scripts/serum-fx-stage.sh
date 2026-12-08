#!/usr/bin/env bash
# SynthyBoy - re-import a factory case and replay one stage of its FX rack against the source captures (identical input), optionally with parameter overrides.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-fx-stage.sh CASE_PRESET.SerumPreset SLOT IN.wav REF.wav [--content-key] [module.key=value ...]
#   Imports the preset into SERUM_FX_WORK_DIR/round4/stage/<name>, replays IN.wav through FX instance slot SLOT (1 based, as in the report) with the overrides and prints
#   the compare lines (spectrum, envelope, level, side/mid) against REF.wav. Needs SERUM_ROOT and SERUM_FX_WORK_DIR. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 4 ]; then sed -n '2,7p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
preset="$1"; slot="$2"; in="$3"; ref="$4"; shift 4
name="$(basename "$preset" .SerumPreset | tr -c 'A-Za-z0-9\n' '_')"
imp="${SERUM_FX_WORK_DIR:?}/round4/stage/$name"
mkdir -p "$imp"
"$root/build-dev/tools/serum-import/synthyboy_serum_import" --in "$preset" --out "$imp" --content-dir "$imp/content" --report --serum-root "${SERUM_ROOT:?}" > /dev/null
sb="$(ls "$imp"/*.sbpreset | head -1)"
out="$imp/replay.wav"; rm -f "$out"
"$root/build-dev/tools/preset-render/synthyboy_fx_replay" "$sb" "$slot" "$in" "$out" --bpm 120 --content-dir "$imp/content" "$@" > /dev/null
python3 "$root/scripts/serum-fx-probe.py" compare "$ref" "$out" | grep -E "spectrum_db|envelope_db|level_delta|side_mid_delta" | tr -d ' \n"'
echo
