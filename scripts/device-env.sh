#!/usr/bin/env bash
# SynthyBoy - device-env.sh NAME: print the value of a device setting (MPC_K61_HOST, MPC_XL_HOST: user@address).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# The one reader of the device addresses. The environment variable wins; when it is not set the value is read from the
# plain NAME=value lines of ${MPC_TOOLS}/devices.env (a private file outside the repository). MPC_TOOLS defaults to
# .hw-local/mpc-tools in the folder that holds the checkout. A setting found in neither place is an error that names both.
# Use: host=$(bash scripts/device-env.sh MPC_K61_HOST) || exit 2
set -eu
case "${1-}" in
    -h|--help) sed -n '2,9p' "$0"; exit 0 ;;
    "") echo "usage: device-env.sh NAME" >&2; exit 2 ;;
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
