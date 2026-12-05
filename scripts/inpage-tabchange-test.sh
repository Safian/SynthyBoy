#!/bin/bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# usage: scripts/inpage-tabchange-test.sh [--device xl|k61] VIEW OPEN_X OPEN_Y OTHER_CELL BACK_CELL OUT_BASE
# Measurement "tab change while a list is open" of the in-page list probe (the caller installed a probe build and holds the device lock). VIEW is the page the plugin reports now (checked);
# one tap at OPEN_X OPEN_Y opens a list (a point of that page's opener); then the footer cell OTHER_CELL (1..6, `mpc-screen.py footer`) is tapped (another tab), 3 s later the cell BACK_CELL
# (the first page again). After every step: the plugin's status lines (state, view, list_inpage) and a picture OUT_BASE-<step>.png (steps: open, other, back).
# Last step: one tap beside the drawer (900, 400: "List Close"), status and picture OUT_BASE-close.png. VIEW "-" skips the check and the opening (the list is open already).
# A later normal open and close is `xl-inpage-list-probe.sh shot`.
# Taps go out only after the status confirmed the page / list state; nothing else is tapped. Exit 1 on a refused step. MPC_TOOLS must name the folder with devices.env from a worktree.
set -u
case ${1:-} in -h|--help|"") sed -n '5,12p' "$0"; exit 0 ;; esac
device=xl
if [ "${1:-}" = "--device" ]; then device=$2; shift 2; fi
[ $# -eq 6 ] || { sed -n '5,5p' "$0" >&2; exit 2; }
view=$1; ox=$2; oy=$3; other=$4; back=$5; base=$6
REPO=$(cd "$(dirname "$0")/.." && pwd)
case $device in
  xl) hostvar=MPC_XL_HOST; touch=/tmp/xtouch ;;
  k61) hostvar=MPC_K61_HOST; touch=/tmp/mtouch ;;
  *) echo "inpage-tabchange-test: --device is xl or k61" >&2; exit 2 ;;
esac
screen() { python3 "$REPO/.agents/skills/mpc-open-screen/mpc-screen.py" --device "$device" "$@"; }
status() { bash "$REPO/scripts/device-status.sh" --device "$device" '^(state|view):|^list_inpage|^choice_list_open' | tr '\n' ' '; echo; }
host=$(bash "$REPO/scripts/device-env.sh" $hostvar) || exit 2
devtap() { ssh -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=8 -o PreferredAuthentications=publickey,none "$host" "$touch tap $1 $2"; }
if [ "$view" != "-" ]; then   # VIEW "-": the list is open already (a picture confirmed it): the check and the opening are skipped
  shown=$(screen status | sed -n 's/^plugin page: //p')
  [ "$shown" = "$view" ] || { echo "inpage-tabchange-test: the plugin page is '${shown:-none}', not $view" >&2; exit 1; }
  devtap "$ox" "$oy"; sleep 2
fi
echo "open:  $(status)"; screen photo "$base-open" >/dev/null
screen footer "$other" >/dev/null; sleep 3
echo "other: $(status)"; screen photo "$base-other" >/dev/null
screen footer "$back" >/dev/null; sleep 3
echo "back:  $(status)"; screen photo "$base-back" >/dev/null
devtap 900 400; sleep 3   # the scrim beside the drawer ("List Close"), x 900 y 400 of the 1280x800 picture
echo "close: $(status)"; screen photo "$base-close" >/dev/null
