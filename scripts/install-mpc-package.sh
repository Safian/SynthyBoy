#!/bin/bash
# SynthyBoy developer package installer. Shared by the Key 61 and XL wrappers.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
set -euo pipefail

read -r -a ssh_options <<< "$(bash "$(dirname "$0")/device-env.sh" --ssh-options)"
case "${1-}" in
    key61)
        device=k61
        host_var=MPC_K61_HOST
        plugin_root='/sdcard/VST2 Plugins'
        filmstrips=/var/tmp/filmstrips
        arch=arm32
        other_arch=arm64
        ;;
    xl)
        device=xl
        host_var=MPC_XL_HOST
        plugin_root='/nvme/VST2 Plugins'
        filmstrips=/var/volatile/tmp/filmstrips
        arch=arm64
        other_arch=arm32
        ;;
    *) echo "Use k61-install.sh or xl-install.sh." >&2; exit 2 ;;
esac
shift

usage() {
    printf 'Usage: %s-install.sh PACKAGE_DIR\n' "$device"
    printf 'Install the supplied SynthyBoy package and restart acvs without opening a project.\n'
    printf 'The device address comes from MPC_K61_HOST / MPC_XL_HOST (user@address; or devices.env, see scripts/device-env.sh).\n'
}
if [[ "${1-}" == --help || "${1-}" == -h ]]; then
    usage
    exit 0
fi
host=$(bash "$(dirname "$0")/device-env.sh" "$host_var") || exit 2
if [[ "$#" != 1 || ! -d "$1" ]]; then
    usage >&2
    exit 2
fi

package=$1
if [[ ! -d "$package/Plugin Skins" || ! -f "$package/plugin.json" || ! -f "$package/version.xml" ]]; then
    echo "Expected Plugin Skins, plugin.json and version.xml in $package." >&2
    exit 2
fi
if [[ -e "$package/VST" && ! -s "$package/VST/synthyboy-$arch.so" ]]; then
    echo "Missing VST/synthyboy-$arch.so in $package." >&2
    exit 2
fi
# The pages are drawn by the native editor through the overlay GPU helper (no host fallback widgets,):
# a package without it would leave the pages empty and would delete the helper that is installed.
if [[ -e "$package/VST" && ! -x "$package/VST/synthyboy-overlay-gpu-$arch" ]]; then
    echo "Missing VST/synthyboy-overlay-gpu-$arch in $package; the pages would stay empty." >&2
    exit 2
fi

# Complete the local archive before the remote side can activate anything.
# SYNTHYBOY_SKIP_SKIN_VALIDATION=1 installs a saved older package (.hw-local/mpc-builds) whose page set the current validator rejects.
if [[ "${SYNTHYBOY_SKIP_SKIN_VALIDATION-}" == 1 ]]; then
    echo "Skin validation skipped (SYNTHYBOY_SKIP_SKIN_VALIDATION=1)." >&2
else
    validate_args=()
    if [[ ! -e "$package/VST" && ! -e "$package/Content" ]]; then
        validate_args+=(--skin-only)
    fi
    python3 "$(dirname "$0")/validate_synthyboy_skin.py" ${validate_args[@]+"${validate_args[@]}"} "$package"
fi
scratch=$(mktemp -d)
archive="$scratch/package.tar"
trap 'rm -rf "$scratch"' EXIT
trap 'exit 1' HUP INT TERM
(cd "$package" && find 'Plugin Skins' -type f ! -name '._*' ! -name .DS_Store -exec shasum -a 256 {} +) > "$scratch/skin.sha256"
# BusyBox tar on the MPC cannot restore the macOS default GNU sparse entries.
COPYFILE_DISABLE=1 tar --format=ustar --exclude '._*' --exclude '.DS_Store' -cf "$archive" -C "$package" . -C "$scratch" skin.sha256

# Keep the remote script outside command substitution for the Bash shipped with macOS.
cat > "$scratch/remote.sh" <<'REMOTE'
set -eu

staged_project=${staged_project-}
target="$plugin_root/Safian - VST - SynthyBoy"
work="$plugin_root/.synthyboy-install"
candidate="$work/package"
previous="$work/previous"
restart_needed=0
committed=0

mkdir -p "$plugin_root"
if ! mkdir "$work"; then
    [ -z "$staged_project" ] || rm -f "$staged_project"
    echo "An install is in progress or awaiting recovery in $work." >&2
    exit 1
fi

finish() {
    status=$?
    trap - EXIT
    if [ "$committed" = 0 ]; then
        # Once moved into place, the candidate no longer exists at its old path.
        if [ "$restart_needed" = 1 ] && [ ! -d "$candidate" ]; then
            mv "$target" "$candidate" || exit 1
        fi
        if [ -d "$previous" ]; then
            mv "$previous" "$target" || exit 1
        fi
    fi
    [ -z "$staged_project" ] || rm -f "$staged_project"   # left only by a failed install
    if [ "$restart_needed" = 1 ]; then
        systemctl start acvs || status=1
    fi
    rm -rf "$work"
    exit "$status"
}
trap finish EXIT
trap 'exit 1' HUP INT TERM

mkdir "$candidate"
tar -xf - -C "$candidate"
(cd "$candidate" && sha256sum -c skin.sha256 > /dev/null)
rm "$candidate/skin.sha256"

# Package directories replace their installed counterparts. Keep optional
# directories that were omitted, as on a skin-only build, and local extras.
for old in "$target"/* "$target"/.[!.]* "$target"/..?*; do
    [ -e "$old" ] || [ -L "$old" ] || continue
    new="$candidate/${old##*/}"
    [ -e "$new" ] || [ -L "$new" ] || cp -R "$old" "$new"
done
if [ ! -s "$candidate/VST/synthyboy-$arch.so" ]; then
    echo "No $arch SynthyBoy binary in the package or installed VST folder." >&2
    exit 1
fi
# Keep the installed binary and helper for the other architecture when a
# development package only builds this device's architecture.
for name in "synthyboy-$other_arch.so" "synthyboy-overlay-gpu-$other_arch"; do
    old="$target/VST/$name"
    new="$candidate/VST/$name"
    if [ -f "$old" ] && [ ! -e "$new" ]; then
        cp -p "$old" "$new"
    fi
done

# Check both kinds of capacity on the filesystem backing the host cache:
# a large cache can exhaust blocks, and many small files can exhaust inodes.
# Keep a reserve for re-populating the host's caches after restart.
filmstrip_headroom() {
    probe="$filmstrips"
    if [ -L "$probe" ]; then
        echo "Refusing a symlink as the filmstrip cache directory." >&2
        return 2
    fi
    if [ ! -d "$probe" ]; then
        if [ -e "$probe" ]; then
            echo "Filmstrip cache is not a directory." >&2
            return 2
        fi
        probe=${filmstrips%/*}
    fi
    # MPC BusyBox df lacks -i; stat reports both kinds of headroom.
    stats=$(stat -f -c '%b %a %c %d' "$probe") || return 2
    printf '%s\n' "$stats" | awk '
        NF != 4 || $1 !~ /^[0-9]+$/ || $2 !~ /^[0-9]+$/ ||
                   $3 !~ /^[0-9]+$/ || $4 !~ /^[0-9]+$/ ||
                   $1 == 0 || $3 == 0 || $2 > $1 || $4 > $3 { exit 2 }
        { printf "Filmstrip filesystem: %s/%s blocks and %s/%s inodes available.\n", $2, $1, $4, $3
          exit ($2 * 20 < $1 || $4 * 100 < $3) ? 1 : 0 }
    '
}

cache_status=0
filmstrip_headroom || cache_status=$?
if [ "$cache_status" = 1 ]; then
    echo "Low filmstrip cache headroom; checking again after the stopped-host cleanup." >&2
elif [ "$cache_status" != 0 ]; then
    echo "Cannot inspect filmstrip cache capacity; leaving the installed package in place." >&2
    exit 1
fi

restart_needed=1
systemctl stop acvs
if [ "$arch" = arm64 ]; then
    sleep 2
    rm -f /tmp/synthyboy-overlay-*
else
    rm -f /tmp/synthyboy-overlay-status.txt
fi
if [ -d "$filmstrips" ]; then
    # Delete one entry at a time: an exhausted cache can contain more names
    # than the shell can pass to one rm invocation. Do not follow symlinks.
    if [ -L "$filmstrips" ]; then
        echo "Refusing to clean a symlinked filmstrip cache: $filmstrips" >&2
        exit 1
    fi
    for image in "$filmstrips"/temp_*.img; do
        [ -f "$image" ] && [ ! -L "$image" ] || continue
        rm -f "$image"
    done
fi
if ! filmstrip_headroom; then
    echo "Filmstrip cache has insufficient or unverifiable headroom after cleanup; keeping the installed package." >&2
    exit 1
fi
[ ! -d "$target" ] || mv "$target" "$previous"
mv "$candidate" "$target"
md5sum "$target/VST/synthyboy-$arch.so"
if [ -n "$staged_project" ]; then
    mv "$staged_project" "${staged_project%.staged}"
    echo "test project reset (the stale stored Q-Link map is emptied)"
fi
systemctl start acvs
committed=1
restart_needed=0
REMOTE
remote=$(< "$scratch/remote.sh")

# The test project always holds the plugin as this package defines it: a Q-Link map it stored from an earlier parameter numbering
# is emptied (scripts/device-test-project.sh). The emptied copy is staged beside the project here and moved into place by the remote
# step between the package swap and the host start, so a failed install leaves the project as it was. A device without the test
# project only gets a note.
staged_project=
qlinks=$(find "$package/Plugin Skins" -name Q-Links.json 2>/dev/null | head -n 1)
if [[ -n "$qlinks" ]]; then
    staged_project=$(bash "$(dirname "$0")/device-test-project.sh" --device "$device" stage "$qlinks") || echo "test project not reset (see the line above)" >&2
fi

ssh "${ssh_options[@]}" "$host" \
    "plugin_root='$plugin_root'; filmstrips='$filmstrips'; arch='$arch'; other_arch='$other_arch'; staged_project='$staged_project'
$remote" < "$archive"
echo "installed; app started"
