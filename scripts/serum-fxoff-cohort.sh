#!/usr/bin/env bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-fxoff-cohort.sh OUT_DIR REF_DIR [--ids a,b,...] [--takes] [--tier high|low|both]
#   FX-off score of the calibration cases of the manifest (default ids: every case whose cohort is `calibration`, never a holdout case) through
#   scripts/serum-fxoff-cases.py; saved FX-off references are looked up in REF_DIR (a missing one is captured and saved there).
#   Needs SERUM_ROOT, SERUM_REFERENCE_RUNNER, jq and the built importer / render tools. Prints the lines of serum-fxoff-cases.py.
set -euo pipefail
if [[ $# -lt 2 || $1 == --help ]]; then sed -n 4,8p "$0"; exit 0; fi
out=$1 refs=$2
shift 2
here=$(cd "$(dirname "$0")" && pwd)
ids=""
args=()
while [[ $# -gt 0 ]]; do
  case $1 in
    --ids) ids=$2; shift 2 ;;
    *) args+=("$1"); shift ;;
  esac
done
if [[ -z $ids ]]; then
  ids=$(jq -r '[.cases[] | select(.cohort == "calibration") | .id] | join(",")' "$here/../tools/preset-render/serum-factory-holdout.json")
fi
exec python3 "$here/serum-fxoff-cases.py" "$out" --ids "$ids" --ref-dir "$refs" ${args[@]+"${args[@]}"}
