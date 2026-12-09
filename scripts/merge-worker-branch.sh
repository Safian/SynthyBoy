#!/usr/bin/env bash
# SynthyBoy - merge a finished worker branch, uniting the measurement rows and rebuilding the measurements page.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# usage: scripts/merge-worker-branch.sh BRANCH "MERGE SUBJECT" [--trailer "Co-Authored-By: ..."] [--keep]
#   Merges a finished worker branch into the current branch with --no-ff. A conflict in docs/measurements/measurements.csv is resolved as the
#   union of both sides (~/.agents/tools/merge-union) and the generated page docs/measurements/README.md is rebuilt in the merge commit; any
#   other conflict stops the script with the list and leaves the merge open. Refuses when the branch's worktree has uncommitted or untracked
#   files. After the merge it removes the branch's worktree and deletes the branch, unless --keep. Never pushes. Other uncommitted files of
#   the checkout are left alone. Prints the merge commit and the changed code files (not scripts/ or docs/). Exit 0 ok, 1 refused or conflict.
set -euo pipefail
if [[ $# -lt 2 || "$1" == "--help" || "$1" == "-h" ]]; then sed -n '5,10p' "$0" | sed 's/^# \{0,1\}//'; [[ $# -ge 1 && "$1" == -* ]] && exit 0 || exit 1; fi
branch="$1"; subject="$2"; shift 2
trailer=""; keep=0
while [[ $# -gt 0 ]]; do
    case "$1" in
        --trailer) trailer="$2"; shift 2 ;;
        --keep) keep=1; shift ;;
        *) echo "unknown argument: $1" >&2; exit 1 ;;
    esac
done
root="$(git rev-parse --show-toplevel)"; cd "$root"
csv=docs/measurements/measurements.csv; page=docs/measurements/README.md
wt="$(git worktree list --porcelain | awk -v b="refs/heads/$branch" '/^worktree /{w=$2} /^branch /{if ($2==b) print w}')"
if [[ -n "$wt" && -n "$(git -C "$wt" status --porcelain)" ]]; then echo "refused: $wt has uncommitted or untracked files" >&2; git -C "$wt" status --short >&2; exit 1; fi
msg=(-m "$subject"); [[ -n "$trailer" ]] && msg+=(-m "$trailer")
if ! git merge --no-ff --no-commit "$branch" >/dev/null 2>&1; then
    others="$(git diff --name-only --diff-filter=U | grep -v -e "^$csv\$" -e "^$page\$" || true)"
    if [[ -n "$others" ]]; then echo "conflict, merge left open:" >&2; echo "$others" >&2; exit 1; fi
    if git diff --name-only --diff-filter=U | grep -q "^$csv\$"; then "$HOME/.agents/tools/merge-union" "$csv" >/dev/null; fi
    if git diff --name-only --diff-filter=U | grep -q "^$page\$"; then git checkout --ours -- "$page"; fi
fi
python3 scripts/build-measurements.py >/dev/null
git add -- "$csv" "$page"
git commit -q "${msg[@]}"
if [[ $keep -eq 0 ]]; then
    [[ -n "$wt" ]] && git worktree remove --force --force "$wt"
    git branch -q -d "$branch"
fi
echo "merged $branch as $(git rev-parse --short HEAD)"
git diff --name-only HEAD^1 HEAD | grep -v -e '^scripts/' -e '^docs/' || true
