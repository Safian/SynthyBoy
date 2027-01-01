#!/bin/bash
# SynthyBoy - release-candidate.sh: one command from a clean, merged tree to the two release archives.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# usage: scripts/release-candidate.sh --source-url URL [--out DIR] [--jobs N] [--sequential] [--skip-check] [--allow-dirty] [--skin-archive FILE] [--screen-base REF]
#   Runs side by side (two heavy slots): the full check of the tree (scripts/check-merged.sh --full) and the release build of both
#   architectures (scripts/build-mpc.sh --release --arch all, in its own build tree). When both pass it packs the two archives
#   (scripts/package-mpc-release.py: SynthyBoy-MPC-<version>-armv7.zip and -aarch64.zip, each with its .sha256).
#   --source-url URL  where the source of this build is published (written into the archives; required by the licence)
#   --out DIR         where everything goes (default: .hw-local/mpc-builds/rc-<version>-<commit> above the project folder, scripts/workspace_path.py)
#   --jobs N          build jobs per run (default 4)
#   --sequential      the check first, the two architecture builds only when it passed
#   --skip-check      skip the full suite if it already passed at this commit. Frozen host list and current photos are always required.
#   --screen-base REF compare the current UI against the commit before the work
#   --allow-dirty     accept uncommitted changes and untracked files (the archives then do not match a commit)
#   --skin-archive FILE  select one verified skin for both release architectures
# The version comes from mpc-package/version.xml. Nothing is installed, pushed or tagged.
# Prints one line per step and the archive paths with their checksums; exit 0 all passed, 1 a step failed, 2 usage.
# Each run uses its own DIR/run.XXXXXXXX folder. Only a successful run contains zips/.
set -u
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/.." && pwd)
cd "$repo"
url=""; out=""; skin_archive=""; jobs=4; sequential=0; skip_check=0; allow_dirty=0; screen_base=""
while [ $# -gt 0 ]; do
    case "$1" in
        -h|--help) sed -n '6,20p' "$0"; exit 0 ;;
        --source-url) url=${2-}; shift 2 ;;
        --out) out=${2-}; shift 2 ;;
        --jobs) jobs=${2-}; shift 2 ;;
        --screen-base) [ "$#" -ge 2 ] && [ -n "$2" ] || { echo "release-candidate.sh: --screen-base requires a revision" >&2; exit 2; }; screen_base=$2; shift 2 ;;
        --skin-archive) [ "$#" -ge 2 ] && [ -n "$2" ] || { echo "release-candidate.sh: --skin-archive requires a file" >&2; exit 2; }; skin_archive=$2; shift 2 ;;
        --sequential) sequential=1; shift ;;
        --skip-check) skip_check=1; shift ;;
        --allow-dirty) allow_dirty=1; shift ;;
        *) echo "release-candidate.sh: unknown argument '$1'" >&2; sed -n '6p' "$0" >&2; exit 2 ;;
    esac
done
[ -n "$url" ] || { echo "release-candidate.sh: --source-url is required" >&2; exit 2; }
if [ "$allow_dirty" = 0 ] && [ -n "$(git status --porcelain --untracked-files=normal)" ]; then
    echo "release-candidate.sh: the tree has uncommitted changes or untracked files (commit or remove them, or pass --allow-dirty)" >&2; exit 2
fi
version=$(sed -n 's:.*<version>\([0-9][0-9.]*\)\.0</version>.*:\1:p' mpc-package/version.xml | head -n 1)
[ -n "$version" ] || { echo "release-candidate.sh: no <version> in mpc-package/version.xml" >&2; exit 2; }
commit=$(git rev-parse --short=8 HEAD)
if [ -z "$out" ]; then
    root=$(python3 "$repo/scripts/workspace_path.py" mpc-builds) || exit 1
    out="$root/rc-$version-$commit"
fi
mkdir -p "$out" || exit 1
out=$(cd "$out" && mktemp -d "$PWD/run.XXXXXXXX") || exit 1
echo "candidate: $out"

# The merged-tree check treats stale photos as advisory. Release candidates require them.
case "$version" in   # the parameter list is frozen from 1.0 on (docs/RELEASE.md)
    0.*) python3 "$here/host-list-lock.py" check || exit 1 ;;
    *) python3 "$here/host-list-lock.py" check --require-frozen || exit 1 ;;
esac
photo_args=()
if [ -n "$screen_base" ]; then photo_args+=(--base "$screen_base"); fi
python3 "$here/screen_freshness.py" ${photo_args[@]+"${photo_args[@]}"} || exit 1

run_check() {   # check-merged.sh takes its own build slots
    SB_RC_PHOTOS_VERIFIED=1 bash "$here/check-merged.sh" --full --jobs "$jobs" --log "$out/check.log" > "$out/check.summary" 2>&1
}
run_build() {
    local args=()
    if [ -n "$skin_archive" ]; then args+=(--skin-archive "$skin_archive"); fi
    # Each architecture acquires its own slot in build-mpc.sh.
    bash "$here/build-mpc.sh" --arch all --release --out "$out/plugin" --build-dir "$repo/build-mpc/release-tree" --jobs "$jobs" ${args[@]+"${args[@]}"} > "$out/build.log" 2>&1
}
check_status=0; build_status=0
if [ "$skip_check" = 1 ]; then
    run_build; build_status=$?
elif [ "$sequential" = 1 ]; then
    run_check; check_status=$?
    if [ "$check_status" = 0 ]; then run_build; build_status=$?; else build_status=-1; fi
else
    run_check & check_pid=$!
    run_build & build_pid=$!
    wait "$check_pid"; check_status=$?
    wait "$build_pid"; build_status=$?
fi

status=0
if [ "$skip_check" = 1 ]; then echo "check: SKIPPED (--skip-check: the full suite did not run in this call; the archives are unverified by it)"
elif [ "$check_status" = 0 ]; then echo "check: ok ($out/check.summary)"
else echo "check: FAILED ($out/check.summary)"; grep -E "FAILED|FAIL" "$out/check.summary" | head -n 12; status=1; fi
case "$build_status" in
    0) echo "build: ok ($version, $commit)" ;;
    -1) echo "build: not run (the check failed)"; status=1 ;;
    *) echo "build: FAILED ($out/build.log)"; grep -i -E "error|FAIL" "$out/build.log" | tail -n 12; status=1 ;;
esac
[ "$status" = 0 ] || exit 1

plugin_json=$(find "$out/plugin" -maxdepth 3 -name plugin.json | head -n 1)
[ -n "$plugin_json" ] || { echo "pack: FAILED (no plugin.json under $out/plugin)"; exit 1; }
stage="$out/.incomplete"
if python3 "$here/package-mpc-release.py" --plugin-dir "$(dirname "$plugin_json")" --out "$stage" --source-url "$url" --arch all > "$out/pack.log" 2>&1; then
    for arch in armv7 aarch64; do
        files=("$stage"/SynthyBoy-MPC-*-"$arch".zip)
        [ "${#files[@]}" = 1 ] && [ -s "${files[0]}" ] && [ -s "${files[0]}.sha256" ] || {
            echo "pack: FAILED (missing or ambiguous $arch output in $stage)" >&2; exit 1
        }
    done
    mv "$stage" "$out/zips" || exit 1
    echo "pack: ok"
    for z in "$out"/zips/*.zip; do echo "  $z  sha256 $(cut -d' ' -f1 "$z.sha256")"; done
else
    echo "pack: FAILED ($out/pack.log)"; tail -n 12 "$out/pack.log"; exit 1
fi
