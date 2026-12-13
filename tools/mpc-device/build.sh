#!/bin/bash
# SynthyBoy - tools/mpc-device/build.sh: cross-build the small device tools of the mpc-open-screen skill.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Usage: tools/mpc-device/build.sh [--out DIR]
#   Builds static binaries in a Debian 12 container (Docker; MPC_DOCKER overrides the docker command, MPC_BUILD_IMAGE the image):
#     DIR/pgrab-arm32  DIR/pgrab-arm64   overlay plane grabber (pgrab.c)
#     DIR/drmgrab      DIR/arm64/drmgrab host screen grabber (drmgrab.c)
#     DIR/mtouch                         Key 61 touch injector (mtouch.c, armv7)
#     DIR/xtouch-arm64                   XL touch injector (xtouch.c, aarch64)
#   DIR defaults to $MPC_TOOLS, else .hw-local/mpc-tools in the folder that holds the checkout: where mpc-screen.py looks.
# Quiet on success (one line); the failing detail on error. Exit 0 / 1. Safe to run twice.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
out=${MPC_TOOLS:-$(cd "$here/../../.." && pwd)/.hw-local/mpc-tools}
while [ $# -gt 0 ]; do
    case $1 in
        -h|--help) sed -n '2,13p' "$0"; exit 0 ;;
        --out) out=${2:?--out needs a directory}; shift 2 ;;
        *) echo "build.sh: unknown argument $1 (see --help)" >&2; exit 2 ;;
    esac
done
docker_cmd=${MPC_DOCKER:-docker}
image=${MPC_BUILD_IMAGE:-debian:12-slim}
mkdir -p "$out/arm64"
log=$(mktemp)
if ! "$docker_cmd" run --rm -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)" \
        -v "$here":/src:ro -v "$out":/out "$image" bash -c '
set -eu
if ! command -v aarch64-linux-gnu-gcc >/dev/null 2>&1 || ! command -v arm-linux-gnueabihf-gcc >/dev/null 2>&1; then
    apt-get update -qq
    DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends gcc-aarch64-linux-gnu libc6-dev-arm64-cross gcc-arm-linux-gnueabihf libc6-dev-armhf-cross
fi
flags="-O2 -static -Wall -Wextra -Werror"
a32="arm-linux-gnueabihf-gcc -march=armv7-a -mfpu=neon -mfloat-abi=hard $flags"
a64="aarch64-linux-gnu-gcc $flags"
$a32 /src/pgrab.c -o /out/pgrab-arm32
$a64 /src/pgrab.c -o /out/pgrab-arm64
$a32 /src/drmgrab.c -o /out/drmgrab
$a64 /src/drmgrab.c -o /out/arm64/drmgrab
$a32 /src/mtouch.c -o /out/mtouch
$a64 /src/xtouch.c -o /out/xtouch-arm64
chown "$HOST_UID:$HOST_GID" /out/pgrab-arm32 /out/pgrab-arm64 /out/drmgrab /out/arm64/drmgrab /out/mtouch /out/xtouch-arm64
' > "$log" 2>&1; then
    cat "$log"; rm -f "$log"; exit 1
fi
rm -f "$log"
echo "mpc-device tools built into $out"
