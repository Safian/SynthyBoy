#!/usr/bin/env bash
# SynthyBoy - score settings of the imported unit on probe captures: per settings line the rms of the level difference and of the spectrum difference (ours - source) over the probes.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-probe-grid.sh SETTINGS.txt SLOT OUT_DIR PROBE_DIR:NAME,NAME,... [PROBE_DIR:NAME,NAME,... ...]
#   SETTINGS.txt has one line per candidate: LABEL module.key=value [module.key=value ...] (the --set overrides of scripts/serum-iso-replay.sh; # lines and blank lines are skipped).
#   Every PROBE_DIR holds NAME.SerumPreset and ref/NAME.wav, ref/NAME-in.wav (scripts/serum-comp-static.sh). Prints per candidate: "LABEL level_rms L spectrum_rms S" in dB over all probes
#   of all directories. Needs SERUM_ROOT. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 4 ]; then sed -n '2,8p' "$0"; [ "${1:-}" = "--help" ] && exit 0 || exit 1; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
settings="$1"; slot="$2"; out="$3"; shift 3
while IFS= read -r line; do
    case "$line" in ''|'#'*) continue ;; esac
    read -r -a words <<< "$line"
    label="${words[0]}"; sets=()
    for w in "${words[@]:1}"; do sets+=(--set "$w"); done
    all=""
    for pd in "$@"; do
        dir="${pd%%:*}"; names="${pd#*:}"
        IFS=',' read -r -a ns <<< "$names"
        all+="$(bash "$root/scripts/serum-iso-replay.sh" "$dir" "$out" "${ns[@]}" --slot "$slot" ${sets[@]+"${sets[@]}"} 2>&1 | grep -E '^[A-Za-z0-9_-]+ +spectrum_db' | sed -E 's/^[A-Za-z0-9_-]+ +spectrum_db:([-0-9.e]+),envelope_db:[-0-9.e]+,level_delta_db:([-0-9.e]+),.*/\2 \1/')"$'\n'
    done
    printf '%s' "$all" | awk -v l="$label" 'NF==2 { a += $1 * $1; b += $2 * $2; n++ } END { if (n) printf "%s level_rms %.3f spectrum_rms %.3f (n=%d)\n", l, sqrt(a / n), sqrt(b / n), n }'
done < "$settings"
