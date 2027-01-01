#!/bin/bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Records the curves of the overlay where they can flicker: the opening of the test project with tab switches, and preset steps.
# usage: [DEVICE=k61|xl] scripts/k61-flicker-record.sh pages|walk|presets|times OUT.mp4 [SCREEN...]   (DEVICE: default k61; presets on the Key 61 only)
#   pages     restarts the app, then records the opening of Sbtest on the Play page and a walk over SCREEN... (default: "Osc A" "Env 1" "LFO 1" play)
#   presets   restarts the app with the hardware control shim (hwctl), records six steps of the data wheel on the preset name of the Play page, restarts the app without it
#   walk      as pages, without the restart: the open editor is walked, so every page after its first visit is what a player sees (SECONDS_TO_RECORD, default 36)
#   times     as pages, without the recorder, which loads the device: OUT.state holds the page_arrival lines (press, page found, first scene, first picture; ms from the page found)
# The app restart loses unsaved work on the device. The recorder and the opener take DEVICE-LOCK themselves; nothing else may use the device meanwhile.
# OUT.log holds the recorder's summary, OUT.state the plugin status after the run. Exit 1 when the recording failed.
set -u
[ $# -ge 2 ] || { sed -n '5,11p' "$0"; exit 2; }
mode=$1 out=$2 unit=${DEVICE:-k61}; shift 2
case $unit:$mode in k61:*|xl:pages|xl:walk|xl:times) ;; *) sed -n '5,11p' "$0"; exit 2 ;; esac
repo=$(cd "$(dirname "$0")/.." && pwd); cd "$repo" || exit 2
tools=${MPC_TOOLS:-$(python3 scripts/workspace_path.py mpc-tools)}
host=$(bash scripts/device-env.sh "$unit")
read -r -a options <<< "$(bash scripts/device-env.sh --ssh-options)"
screen=(python3 .agents/skills/mpc-open-screen/mpc-screen.py --device "$unit")
base=${out%.mp4}
device() { ssh "${options[@]}" "$host" "$@"; }
start_recorder() { # seconds
    rm -f "$out" "$base.log"
    python3 scripts/mpc-record-screen.py --device "$unit" --seconds "$1" "$out" > "$base.log" 2>&1 & recorder=$!
    until grep -q Recording "$base.log" 2>/dev/null || ! kill -0 "$recorder" 2>/dev/null; do sleep 0.2; done
}
finish() {
    local code=0
    [ -z "${recorder:-}" ] || { wait "$recorder"; code=$?; cat "$base.log"; }
    device 'grep -E "^(state|view|view_hides|page_arrival|host_buffers_mapped|instance_rereports|frames_total|renderer|ui_detail|gpu_state|gpu_helper_starts|gpu_helper_startup_ms|gpu_failures|display_plane_losses|open_ms_at_[a-z_]*):" /tmp/synthyboy-overlay-status.txt' | tee "$base.state"
    return "$code"
}
case $mode in
    pages|walk|times)
        [ $# -gt 0 ] || set -- "Osc A" "Env 1" "LFO 1" play
        [ "$mode" = walk ] || { device 'systemctl restart acvs'; sleep 14; }
        [ "$mode" = times ] || start_recorder "${SECONDS_TO_RECORD:-36}"
        timeout 60 "${screen[@]}" open play 2>&1 | tail -1
        for page in "$@"; do timeout 20 "${screen[@]}" open "$page" 2>&1 | tail -1; done
        finish ;;
    presets)
        "$tools/hwctl/hwctl.sh" start
        trap '"$tools/hwctl/hwctl.sh" stop' EXIT
        sleep 18
        timeout 90 "${screen[@]}" open play 2>&1 | tail -1
        device '/tmp/mtouch tap 850 72'   # the preset name of the plugin title bar takes the data wheel
        start_recorder 24
        device 'for i in 1 2 3 4 5 6; do sleep 3; /tmp/hwctl-bin/hwsend "b0 64 01"; done'
        finish ;;
    *) sed -n '5,11p' "$0"; exit 2 ;;
esac
