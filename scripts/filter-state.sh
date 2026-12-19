#!/bin/sh
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/filter-state.sh DEVICE prep|undo STATE OUTDIR      STATE: dual | formant | comb | pzsvf | pzeditor | off
# Brings the Filter page to a catalogued state (`prep`) or back to the default one (`undo`: Filter 1, Digital, F1+F2 off) with
# scripts/device-tap-route.sh, so every tap is confirmed against the plugin's page. Photograph the state in between with
# scripts/capture-gated.sh (catalog names filter_dual, filter_formant, filter_comb, filter_pz_svf, filter_pz_editor, filter_off).
# `pzeditor` is entered from `pzsvf` (undo of pzeditor leaves the editor and stays in `pzsvf`). The points are the XL's (1280 x 800 picture): the STYLE
# dropdown, its grouped list (the models are the first level in three pages with 62 px rows from y 144, the styles of a model the second; the list opens in
# the group of the current model, whose back arrow leads to the models; a model with one style is chosen by its row alone), the F1+F2 button and the PZ curve button.
# One summary line; exit 1 on a refused step, 2 on usage.
set -eu
[ "$#" -eq 4 ] || { sed -n 4,6p "$0"; exit 2; }
device=$1; action=$2; state=$3; out=$4
mkdir -p "$out"
here="$(dirname "$0")"
route() { "$here/device-tap-route.sh" "$device" "$out" "$@"; }
opener="python3 $here/../.agents/skills/mpc-open-screen/mpc-screen.py --device $device"
style="700 146 filter1"      # the STYLE dropdown
back="32 142 list"; first="80 206 list"   # the back arrow of a model group, the first style row
next="390 758 list"; prev="35 758 list"   # the model list pagers
case "$action:$state" in
    prep:dual|undo:dual) route "296 146 filter1" ;;
    prep:formant) route "$style" "$back" "80 454 list" "$first" ;;
    prep:comb) route "$style" "$back" "64 516 list" "$first" ;;
    prep:pzsvf) route "$style" "$back" "$next" "$next" "72 206 list" ;;
    prep:pzeditor) route "1235 210 filter1" ;;
    undo:formant|undo:comb) route "$style" "$back" "70 330 list" "$first" ;;
    undo:pzsvf) route "$style" "$prev" "$prev" "70 330 list" "$first" ;;
    undo:pzeditor) route "55 150 filter1" ;;
    prep:off) $opener open filter2 | tail -1 ;;
    undo:off) $opener open filter1 | tail -1 ;;
    *) sed -n 4,6p "$0"; exit 2 ;;
esac
