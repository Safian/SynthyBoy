#!/bin/sh
# SynthyBoy - request-driven capture of the two Key 61 display planes.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
set -eu

case "${1:-}" in
    zstd) compress() { zstd -q -1 -c; } ;;
    gzip) compress() { gzip -c; } ;;
    *) exit 2 ;;
esac

scratch=$(mktemp -d /tmp/synthyboy-live-screen.XXXXXX)
trap 'rm -f "$scratch/host" "$scratch/previous-host" "$scratch/overlay" "$scratch/frame"; rmdir "$scratch"' EXIT
trap 'exit 1' HUP INT TERM
cd "$scratch"

planes() {
    awk '
        /^plane\[/ { plane = $1 }
        /fb=/ && plane == "plane[33]:" { sub(/^.*fb=/, ""); primary = $1 }
        /fb=/ && plane == "plane[38]:" { sub(/^.*fb=/, ""); overlay = $1 }
        END {
            if (primary !~ /^[0-9]+$/ || overlay !~ /^[0-9]+$/) exit 1
            print primary, overlay
        }' "$1"
}

for card in /dev/dri/card*; do
    state=/sys/kernel/debug/dri/${card##*card}/state
    if planes "$state" >/dev/null 2>&1 && /tmp/drmgrab "$card" >host 2>/dev/null; then
        break
    fi
    state=
done
[ -x /tmp/pgrab ] || { echo "Missing Key 61 overlay grabber" >&2; exit 1; }
test -n "$state" || { echo "Key 61 display planes are unavailable" >&2; exit 1; }

capture() {
    before=$(planes "$state") || return 1
    set -- $before
    test "$1" -gt 0 || return 1
    /tmp/drmgrab "$card" >host 2>/dev/null || return 1
    if test "$2" -gt 0; then
        /tmp/pgrab "$card" 38 >overlay 2>/dev/null || return 1
    else
        : >overlay
    fi
    after=$(planes "$state") || return 1
    test "$before" = "$after" || return 1

    host_size=0
    if cmp -s host previous-host; then
        compress <overlay >frame || return 1
    else
        cat host overlay | compress >frame || return 1
        host_size=$(wc -c <host)
        mv host previous-host || return 1
    fi
    brightness=-1
    for level in /sys/class/backlight/*/actual_brightness; do
        [ -r "$level" ] || continue
        read -r brightness <"$level" || brightness=-1
        break
    done
    printf '%s %s %s %s\n' "$(wc -c <frame)" "$host_size" "$2" "$brightness"
    cat frame
}

while IFS= read -r request; do
    capture || printf '0 0 0 -1\n'
done
