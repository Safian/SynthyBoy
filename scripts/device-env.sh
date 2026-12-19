#!/usr/bin/env bash
# SynthyBoy - device-env.sh NAME: print the value of a device setting (MPC_K61_HOST, MPC_XL_HOST: user@address).
#             device-env.sh --ssh-options: print the ssh options of every device connection, on one line.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# The one reader of the device addresses. The environment variable wins; when it is not set the value is read from the
# plain NAME=value lines of ${MPC_TOOLS}/devices.env (a private file outside the repository). MPC_TOOLS defaults to
# .hw-local/mpc-tools in the folder that holds the checkout. A setting found in neither place is an error that names both.
# Use: host=$(bash scripts/device-env.sh MPC_K61_HOST) || exit 2
#
# The one place of the ssh options too: the host key of a device is not checked and not stored, no password prompt (BatchMode), key or no
# authentication, a short connect timeout.
# Use: ssh $(bash scripts/device-env.sh --ssh-options) "$host" command    (no option holds a space)
set -eu
case "${1-}" in
    -h|--help) sed -n '2,14p' "$0"; exit 0 ;;
    --ssh-options) echo "-o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=8 -o PreferredAuthentications=publickey,none"; exit 0 ;;
    "") echo "usage: device-env.sh NAME | --ssh-options" >&2; exit 2 ;;
esac
name=$1
value=${!name-}
if [ -z "$value" ]; then
    tools=${MPC_TOOLS:-$(cd "$(dirname "$0")/../.." && pwd)/.hw-local/mpc-tools}
    file=$tools/devices.env
    if [ -f "$file" ]; then
        value=$(sed -n "s/^${name}=//p" "$file" | head -n 1)
    fi
fi
if [ -z "$value" ]; then
    echo "$name is not set: export it (user@address) or add the line $name=user@address to \${MPC_TOOLS}/devices.env (default folder: .hw-local/mpc-tools next to the checkout)." >&2
    exit 1
fi
printf '%s\n' "$value"
