#!/bin/sh
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/push-develop.sh [--dry-run] [--merge-only] [--full-check] [--skip BRANCH]...
# The ONE way work goes to develop. Collects everything first, then pushes:
#   1. fetches, merges origin/develop and every branch checked out in another worktree of this repository (the other sessions' branches)
#      with scripts/merge-branch-rebuild-skins.sh; the product version files keep this branch's version;
#   2. regenerates what follows the merged skin (manual markers, control reference) and commits it;
#   3. with --full-check runs scripts/check-merged.sh --full unless this exact tree already passed it (the checks of a change are run once with the change, not here);
#   4. fetches again; when a branch moved meanwhile it starts over (three rounds at most), else pushes HEAD to origin develop.
# --dry-run: prints what each branch has beyond HEAD and stops. --merge-only: steps 1 and 2 only (before a device build). Needs a clean tree and, for --full-check, MPC_SDK.
# --skip BRANCH: leaves out the branch of another worktree whose work is not finished; may be given more than once.
# Exit 1 with the failing step: a conflict outside the skin archives, a failed check, a refused push. Nothing is pushed then.
set -eu
dry=0; check=0; merge_only=0; skipped=
while [ $# -gt 0 ]; do
    case $1 in
        --dry-run) dry=1 ;;
        --full-check) check=1 ;;
        --merge-only) merge_only=1 ;;
        --skip) [ $# -ge 2 ] || { sed -n 4,14p "$0"; exit 1; }; skipped="$skipped $2"; shift ;;
        *) sed -n 4,14p "$0"; exit 1 ;;
    esac
    shift
done
cd "$(git rev-parse --show-toplevel)"
here=$(git symbolic-ref --short HEAD)
stamp="$(git rev-parse --git-common-dir)/push-develop-checked"
[ -z "$(git status --porcelain)" ] || { echo "push-develop: the tree has uncommitted changes" >&2; exit 1; }

for branch in $skipped; do git rev-parse -q --verify "refs/heads/$branch" >/dev/null || { echo "push-develop: --skip $branch: no such branch" >&2; exit 1; }; done

others() {   # the branches of the other worktrees, without develop, this branch and the skipped ones
    git worktree list --porcelain | sed -n 's|^branch refs/heads/||p' | while read -r branch; do
        case " $here develop $skipped " in *" $branch "*) ;; *) echo "$branch" ;; esac
    done
}
pending() {   # prints "COUNT BRANCH" for every source that has commits HEAD lacks
    for branch in origin/develop $(others); do
        count=$(git rev-list --count "HEAD..$branch")
        [ "$count" -eq 0 ] || echo "$count $branch"
    done
}

round=0
while :; do
    round=$((round + 1))
    [ "$round" -le 3 ] || { echo "push-develop: the branches kept moving for three rounds" >&2; exit 1; }
    git fetch -q origin
    todo=$(pending)
    echo "push-develop: round $round, to merge: ${todo:-nothing}" | tr '\n' ' '; echo
    [ "$dry" -eq 0 ] || exit 0
    if [ "$(git rev-list --count HEAD..origin/develop)" -gt 0 ]; then
        scripts/merge-branch-rebuild-skins.sh origin/develop
    fi
    side=$(others)
    [ -z "$side" ] || scripts/merge-branch-rebuild-skins.sh --keep mpc-package/version.xml --keep scripts/tests/test_product_version.py $side
    python3 scripts/sync-control-markers.py >/dev/null
    python3 scripts/build-control-reference.py >/dev/null
    if [ -n "$(git status --porcelain)" ]; then
        git add -A
        git commit -qm "After the merges: the manual markers and the control reference follow the merged skin"
    fi
    [ "$merge_only" -eq 0 ] || { echo "push-develop: merged, HEAD $(git rev-parse --short HEAD)"; exit 0; }
    tree=$(git rev-parse 'HEAD^{tree}')
    if [ "$check" -eq 1 ] && [ "$(cat "$stamp" 2>/dev/null || true)" != "$tree" ]; then
        scripts/check-merged.sh --full || { echo "push-develop: the full check failed, nothing is pushed" >&2; exit 1; }
        [ -z "$(git status --porcelain)" ] || { echo "push-develop: the check changed the tree" >&2; exit 1; }
        echo "$tree" > "$stamp"
    fi
    git fetch -q origin
    [ -n "$(pending)" ] || break
done
[ "$(git rev-list --count origin/develop..HEAD)" -gt 0 ] || { echo "push-develop: develop already has everything"; exit 0; }
git push -q origin HEAD:develop
echo "push-develop: pushed $(git rev-parse --short HEAD) to develop"
