#!/bin/bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# device-backup.sh k61|xl OUT_DIR PATH... - copies folders of an MPC to this computer and compares every file by SHA-256.
# Only reads on the device. PATH is absolute on the device ("/nvme/MPC Documents"); it lands in OUT_DIR under its own path.
# OUT_DIR/sha256.txt holds the sums read on the device, OUT_DIR/errors.txt what could not be read. Exit code 1 when a file is missing or differs.
set -uo pipefail
[[ $# -ge 3 && $1 != --help ]] || { sed -n '4,6p' "$0" | cut -c3-; exit 2; }
device=$1 out=$2; shift 2
. "$(dirname "$0")/device-env.sh"; device_connect "$device" || exit 2
mkdir -p "$out" && cd "$out" || exit 2
: > errors.txt; : > sha256.txt
# the tar of macOS swallows the ._ side files and stops at one that ends the archive
unpack='import sys, tarfile; tarfile.open(fileobj=sys.stdin.buffer, mode="r|").extractall()'
for path in "$@"; do
    rel=${path#/}; q=$(printf '%q' "$rel")
    device_run "cd / && tar cf - $q" 2>> errors.txt | python3 -c "$unpack" 2>> errors.txt || echo "copy ended with an error: $path" >> errors.txt
    device_run "cd / && find $q -type f -exec sha256sum {} +" >> sha256.txt 2>> errors.txt || echo "reading back ended with an error: $path" >> errors.txt
    echo "copied: $path ($(du -sh "$rel" | cut -f1))"
done
shasum -a 256 -c sha256.txt > check.txt 2>> errors.txt
bad=$(grep -vc ': OK$' check.txt); total=$(grep -c . sha256.txt)
echo "$total files on the device, $((total - bad)) identical here, $bad missing or different, $(grep -c . errors.txt) error lines"
[[ $total -gt 0 && $bad -eq 0 && ! -s errors.txt ]]
