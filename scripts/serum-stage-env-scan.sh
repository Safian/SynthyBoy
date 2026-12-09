#!/usr/bin/env bash
# SynthyBoy - identical-input stage score per take for several environment settings (temporary hooks in the code under test), one line per setting.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-stage-env-scan.sh RUN_ROOT STAGES_ROOT WORK_ROOT TABLE "TAKES" "VAR=a VAR2=b" ["VAR=c" ...]
#   TABLE and the roots are those of scripts/serum-stage-routes-table.sh; TAKES is a quoted list ("1 2 3"). For every quoted environment setting the table is scored for every
#   take (routes replayed) and one line "setting | take: spectrum/envelope/level/side-mid per stage ..." is printed. Needs SERUM_ROOT. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 6 ]; then sed -n '2,7p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
run="$1"; stages="$2"; work="$3"; table="$4"; takes="$5"; shift 5
for setting in "$@"; do
    line="$setting |"
    for t in $takes; do
        vals="$(env $setting bash "$root/scripts/serum-stage-routes-table.sh" "$run" "$stages" "$work" "$table" --take "$t" | grep ' routed ' | awk '{printf " %s/%s", $4, $5}')"
        line="$line t$t:$vals"
    done
    echo "$line"
done
