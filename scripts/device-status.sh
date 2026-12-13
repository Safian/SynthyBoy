#!/bin/bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# usage: scripts/device-status.sh [--device xl|k61] [REGEX]
# Prints the lines of the plugin's status file on the device (/tmp/synthyboy-overlay-status.txt) that match REGEX (grep -E; default: every line), one per line.
# Read only. MPC_TOOLS must name the folder with devices.env when this runs from a worktree.
set -u
case ${1:-} in -h|--help) sed -n '5,7p' "$0"; exit 0 ;; esac
device=xl
if [ "${1:-}" = "--device" ]; then device=$2; shift 2; fi
case $device in
  xl) hostvar=MPC_XL_HOST ;;
  k61) hostvar=MPC_K61_HOST ;;
  *) echo "device-status: --device is xl or k61" >&2; exit 2 ;;
esac
REPO=$(cd "$(dirname "$0")/.." && pwd)
host=$(bash "$REPO/scripts/device-env.sh" $hostvar) || exit 2
pattern=${1:-.}
ssh -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=8 -o PreferredAuthentications=publickey,none "$host" "grep -E '$pattern' /tmp/synthyboy-overlay-status.txt"
