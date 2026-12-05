#!/bin/bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Key 61: open the list of one control, take its picture, close it without choosing anything.
# usage: scripts/k61-list-probe.sh VIEW X Y PHOTO_OUT [--screen NAME]
#   VIEW       the page that must be shown (a view id or tab name of mpc-open-screen); with --screen it is opened first
#   X Y        the point of the control that opens the list (screen coordinates of a photo of VIEW)
#   PHOTO_OUT  path without extension: PHOTO_OUT.png is the picture with the list open
# The caller holds the device lock. Every tap is checked by mpc-screen.py (the page must be VIEW; the drawer must be on screen before it is closed
# by a tap beside it). Prints one line: the plugin page after the close, or the reason it stopped. Exit 1 when a step is refused.
set -u
case ${1:-} in -h|--help|"") sed -n '5,12p' "$0"; exit 0 ;; esac
[ $# -ge 4 ] || { sed -n '5,12p' "$0" >&2; exit 2; }
REPO=$(cd "$(dirname "$0")/.." && pwd)
screen() { python3 "$REPO/.agents/skills/mpc-open-screen/mpc-screen.py" "$@"; }
view=$1; x=$2; y=$3; out=$4; shift 4
if [ "${1:-}" = "--screen" ]; then screen open "$2" >/dev/null 2>&1 || { echo "k61-list-probe: cannot open $2" >&2; exit 1; }; fi
screen tap "$x" "$y" --page "$view" --photo "$out" 2>&1 | tail -2 | head -1 | grep -q tapped || { echo "k61-list-probe: the opening tap was refused on $view" >&2; exit 1; }
screen tap 1000 400 --page popup >/dev/null 2>&1 || { echo "k61-list-probe: no list drawer after the tap at $x,$y on $view (see $out.png)" >&2; exit 1; }
sleep 2
screen status | tail -1
