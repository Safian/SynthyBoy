#!/usr/bin/env bash
# SynthyBoy - one step device build: builds the package for ONE device's architecture, saves it under .hw-local/mpc-builds/ and installs it.
# One entry point for both architectures.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Usage: scripts/build-and-install.sh k61|xl [--merge] [--release] [--no-install] [--name NAME] [--jobs N] [--open SCREEN] [--photo OUT] [-- BUILD-MPC-ARGS...]
#   k61 selects ARMv7, xl selects AArch64.
#
#   --merge       first merges origin/develop and the branch of every other worktree into this branch (scripts/push-develop.sh --merge-only)
#   --release     the public release mode (build-mpc.sh --release: no developer log, no diagnostic files)
#   --no-install  build and save only; install later with scripts/k61-install.sh / xl-install.sh "<saved folder>/Safian - VST - SynthyBoy"
#   --name NAME   the folder name under .hw-local/mpc-builds/ (default: <branch>-<commit>[-dirty-<time>]-<arch>[-release])
#   --jobs N      parallel compile jobs inside the container (default: the number of CPUs of this machine)
#   --open SCREEN after the install: open the test project and this screen on the device (a tab name such as "Osc A" or a view id), confirmed step by step
#   --photo OUT   after the install (and --open): write OUT.png, the picture the owner sees (host and plugin layer), and OUT-host.png
#   -- ARGS       passed to scripts/build-mpc.sh unchanged (e.g. -- --cmake-arg -DSYNTHYBOY_MPC_SPECTRUM=OFF)
#
# Environment: MPC_SDK (default: .hw-local/mpc-knowledge/docs-official/mpc-sdk above the main checkout), MPC_BUILDS (default: .hw-local/mpc-builds there; scripts/workspace_path.py),
# and what build-mpc.sh and install-mpc-package.sh read (MPC_BUILD_IMAGE, MPC_DOCKER, SYNTHYBOY_SKIP_SKIN_VALIDATION).
#
# Order: build (into a staging folder next to the archive) -> move to the archive and add a README line -> install. The installer keeps only the
# installation it replaced, on the device: the archive is the lasting backup, so a package worth keeping is never lost by a later run. An existing archive folder is never overwritten.
# Exit codes: 0 done, 2 usage, 1 build, archive or install failed.

set -euo pipefail

usage() { sed -n '7,19p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; }

me="build-and-install.sh ${1-}"
case "${1-}" in
    k61) arch=arm32; arch_label=armv7;   presets=k61; installer=k61-install.sh; device=k61 ;;
    xl)  arch=arm64; arch_label=aarch64; presets=xl;  installer=xl-install.sh;  device=xl ;;
    -h|--help) usage; exit 0 ;;
    *) usage >&2; exit 2 ;;
esac
shift

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
. "$repo_root/scripts/device-env.sh"
# The workspace store (.hw-local) is found above the main checkout, at any depth.
workspace() { python3 "$repo_root/scripts/workspace_path.py" "$1"; }

merge=0
release=0
install=1
name=""
jobs="$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)"
open_screen=""
photo=""
extra=()
while [[ $# -gt 0 ]]; do
    case "$1" in
        --merge) merge=1 ;;
        --release) release=1 ;;
        --no-install) install=0 ;;
        --name) [[ $# -ge 2 ]] || { usage >&2; exit 2; }; name="$2"; shift ;;
        --jobs) [[ $# -ge 2 ]] || { usage >&2; exit 2; }; jobs="$2"; shift ;;
        --open) [[ $# -ge 2 ]] || { usage >&2; exit 2; }; open_screen="$2"; shift ;;
        --photo) [[ $# -ge 2 ]] || { usage >&2; exit 2; }; photo="$2"; shift ;;
        --) shift; extra=("$@"); break ;;
        -h|--help) usage; exit 0 ;;
        *) echo "$me: unknown option $1" >&2; usage >&2; exit 2 ;;
    esac
    shift
done

export MPC_SDK="${MPC_SDK:-$(workspace mpc-knowledge/docs-official/mpc-sdk)}"
builds="${MPC_BUILDS:-$(workspace mpc-builds)}"
[[ -d "$MPC_SDK" ]] || { echo "$me: no MPC SDK at $MPC_SDK (set MPC_SDK)" >&2; exit 1; }
[[ -d "$builds" ]] || { echo "$me: no build archive at $builds (set MPC_BUILDS)" >&2; exit 1; }

if [[ $merge -eq 1 ]]; then "$repo_root/scripts/push-develop.sh" --merge-only; fi

commit="$(git -C "$repo_root" rev-parse --short=8 HEAD)"
branch="$(git -C "$repo_root" rev-parse --abbrev-ref HEAD)"
if [[ "$branch" == HEAD ]]; then   # a detached worktree: name it after a branch whose tip is this commit (develop first), else "detached"
    tips="$(git -C "$repo_root" for-each-ref --points-at HEAD --format='%(refname:lstrip=-1)' refs/heads refs/remotes | grep -vx HEAD || true)"
    if grep -qx develop <<< "$tips"; then branch=develop; else branch="$(head -n 1 <<< "$tips")"; fi
    branch="${branch:-detached}"
fi
dirty=""
if [[ -n "$(git -C "$repo_root" status --porcelain --untracked-files=no)" ]]; then
    dirty="-dirty-$(date +%H%M%S)"
fi
if [[ -z "$name" ]]; then
    slug="$(printf '%s' "$branch" | tr '/' '-' | tr -c 'A-Za-z0-9._-' '-')"
    name="$slug-$commit$dirty-$arch_label"
    [[ "$release" == 1 ]] && name="$name-release"
fi
[[ "$name" != */* && "$name" != .* ]] || { echo "$me: --name must be a plain folder name" >&2; exit 2; }
saved="$builds/$name"
[[ ! -e "$saved" ]] || { echo "$me: $saved exists; pass another --name (an archived package is never overwritten)" >&2; exit 1; }

stage="$(mktemp -d "$builds/.build-$name.XXXXXX")"
cleanup() {
    rm -rf "${stage:-}"
    device_lock_release
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM
build_args=(--arch "$arch" --xpl-presets "$presets" --jobs "$jobs" --out "$stage")
[[ "$release" == 1 ]] && build_args+=(--release)
echo "$me: building $branch $commit$dirty for the $arch_label device into $saved"
"$repo_root/scripts/build-mpc.sh" "${build_args[@]}" ${extra[@]+"${extra[@]}"}

package="$stage/Safian - VST - SynthyBoy"
binary="$package/VST/synthyboy-$arch.so"
[[ -s "$binary" ]] || { echo "$me: the build left no $binary" >&2; exit 1; }
if command -v md5 > /dev/null; then sum="$(md5 -q "$binary")"; else sum="$(md5sum "$binary" | cut -d' ' -f1)"; fi

mkdir "$saved"
mv "$package" "$saved/"
note="- $name: $me, branch $branch $commit$dirty, $arch_label only$([[ "$release" == 1 ]] && echo ', release mode'), $(date '+%Y-%m-%d %H:%M')."
printf '%s\n    %s md5 %s\n' "$note" "$arch" "$sum" >> "$builds/README.md"
echo "$me: saved $saved ($arch md5 $sum)"

if [[ "$install" == 1 ]]; then
    device_lock_acquire "$device" || { echo "$me: could not acquire device lock" >&2; exit 1; }
    SB_DEVICE_LOCK_HELD=1 "$repo_root/scripts/$installer" "$saved/Safian - VST - SynthyBoy"
    echo "$me: installed $name"
    if [[ -n "$open_screen" || -n "$photo" ]]; then
        # the app restarts on the project selector; the tool opens the test project and the screen and confirms each step (skill mpc-open-screen)
        screen_args=(--device "$device")
        if [[ -n "$open_screen" ]]; then screen_args+=(open "$open_screen"); [[ -n "$photo" ]] && screen_args+=(--photo "$photo"); else screen_args+=(photo "$photo"); fi
        sleep 25      # the host application needs about this long to come up after the installer restarted it
        python3 "$repo_root/.agents/skills/mpc-open-screen/mpc-screen.py" "${screen_args[@]}" \
            || { echo "$me: the package is installed, but the screen could not be opened or pictured (see the message above)" >&2; exit 1; }
    fi
else
    [[ -z "$open_screen$photo" ]] || echo "$me: --open / --photo need the install; skipped"
    echo "$me: not installed; install with scripts/$installer \"$saved/Safian - VST - SynthyBoy\""
fi
