#!/usr/bin/env bash
# SynthyBoy - device-note.sh: hold notes on an MPC through its ALSA sequencer port (a check of what a page shows while notes sound).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Usage: scripts/device-note.sh k61|xl SECONDS NOTE...    (MIDI notes 0..127, channel 1; SEQNOTE_VEL sets the velocity, default 100)
# Copies the `seqnote` tool of the device's architecture (MPC_TOOLS, default .hw-local/mpc-tools of the workspace) to a temporary folder of the
# device, plays the notes for SECONDS and removes it. Takes no device lock: it is meant to run beside a capture that holds it.
set -euo pipefail
[ "$#" -ge 3 ] || { sed -n 6,8p "$0"; exit 2; }
here=$(cd "$(dirname "$0")" && pwd)
device=$1 seconds=$2; shift 2
for value in "$seconds" "$@"; do [[ "$value" =~ ^[0-9]+$ ]] || { echo "device-note.sh: not a number: $value" >&2; exit 2; }; done
source "$here/device-env.sh"
device_connect "$device"
tools=${MPC_TOOLS:-$(dirname "$(device_lock_path "$device")")}
case $(device_run uname -m) in aarch64) tool=$tools/arm64/seqnote ;; *) tool=$tools/seqnote ;; esac
[ -f "$tool" ] || { echo "device-note.sh: $tool is missing" >&2; exit 1; }
device_run "set -e; d=\$(mktemp -d /tmp/sb-note.XXXXXX); trap 'rm -rf \"\$d\"' EXIT; cat > \$d/seqnote; chmod 700 \$d/seqnote
client=\$(sed -n 's/^Client *\([0-9]*\) *: *\"MPC 3\".*/\1/p' /proc/asound/seq/clients)
[ -n \"\$client\" ] || { echo 'device-note.sh: the MPC application has no sequencer port' >&2; exit 1; }
SEQNOTE_VEL=${SEQNOTE_VEL:-100} \$d/seqnote \$client 0 $seconds $*" < "$tool"
echo "device-note.sh: held $# notes for $seconds s on $device"
