#!/bin/sh
# SynthyBoy - allow only live display differences during the SDK state round trip.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: shell-mpc/host-sim-run.sh HOST_SIM LIB ROUND_TRIP_MASK LOGFILE host_sim-arguments...
# check_param_table.py emits S (strict) or D (live display) at each host index.
set -u
HS=$1; LIB=$2; MASK=$3; LOG=$4; shift 4
case "$MASK" in
    *[!SD]*) exit 1 ;;
    S*) ;;
    *) exit 1 ;;
esac
"$HS" "$LIB" "$@" > "$LOG" 2>&1
rc=$?
[ "$rc" -eq 0 ] && exit 0
[ "$rc" -eq 1 ] || exit 1
awk -v mask="$MASK" '
    BEGIN { last = -1 }
    /^FAIL/ {
        fails++
        if (results || summaries) { bad++; next }
        if ($0 ~ /^FAIL  state round-trip: [0-9]+ parameter\(s\) did not come back from the saved chunk$/) { summaries++; missing = $4 + 0; next }
        if ($0 ~ /^FAIL  param [0-9]+ "[^"]*": saved -?[0-9]+[.][0-9]+ but after effSetChunk it is -?[0-9]+[.][0-9]+ \(".*"\)$/) {
            i = $3 + 0
            if (i > last && i < length(mask) && substr(mask, i + 1, 1) == "D") { display++; last = i; next }
        }
        bad++
    }
    /^Result:/ {
        results++
        if ($0 !~ /^Result: FAIL  \([0-9]+ passed, [0-9]+ warnings, [0-9]+ failures\)$/) bad++
        declared = $7 + 0
    }
    END {
        # The SDK lists at most five mismatches in ascending index order.
        tail = substr(mask, last + 2)
        capped = display == 5 && missing > 5 && missing - 5 <= length(tail) && tail !~ /S/
        exit (display > 0 && display <= 5 && summaries == 1 && (missing == display || capped) &&
              bad == 0 && results == 1 && fails == declared) ? 0 : 1
    }
' "$LOG"
