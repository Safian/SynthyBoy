#!/bin/bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/session-build-photo.sh DEVICE VIEW PHOTO
# A build and a look for another session's branch, in one step: merges origin/develop and the branches of the other worktrees
# (scripts/push-develop.sh --merge-only), builds and installs for DEVICE (k61 or xl) through a build slot, opens the view VIEW
# (a name of `mpc-screen.py list`) and writes its photo to PHOTO.png. Needs MPC_SDK and MPC_TOOLS. Prints the installed package and
# the photo line; exit 1 at the first failing step with its last lines.
set -eu
set -o pipefail
[ "$#" -eq 3 ] || { sed -n 4,8p "$0"; exit 1; }
device=$1; view=$2; photo=$3
case "$device" in k61|xl) ;; *) echo "Expected k61 or xl" >&2; exit 2 ;; esac
mkdir -p "$(dirname "$photo")"
cd "$(git rev-parse --show-toplevel)"
. scripts/slot-lib.sh; sb_slot_init "$PWD"
scripts/push-develop.sh --merge-only
log=$(mktemp)
trap 'rm -f "$log"' EXIT
if ! sb_slot scripts/build-and-install.sh "$device" --jobs 4 >"$log" 2>&1; then
    tail -15 "$log" >&2; exit 1
fi
tail -1 "$log"
screen=.agents/skills/mpc-open-screen/mpc-screen.py
python3 "$screen" --device "$device" open "$view" | tail -1
python3 "$screen" --device "$device" photo "$photo" | tail -1
