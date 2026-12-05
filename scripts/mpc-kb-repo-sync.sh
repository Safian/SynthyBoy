#!/usr/bin/env bash
# Usage: mpc-kb-repo-sync.sh URL TARGET_DIR [--keep PATH]... [--drop GLOB]... [--rename SRC=DST]... [--max-file-bytes N]
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Brings a copy of a git repository inside the MPC expert knowledge base up to date: shallow clone, tracked files only
# (no .git), optional subset (--keep), removals (--drop, glob relative to the repo root), renames (--rename, used to make
# dot-directories indexable), files over --max-file-bytes (default 5000000) left out. Writes COMMIT.txt (sha, commit date,
# URL, check date) into TARGET_DIR; refreshes the Commit/Letoltve lines of an existing LICENSE-INFO.txt.
# The expert indexer (scripts/mpc_expert_knowledge.py) reads the result on `mpc-expert index`.
# Quiet on success (one summary line), exit 0/1, safe to run twice.
set -euo pipefail

usage() { sed -n '2,10p' "$0" | sed 's/^# \{0,1\}//'; }
if [[ "${1:-}" == "--help" || "${1:-}" == "-h" ]]; then usage; exit 0; fi
[[ $# -lt 2 ]] && { usage; exit 1; }

url=$1; target=$2; shift 2
keep=(); drop=(); rename=(); maxbytes=5000000
while [[ $# -gt 0 ]]; do
  case $1 in
    --keep) keep+=("$2"); shift 2 ;;
    --drop) drop+=("$2"); shift 2 ;;
    --rename) rename+=("$2"); shift 2 ;;
    --max-file-bytes) maxbytes=$2; shift 2 ;;
    *) echo "unknown argument: $1" >&2; exit 1 ;;
  esac
done

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
git clone --quiet --depth 1 "$url" "$work/repo"
sha=$(git -C "$work/repo" rev-parse HEAD)
cdate=$(git -C "$work/repo" log -1 --format=%cI)
mkdir "$work/stage"
if [[ ${#keep[@]} -gt 0 ]]; then
  existing=()
  for p in "${keep[@]}"; do git -C "$work/repo" cat-file -e "HEAD:$p" 2>/dev/null && existing+=("$p"); done
  [[ ${#existing[@]} -gt 0 ]] && git -C "$work/repo" archive HEAD -- "${existing[@]}" | tar -x -C "$work/stage"
else
  git -C "$work/repo" archive HEAD | tar -x -C "$work/stage"
fi
find "$work/stage" -type f -size +"${maxbytes}"c -delete
for r in ${rename[@]+"${rename[@]}"}; do
  src=${r%%=*}; dst=${r#*=}
  [[ -e "$work/stage/$src" ]] && { mkdir -p "$(dirname "$work/stage/$dst")"; mv "$work/stage/$src" "$work/stage/$dst"; }
done
for g in ${drop[@]+"${drop[@]}"}; do (cd "$work/stage" && rm -rf $g); done
mkdir -p "$target"
rsync -a --delete --exclude COMMIT.txt --exclude LICENSE-INFO.txt "$work/stage/" "$target/"
printf '%s %s\n%s\nchecked %s\n' "$sha" "$cdate" "$url" "$(date +%F)" > "$target/COMMIT.txt"
[[ -f "$target/LICENSE-INFO.txt" ]] && SHA=$sha CDATE=$cdate TODAY=$(date +%F) perl -pi -e 's/^Commit:.*/Commit: $ENV{SHA} $ENV{CDATE}/; s/^Letöltve:.*/Letöltve: $ENV{TODAY} (git clone --depth 1)/' "$target/LICENSE-INFO.txt"
echo "synced $url -> $target at ${sha:0:7} ($(find "$target" -type f | wc -l | tr -d ' ') files)"
