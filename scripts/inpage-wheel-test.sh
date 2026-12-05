#!/bin/bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# usage: scripts/inpage-wheel-test.sh VIEW OPEN_X OPEN_Y OUT_BASE
# Measurement "data wheel on the in-page list panel", Key 61 only (the caller installed a probe build with the panel, started the hwctl shim with `hwctl.sh start`, opened the project and holds
# the device lock). VIEW is the page the plugin reports (checked). One tap at OPEN_X OPEN_Y opens a list; then three wheel clicks (`b0 64 01`), later the wheel push (note 111) go through
# hwctl.sh raw. After every step: the plugin's list lines (list_inpage, host_writes, last_write_offset / value) and a picture OUT_BASE-<open|turn3|push>.png. The list is closed at the
# end by one tap beside the drawer (900 400). Exit 1 on a refused step. MPC_TOOLS must name the folder with devices.env and hwctl/hwctl.sh.
set -u
case ${1:-} in -h|--help|"") sed -n '5,9p' "$0"; exit 0 ;; esac
[ $# -eq 4 ] || { sed -n '5,5p' "$0" >&2; exit 2; }
view=$1; ox=$2; oy=$3; base=$4
REPO=$(cd "$(dirname "$0")/.." && pwd)
H="$MPC_TOOLS/hwctl/hwctl.sh"
screen() { python3 "$REPO/.agents/skills/mpc-open-screen/mpc-screen.py" --device k61 "$@"; }
st() { bash "$REPO/scripts/device-status.sh" --device k61 '^state|^list_inpage|^choice_list_open' | tr '\n' ' '; echo; }
host=$(bash "$REPO/scripts/device-env.sh" MPC_K61_HOST) || exit 2
devtap() { ssh -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=8 "$host" "/tmp/mtouch tap $1 $2"; }
shown=$(screen status | sed -n 's/^plugin page: //p')
[ "$shown" = "$view" ] || { echo "inpage-wheel-test: the plugin page is '${shown:-none}', not $view" >&2; exit 1; }
echo "before: $(st)"
devtap "$ox" "$oy"; sleep 2
echo "open:   $(st)"; screen photo "$base-open" >/dev/null
sh "$H" raw "b0 64 01" "b0 64 01" "b0 64 01" >/dev/null 2>&1; sleep 1
echo "turn3:  $(st)"; screen photo "$base-turn3" >/dev/null
sh "$H" raw "90 6f 7f" "90 6f 00" >/dev/null 2>&1; sleep 1.5
echo "push:   $(st)"; screen photo "$base-push" >/dev/null
devtap 900 400; sleep 2
echo "close:  $(st)"
