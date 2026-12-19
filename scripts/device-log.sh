#!/usr/bin/env bash
# SynthyBoy - device-log.sh: switch the plugin's developer log on a device on or off and read it.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# usage: device-log.sh [--device k61|xl] on [LEVELS] | off | fetch OUT | tail [N] | errors [N] | status [RE]
#   on [LEVELS]  write the control file /tmp/synthyboy-log.conf (default "all=info"; e.g. "all=info ui=debug"); the plugin reads it within a second
#   off          delete the control file
#   fetch OUT    copy /tmp/synthyboy-dev.log to the local file OUT and print its line count
#   tail [N]     print the last N lines of the log (default 40)
#   errors [N]   print the last N lines of the log that hold error / warn / fail / refus / crash (default 40)
#   status [RE]  print the plugin status file /tmp/synthyboy-overlay-status.txt (only the lines matching RE when given) and whether the host process runs
# Works on developer builds only (docs/ui-components/LOGGING.md). The device address comes from scripts/device-env.sh and is never printed.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
device=k61
case "${1-}" in -h|--help) sed -n '5,13p' "$0"; exit 0 ;; esac
if [ "${1-}" = "--device" ]; then device=$2; shift 2; fi
case "$device" in
    k61) host=$(bash "$here/device-env.sh" MPC_K61_HOST) || exit 2 ;;
    xl)  host=$(bash "$here/device-env.sh" MPC_XL_HOST) || exit 2 ;;
    *)   echo "device-log.sh: unknown device '$device' (k61 or xl)" >&2; exit 2 ;;
esac
log=/tmp/synthyboy-dev.log
conf=/tmp/synthyboy-log.conf
read -r -a ssh_options <<< "$(bash "$(dirname "$0")/device-env.sh" --ssh-options)"
run() { ssh "${ssh_options[@]}" "$host" "$@"; }
cmd=${1-}
[ $# -gt 0 ] && shift
case "$cmd" in
    on)
        levels=${1-all=info}
        printf '%s\n' $levels | run "cat > $conf"
        echo "$device: log on ($levels)" ;;
    off)
        run "rm -f $conf"
        echo "$device: log off" ;;
    fetch)
        out=${1:?device-log.sh fetch needs OUT}
        run "cat $log" > "$out"
        echo "$device: $(wc -l < "$out" | tr -d ' ') lines in $out" ;;
    tail)
        run "tail -n ${1-40} $log" ;;
    errors)
        run "grep -i -E 'error|warn|fail|refus|crash' $log | tail -n ${1-40}" || echo "$device: no such lines" ;;
    status)
        run "grep -E '${1-.}' /tmp/synthyboy-overlay-status.txt 2>/dev/null; pidof MPC >/dev/null && echo 'host: running' || echo 'host: NOT running'" ;;
    *)
        sed -n '5,13p' "$0" >&2; exit 2 ;;
esac
