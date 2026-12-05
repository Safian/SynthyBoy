#!/bin/bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# MPC XL or Key 61: measure the in-page list probe (a build from scripts/build-xl.sh or build-k61.sh --inpage-list-probe SKIN_DIR, already installed).
# usage: scripts/xl-inpage-list-probe.sh [--device xl|k61] switch TAB_A TAB_B [N]
#        scripts/xl-inpage-list-probe.sh [--device xl|k61] list VIEW OPEN_X OPEN_Y CLOSE_X CLOSE_Y
#        scripts/xl-inpage-list-probe.sh [--device xl|k61] shot VIEW OPEN_X OPEN_Y CLOSE_X CLOSE_Y OUT_BASE   (like list, with a picture while the list is open and one after it closed)
#   switch  N (default 10) tab switches alternating B, A, B, ... with the repo's tab-switch method (.agents/skills/mpc-tab-latency: tap, then poll the plugin status
#           file until it names the new view, on the device in one shell). Prints one line per switch and the median / p90. TAB_A and TAB_B: tab names or view ids on one footer page.
#   list    VIEW (a view id, `mpc-screen.py list`) must be the page the plugin reports. One tap at OPEN_X OPEN_Y opens a list (a point of the page's opener, taken from a photo); after 1 s one tap at CLOSE_X CLOSE_Y
#           (a leaf row of the open drawer, or a point beside it to test "List Close"). Prints one line: ms from the opening tap until the plugin status says `list_inpage: open`,
#           ms from the closing tap until it says `closed` (the status file is rewritten about once a second: coarse), and the plugin's own stamps `list_inpage_opened_ms` /
#           `list_inpage_closed_ms` (steady clock) as ms after the tap (the device uptime and the steady clock are the same clock while the device does not suspend).
# --device defaults to xl. The caller holds the device lock (DEVICE-LOCK-XL for the XL, DEVICE-LOCK for the Key 61, in the folder MPC_TOOLS names) and the owner's signal; nothing here takes it.
# MPC_TOOLS must be set when this runs from a worktree (the address file lives in the main checkout's .hw-local/mpc-tools). Exit 1 when a step is refused or the status never changes.
set -u
usage() { sed -n '5,18p' "$0"; }
case ${1:-} in -h|--help|"") usage; exit 0 ;; esac
REPO=$(cd "$(dirname "$0")/.." && pwd)
device=xl
if [ "${1:-}" = "--device" ]; then
  [ $# -ge 2 ] || { usage >&2; exit 2; }
  device=$2; shift 2
fi
case $device in
  xl)  hostvar=MPC_XL_HOST;  touch=/tmp/xtouch ;;
  k61) hostvar=MPC_K61_HOST; touch=/tmp/mtouch ;;
  *) echo "inpage-list-probe: --device is xl or k61" >&2; exit 2 ;;
esac
screen() { python3 "$REPO/.agents/skills/mpc-open-screen/mpc-screen.py" --device "$device" "$@"; }
mode=$1; shift
case $mode in
  switch)
    [ $# -ge 2 ] || { usage >&2; exit 2; }
    exec python3 "$REPO/.agents/skills/mpc-tab-latency/mpc-switch-latency.py" --device "$device" --no-lock --between "$1,$2" --count "${3:-10}"
    ;;
  list)
    [ $# -eq 5 ] || { usage >&2; exit 2; }
    view=$1; ox=$2; oy=$3; cx=$4; cy=$5
    shown=$(screen status | sed -n 's/^plugin page: //p')
    [ "$shown" = "$view" ] || { echo "inpage-list-probe: the plugin page is '${shown:-none}', not $view (a view id: mpc-screen.py list)" >&2; exit 1; }
    host=$(bash "$REPO/scripts/device-env.sh" $hostvar) || exit 2
    out=$(ssh -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=8 "$host" sh -s -- "$touch" "$ox" "$oy" "$cx" "$cy" <<'DEVICE'
STATUS=/tmp/synthyboy-overlay-status.txt
TOUCH=$1; shift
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
    ) || { echo "inpage-list-probe: the device shell failed" >&2; exit 1; }
    set -- $(printf '%s\n' "$out" | sed -n 's/^RESULT //p')
    [ $# -eq 6 ] || { echo "inpage-list-probe: no result from the device: $out" >&2; exit 1; }
    case "$1$2" in *TIMEOUT*) echo "inpage-list-probe: list_inpage did not change (open after: $1, closed after: $2)" >&2; exit 1 ;; esac
    echo "list_inpage open after $1 ms (status), closed after $2 ms (status); plugin stamps: opened $(( $5 - $3 )) ms after the opening tap, closed $(( $6 - $4 )) ms after the closing tap"
    ;;
  shot)
    # shot VIEW OPEN_X OPEN_Y CLOSE_X CLOSE_Y OUT_BASE: like `list`, with a picture (mpc-screen.py photo) while the list is open and one after it closed:
    # OUT_BASE-open.png / OUT_BASE-closed.png (and -host.png). The taps are sent from the device one at a time; the stamps are the plugin's own (steady clock = device uptime).
    [ $# -eq 6 ] || { usage >&2; exit 2; }
    view=$1; ox=$2; oy=$3; cx=$4; cy=$5; base=$6
    shown=$(screen status | sed -n 's/^plugin page: //p')
    [ "$shown" = "$view" ] || { echo "inpage-list-probe: the plugin page is '${shown:-none}', not $view" >&2; exit 1; }
    host=$(bash "$REPO/scripts/device-env.sh" $hostvar) || exit 2
    devsh() { ssh -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=8 -o PreferredAuthentications=publickey,none "$host" "$@"; }
    tapat() { devsh "read t _ < /proc/uptime; echo \${t%.*}\${t#*.}0; $touch tap $1 $2"; }   # prints the uptime in ms (10 ms grid) just before the tap
    stamp() { for _ in 1 2 3 4 5; do v=$(devsh "sed -n 's/^list_inpage_$1_ms: //p' /tmp/synthyboy-overlay-status.txt"); [ -n "$v" ] && { echo "$v"; return; }; sleep 0.4; done; echo -1; }   # the status file is rewritten about once a second: an empty read is retried
    waitfor() { for _ in $(seq 1 40); do [ "$(devsh "sed -n 's/^list_inpage: //p' /tmp/synthyboy-overlay-status.txt")" = "$1" ] && return 0; sleep 0.3; done; return 1; }
    a=$(tapat "$ox" "$oy"); waitfor open || echo "inpage-list-probe: the status never said open" >&2
    sleep 1.5; screen photo "$base-open" >/dev/null
    b=$(tapat "$cx" "$cy"); waitfor closed || echo "inpage-list-probe: the status never said closed" >&2
    sleep 1.5; screen photo "$base-closed" >/dev/null
    so=$(stamp opened); sc=$(stamp closed)
    echo "plugin stamps: opened $(( so - a )) ms after the opening tap, closed $(( sc - b )) ms after the closing tap (tap at uptime $a / $b ms; opened $so, closed $sc)"
    devsh "grep '^list_inpage\|^state:' /tmp/synthyboy-overlay-status.txt" | tr '\n' ' '; echo
    ;;
  *) usage >&2; exit 2 ;;
esac
