#!/usr/bin/env bash
# SynthyBoy - device-test-project.sh: keep the device's test project (Sbtest) in step with a skin's Q-Link map.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# usage: device-test-project.sh [--device k61|xl] [--name NAME] check QLINKS.json
#        device-test-project.sh [--device k61|xl] [--name NAME] reset QLINKS.json
#        device-test-project.sh [--device k61|xl] [--name NAME] stage QLINKS.json
#        device-test-project.sh [--device k61|xl] [--name NAME] put PROJECT.xpj
#        device-test-project.sh [--device k61|xl] [--name NAME] load PRESET.xpl
#   check  compare the Q-Link map stored in the device's NAME.xpj with QLINKS.json; exit 0 same (or no stored map), 1 stale, 3 no such project
#   reset  as check; a stale project is replaced on the device by a copy whose stored Q-Link maps are emptied, so the host
#          takes the skin's map again when it opens the project (exit 0 also when nothing had to change, 3 no such project)
#   stage  as reset, but the emptied copy is left beside the project as NAME.xpj.staged and its path is the one line on stdout (no line:
#          nothing to change); the installer moves it into place between the package swap and the host start, so a failed install leaves the project as it was
#   put    copy the local PROJECT.xpj to the device as NAME.xpj (with an empty NAME_[ProjectData] folder when none exists)
#   load   every SynthyBoy of NAME.xpj takes the state of the preset (content/browser-presets/), then the MPC application restarts and reads it;
#          needed when the state format or the parameter table changed under the project
# NAME defaults to Sbtest and must start with Sbtest (no other project on the device is ever written): the test project always holds the plugin as the current build defines it, so it is reset without asking
# whenever the parameter numbering or the Q-Link map under it changes (the host keeps a snapshot of the map inside the project and
# the snapshot wins over the skin: scripts/mpc-project-qlinks.py). The host re-reads the project when it restarts (every install).
# The device address comes from scripts/device-env.sh and is never printed.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
device=k61
name=Sbtest
case "${1-}" in -h|--help) sed -n '5,22p' "$0"; exit 0 ;; esac
while [ $# -gt 0 ]; do
    case "$1" in
        --device) device=$2; shift 2 ;;
        --name) name=$2; shift 2
            case "$name" in
                *[!a-zA-Z0-9._\ -]*) echo "Invalid test project name" >&2; exit 2 ;;
                Sbtest*) ;;
                *) echo "device-test-project.sh: --name must be a test project (a name that starts with Sbtest), got '$name'" >&2; exit 2 ;;
            esac ;;
        *) break ;;
    esac
done
cmd=${1-}; arg=${2-}
if [ -z "$cmd" ] || [ -z "$arg" ] || [ ! -f "$arg" ]; then sed -n '5,10p' "$0" >&2; exit 2; fi
. "$here/device-env.sh"
device_connect "$device" || exit 2
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT

# The folder of the device's projects: the one that holds NAME.xpj, else the first "MPC Documents/Projects" folder.
find_dir='for r in /nvme /media /data /mnt; do [ -d "$r" ] || continue; f=$(find "$r" -maxdepth 6 -name "'"$name"'.xpj" 2>/dev/null | head -n 1); [ -n "$f" ] && { dirname "$f"; exit 0; }; done; for r in /nvme /media /data /mnt; do [ -d "$r" ] || continue; d=$(find "$r" -maxdepth 5 -type d -path "*MPC Documents/Projects" 2>/dev/null | head -n 1); [ -n "$d" ] && { echo "$d"; exit 0; }; done; exit 1'
dir=$(device_run "$find_dir") || { echo "$device: no project folder found on the device" >&2; exit 3; }

case "$cmd" in
    put)
        device_run "cat > '$dir/$name.xpj.new' && mv '$dir/$name.xpj.new' '$dir/$name.xpj' && mkdir -p '$dir/${name}_[ProjectData]'" < "$arg"
        echo "$device: $name.xpj written" ;;
    load)
        device_run "cat '$dir/$name.xpj'" > "$tmp/in.xpj"
        python3 "$here/mpc-project-qlinks.py" "$tmp/in.xpj" --load "$arg" "$tmp/out.xpj"
        device_run "systemctl stop acvs; cat > '$dir/$name.xpj.new' && mv '$dir/$name.xpj.new' '$dir/$name.xpj'; systemctl start acvs" < "$tmp/out.xpj"
        echo "$device: $name.xpj written, app started" ;;
    check|reset|stage)
        if ! device_run "cat '$dir/$name.xpj'" > "$tmp/in.xpj" 2>/dev/null || [ ! -s "$tmp/in.xpj" ]; then
            echo "$device: no $name.xpj on the device" >&2; exit 3
        fi
        if python3 "$here/mpc-project-qlinks.py" "$tmp/in.xpj" "$arg" > "$tmp/report.txt"; then
            echo "$device: $name.xpj agrees with the skin's Q-Link map" >&2; exit 0
        fi
        if [ "$cmd" = check ]; then
            echo "$device: $name.xpj holds a stale Q-Link map: $(head -n 1 "$tmp/report.txt" | cut -c1-120)"; exit 1
        fi
        python3 "$here/mpc-project-qlinks.py" "$tmp/in.xpj" --clear "$tmp/out.xpj" > /dev/null
        if [ "$cmd" = stage ]; then
            device_run "cat > '$dir/$name.xpj.staged'" < "$tmp/out.xpj"
            printf '%s\n' "$dir/$name.xpj.staged"; exit 0
        fi
        device_run "cat > '$dir/$name.xpj.new' && mv '$dir/$name.xpj.new' '$dir/$name.xpj'" < "$tmp/out.xpj"
        echo "$device: $name.xpj reset (the stale stored Q-Link map is emptied)" ;;
    *)
        sed -n '5,10p' "$0" >&2; exit 2 ;;
esac
