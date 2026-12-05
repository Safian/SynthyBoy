#!/bin/bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# MPC XL: measure the in-page list probe (a build from scripts/build-xl.sh --inpage-list-probe SKIN_DIR, already installed).
# usage: scripts/xl-inpage-list-probe.sh switch TAB_A TAB_B [N]
#        scripts/xl-inpage-list-probe.sh list VIEW OPEN_X OPEN_Y CLOSE_X CLOSE_Y
#   switch  N (default 10) tab switches alternating B, A, B, ... with the repo's tab-switch method (.agents/skills/mpc-tab-latency: tap, then poll the plugin status
#           file until it names the new view, on the device in one shell). Prints one line per switch and the median / p90. TAB_A and TAB_B: tab names or view ids on one footer page.
#   list    VIEW (a view id, `mpc-screen.py list`) must be the page the plugin reports. One tap at OPEN_X OPEN_Y opens a list (a point of the page's opener, taken from a photo); after 1 s one tap at CLOSE_X CLOSE_Y
#           (a leaf row of the open drawer, or a point beside it to test "List Close"). Prints one line: ms from the opening tap until the plugin status says `list_inpage: open`,
#           ms from the closing tap until it says `closed` (the status file is rewritten about once a second: coarse), and the plugin's own stamps `list_inpage_opened_ms` /
#           `list_inpage_closed_ms` (steady clock) as ms after the tap (the device uptime and the steady clock are the same clock while the device does not suspend).
# The caller holds the device lock (DEVICE-LOCK-XL in the folder MPC_TOOLS names) and the owner's signal; nothing here takes it. Exit 1 when a step is refused or the status never changes.
set -u
case ${1:-} in -h|--help|"") sed -n '5,15p' "$0"; exit 0 ;; esac
REPO=$(cd "$(dirname "$0")/.." && pwd)
screen() { python3 "$REPO/.agents/skills/mpc-open-screen/mpc-screen.py" --device xl "$@"; }
mode=$1; shift
case $mode in
  switch)
    [ $# -ge 2 ] || { sed -n '5,7p' "$0" >&2; exit 2; }
    exec python3 "$REPO/.agents/skills/mpc-tab-latency/mpc-switch-latency.py" --device xl --no-lock --between "$1,$2" --count "${3:-10}"
    ;;
  list)
    [ $# -eq 5 ] || { sed -n '5,7p' "$0" >&2; exit 2; }
    view=$1; ox=$2; oy=$3; cx=$4; cy=$5
    shown=$(screen status | sed -n 's/^plugin page: //p')
    [ "$shown" = "$view" ] || { echo "xl-inpage-list-probe: the plugin page is '${shown:-none}', not $view (a view id: mpc-screen.py list)" >&2; exit 1; }
    host=$(bash "$REPO/scripts/device-env.sh" MPC_XL_HOST) || exit 2
    out=$(ssh -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=8 "$host" sh -s -- "$ox" "$oy" "$cx" "$cy" <<'DEVICE'
STATUS=/tmp/synthyboy-overlay-status.txt
TOUCH=/tmp/xtouch
now() { read t _ < /proc/uptime; echo $(( ${t%.*}${t#*.} * 10 )); }   # ms, 10 ms grid
wait_for() {   # wait_for open|closed -> echo ms until the status says it, or TIMEOUT
  t0=$1; want=$2
  while : ; do
    st=$(sed -n 's/^list_inpage: //p' $STATUS)
    [ "$st" = "$want" ] && { echo $(( $(now) - t0 )); return; }
    [ $(( $(now) - t0 )) -gt 6000 ] && { echo TIMEOUT; return; }
  done
}
stamp() { sed -n "s/^list_inpage_$1_ms: //p" $STATUS; }
a=$(now); $TOUCH tap $1 $2; opened=$(wait_for $a open)
sleep 1
b=$(now); $TOUCH tap $3 $4; closed=$(wait_for $b closed)
sleep 1
so=$(stamp opened); sc=$(stamp closed)
echo "RESULT $opened $closed $a $b $so $sc"
DEVICE
    ) || { echo "xl-inpage-list-probe: the device shell failed" >&2; exit 1; }
    set -- $(printf '%s\n' "$out" | sed -n 's/^RESULT //p')
    [ $# -eq 6 ] || { echo "xl-inpage-list-probe: no result from the device: $out" >&2; exit 1; }
    case "$1$2" in *TIMEOUT*) echo "xl-inpage-list-probe: list_inpage did not change (open after: $1, closed after: $2)" >&2; exit 1 ;; esac
    echo "list_inpage open after $1 ms (status), closed after $2 ms (status); plugin stamps: opened $(( $5 - $3 )) ms after the opening tap, closed $(( $6 - $4 )) ms after the closing tap"
    ;;
  *) sed -n '5,7p' "$0" >&2; exit 2 ;;
esac
