#!/usr/bin/env bash
# SynthyBoy - device-log.sh: switch the plugin's developer log on a device on or off and read it.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# usage: device-log.sh [--device k61|xl] on [LEVELS] | off | fetch OUT | tail [N] | errors [N] | status [RE] | lines [RE]
#   on [LEVELS]  write the control file /tmp/synthyboy-log.conf (default "all=info"; e.g. "all=info ui=debug"); the plugin reads it within a second
#   off          delete the control file
#   fetch OUT    copy /tmp/synthyboy-dev.log to the local file OUT and print its line count
#   tail [N]     print the last N lines of the log (default 40)
#   errors [N]   print the last N lines of the log that hold error / warn / fail / refus / crash (default 40)
#   status [RE]  print the plugin status file /tmp/synthyboy-overlay-status.txt (only the lines matching RE when given) and host state. Use lines [RE] for matching lines only (default device xl).
# Works on developer builds only (docs/ui-components/LOGGING.md). The device address comes from scripts/device-env.sh and is never printed.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
device=
case "${1-}" in -h|--help) sed -n '5,13p' "$0"; exit 0 ;; esac
if [ "${1-}" = "--device" ]; then device=${2:?expected k61 or xl}; shift 2; fi
if [[ -z "$device" ]]; then
    if [[ ${1-} == lines ]]; then device=xl; else device=k61; fi
fi
log=/tmp/synthyboy-dev.log
conf=/tmp/synthyboy-log.conf
. "$here/device-env.sh"
device_connect "$device" || exit 2
cmd=${1-}
[ $# -gt 0 ] && shift
case "$cmd" in
    on)
        levels=${1-all=info}
        read -r -a entries <<< "$levels"
        printf '%s\n' "${entries[@]}" | device_run "cat > $conf"
        echo "$device: log on ($levels)" ;;
    off)
        device_run "rm -f $conf"
        echo "$device: log off" ;;
    fetch)
        out=${1:?device-log.sh fetch needs OUT}
        device_run "cat $log" > "$out"
        echo "$device: $(wc -l < "$out" | tr -d ' ') lines in $out" ;;
    tail|errors)
        count=${1-40}
        [[ "$count" =~ ^[0-9]+$ ]] || { echo "Expected a line count" >&2; exit 2; }
        if [[ "$cmd" == tail ]]; then
            device_run "tail -n $count $log"
        else
            device_run "grep -i -E 'error|warn|fail|refus|crash' $log | tail -n $count"
        fi ;;
    status|lines)
        # Pass the pattern as data, including any shell metacharacters.
        pattern=${1:-.}
        [[ "$pattern" != *$'\n'* ]] || { echo "Expected a single-line expression" >&2; exit 2; }
        query='IFS= read -r pattern && grep -E -e "$pattern" /tmp/synthyboy-overlay-status.txt'
        if [[ "$cmd" == status ]]; then
            query+='; rc=$?; pidof MPC >/dev/null && echo "host: running" || echo "host: NOT running"; [ "$rc" -le 1 ]'
        fi
        printf '%s\n' "$pattern" | device_run "$query" ;;
    *)
        sed -n '5,13p' "$0" >&2; exit 2 ;;
esac
