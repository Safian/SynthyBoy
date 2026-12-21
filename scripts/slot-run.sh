#!/usr/bin/env bash
# SynthyBoy - slot-run.sh: runs one command in a heavy-job slot of the machine (scripts/slot-lib.sh), for callers that are not shell scripts.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Usage: scripts/slot-run.sh COMMAND [ARG...]
# The command runs directly when the machine has no buildslot.sh, when SB_NO_SLOT=1, or when the caller already holds a slot. Exit code: the command's.
set -eu
case "${1:-}" in ""|-h|--help) sed -n '6,7p' "$0" | sed 's/^# \{0,1\}//'; exit 2 ;; esac
root=$(cd "$(dirname "$0")/.." && pwd)
. "$root/scripts/slot-lib.sh"
sb_slot_init "$root"
sb_slot "$@"
