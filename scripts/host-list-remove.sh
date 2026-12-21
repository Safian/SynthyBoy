#!/bin/bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Take host list entries no skin binds off the host list and renumber everything behind them.
# usage: scripts/host-list-remove.sh ENTRY... [--check]
#   ENTRY    the text inside a HOST_NATIVE (...) line of shell-mpc/host_list.inc, e.g. "kPlayOsc + 7"
#   --check  only print the host index of every ENTRY and whether a skin file still binds it; change nothing
# For every ENTRY, from the highest host index down: the line leaves shell-mpc/host_list.inc, and every `Parameter N` or numeric Q-Link behind it moves up by one in
# skin/*.json (scripts/host-renumber-after-delete.py) and in the table of docs/dsp-knowledge/host-parameters.md (--doc). An ENTRY a skin file still
# binds stops the run before anything is written. Then the lock follows (scripts/host-list-lock.py update --accept-removal). The handle itself stays
# in shell-mpc/native_ui_params.h: only its host index goes. One summary line; exit 1 on an error.
set -eu
case ${1:-} in -h|--help|"") sed -n '5,12p' "$0"; exit 0 ;; esac
REPO=$(cd "$(dirname "$0")/.." && pwd)
cd "$REPO"
list=shell-mpc/host_list.inc
check=0
entries=()
for arg in "$@"; do
    if [ "$arg" = "--check" ]; then check=1; else entries+=("$arg"); fi
done
[ "${#entries[@]}" -gt 0 ] || exit 1
python3 scripts/host-list-lock.py check >/dev/null
released=$(awk '/^# released / {print $3}' shell-mpc/host_list.lock)
seen=" "
pairs=
for entry in "${entries[@]}"; do
    line=$(grep -n -x -F "HOST_NATIVE ($entry)" "$list" | cut -d: -f1)
    [ -n "$line" ] || { echo "host-list-remove: no line HOST_NATIVE ($entry)" >&2; exit 1; }
    index=$(awk -v line="$line" 'NR == line {print n+0; exit} /^HOST_[A-Z]+ / {++n}' "$list")
    case "$seen" in *" $index "*) echo "duplicate removal: $entry" >&2; exit 1;; esac
    seen="$seen$index "
    [ "$index" -ge "${released:-0}" ] || { echo "released host index $index" >&2; exit 1; }
    uses=$(python3 scripts/host-renumber-after-delete.py "$index" skin/*.json --count)
    [ "$check" = 1 ] && echo "$entry: host index $index, $uses skin binding(s)"
    [ "$uses" = 0 ] || { echo "host-list-remove: $entry (Parameter $index) is still bound $uses time(s) in the skin" >&2; [ "$check" = 1 ] || exit 1; }
    pairs="$pairs$index $line"$'\n'
done
[ "$check" = 0 ] || exit 0
count=0
while read -r index line; do
    [ -n "$index" ] || continue
    python3 -c 'import pathlib,sys
p = pathlib.Path(sys.argv[1])
lines = p.read_text().splitlines(keepends=True)
del lines[int(sys.argv[2]) - 1]
p.write_text("".join(lines))' "$list" "$line"
    python3 scripts/host-renumber-after-delete.py "$index" skin/*.json >/dev/null
    python3 scripts/host-renumber-after-delete.py "$index" docs/dsp-knowledge/host-parameters.md --doc >/dev/null
    count=$((count + 1))
done < <(printf '%s' "$pairs" | sort -rn)
python3 scripts/host-list-lock.py update --accept-removal >/dev/null
echo "host-list-remove: $count entries left the host list; $(grep -c '^HOST_' "$list") remain"
