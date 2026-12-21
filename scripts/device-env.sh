#!/usr/bin/env bash
# SynthyBoy - device-env.sh NAME: print the value of a device setting (user@address).
#             device-env.sh --ssh-options: print the ssh options of every device connection, on one line.
#             device-env.sh --lock-path NAME: print the device lock directory path (DEVICE-LOCK / DEVICE-LOCK-XL).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Address lookup is shared by all device tools. Pass k61, key61, xl or a host setting name.
# The setup and override order are in .agents/skills/akai-mpc-ssh-deploy/SKILL.md.
# Use: host=$(bash scripts/device-env.sh k61) || exit 2
#
# The one place of the ssh options too: the host key of a device is not checked and not stored, no password prompt (BatchMode), key or no
# authentication, a short connect timeout.
# Use: ssh $(bash scripts/device-env.sh --ssh-options) "$host" command    (no option holds a space)
# Source this file and call device_connect k61|xl to reuse one resolved SSH target,
# and device_lock_acquire / device_lock_release to serialize device access.
device_lock_owned=0
device_lock_dir=

device_connect() {
    local options
    host=$(bash "${BASH_SOURCE[0]}" "${1-}") || return 2
    options=$(bash "${BASH_SOURCE[0]}" --ssh-options) || return 2
    read -r -a ssh_options <<< "$options"
}

device_run() { ssh "${ssh_options[@]}" "$host" "$@"; }

device_lock_path() {
    python3 -B "$(dirname "${BASH_SOURCE[0]}")/device_config.py" --lock-path "${1-}"
}

device_lock_acquire() {
    local lock
    lock=$(device_lock_path "${1-}") || return 2
    if [[ "${SB_DEVICE_LOCK_HELD-}" == 1 ]]; then
        if [[ ! -d "$lock" ]]; then
            echo "SB_DEVICE_LOCK_HELD=1 is set, but the device lock is absent ($lock)." >&2
            return 1
        fi
        device_lock_dir=$lock
        device_lock_owned=0
        return 0
    fi
    mkdir -p "$(dirname "$lock")" || return 1
    if ! mkdir "$lock" 2>/dev/null; then
        echo "Device lock is held ($lock); wait for the other device run to finish." >&2
        return 3
    fi
    device_lock_dir=$lock
    device_lock_owned=1
}

device_lock_release() {
    if [[ "${device_lock_owned:-0}" == 1 && -n "${device_lock_dir:-}" ]]; then
        rmdir "$device_lock_dir" 2>/dev/null || true
        device_lock_owned=0
    fi
}

if [[ "${BASH_SOURCE[0]}" != "$0" ]]; then return 0; fi
set -eu
case "${1-}" in
    -h|--help) sed -n '2,15p' "$0"; exit 0 ;;
    --ssh-options) echo "-o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=8 -o PreferredAuthentications=publickey,none"; exit 0 ;;
    "") echo "usage: device-env.sh NAME | --ssh-options | --lock-path NAME" >&2; exit 2 ;;
esac
exec python3 -B "$(dirname "$0")/device_config.py" "$@"
