#!/bin/sh
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/merge-branch-rebuild-skins.sh [--keep PATH]... BRANCH...
# Merges each BRANCH into the current branch, one merge commit per branch. The skin archives (mpc-package/skins) are binary, so they are
# rebuilt from the merged skin (scripts/skin-archives-rebuild.sh) instead of picking a side. --keep PATH: PATH keeps this branch's version.
# Stops with exit 1 at the first branch that conflicts outside the archives (the merge is left open), whose merged skin does not build
# (the merge is taken back, the errors are printed) or when a merge is already open.
set -eu
keep=""
while [ "${1:-}" = "--keep" ]; do keep="$keep $2"; shift 2; done
[ "$#" -ge 1 ] || { sed -n 4,7p "$0"; exit 1; }
cd "$(git rev-parse --show-toplevel)"
[ ! -e "$(git rev-parse --git-dir)/MERGE_HEAD" ] || { echo "merge-branch-rebuild-skins: a merge is already open" >&2; exit 1; }
for branch in "$@"; do
    if [ "$(git rev-list --count "HEAD..$branch")" -eq 0 ]; then echo "merge-branch-rebuild-skins: $branch has nothing new"; continue; fi
    git merge --no-commit --no-ff "$branch" >/dev/null 2>&1 || true
    for path in $keep; do git checkout HEAD -- "$path"; done
    other=$(git diff --name-only --diff-filter=U | grep -v '^mpc-package/skins/' || true)
    [ -z "$other" ] || { echo "merge-branch-rebuild-skins: $branch conflicts in:" >&2; echo "$other" >&2; exit 1; }
    if ! out=$(scripts/skin-archives-rebuild.sh 2>&1); then
        echo "merge-branch-rebuild-skins: the merged skin of $branch does not build, the merge is taken back:" >&2
        echo "$out" | grep -E '^(ERROR|FAIL)|rror:' | head -8 >&2
        git merge --abort
        exit 1
    fi
    git add -A
    git commit -qm "Merge $branch; the skin archives are rebuilt from the merged skin"
    echo "merge-branch-rebuild-skins: merged $branch as $(git rev-parse --short HEAD)"
done
