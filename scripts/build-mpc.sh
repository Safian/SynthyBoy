#!/usr/bin/env bash
# SynthyBoy - builds the MPC VST2 shell (shell-mpc) for the 32-bit (ARMv7 hard-float: MPC Key 61 and the other 32-bit MPCs) and the 64-bit (AArch64: MPC XL,
# Live III) MPCs in a Debian 12 Docker container and assembles ONE plugin folder with both binaries.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# The plugin is ALWAYS built with the overlay (on ARM with the GPU helper next to it): the overlay-only skin has no host widgets, the native pages are the base
# and the helper only adds the live curves. There is no switch to turn it off.
#
# Usage: scripts/build-mpc.sh [--arch arm32|arm64|all] [--out DIR] [--jobs N] [--build-dir DIR] [--skins DIR] [--skin-archive FILE] [--list-container panel|popup] [--cmake-arg ARG]... [--bench] [--release] [--skin-only] [--no-validate] [--xpl-presets xl|k61|both|off] [--dump-tool FILE] [--dump-plugin FILE] [--chunks DIR]
#
#   --arch A         arm32 (VST/synthyboy-arm32.so, "file32"), arm64 (VST/synthyboy-arm64.so, "file64") or all (default: both)
#   --out DIR        where the finished plugin folder is assembled (default: per-checkout temporary MPC package)
#   --jobs N         parallel compile jobs inside the container (default 2)
#   --build-dir DIR  root of the CMake trees on the host; one sub directory per architecture (default: per-checkout temporary MPC tree)
#   --skins DIR      copy this directory verbatim into Plugin Skins/ in the output folder (use --skins skin for the editable reference).
#   --skin-archive FILE  use a verified SynthyBoy skin archive with the current functional UI contract; stage both Plugin Skins/ and Content/colors.json.
#                    Default: the archive selected in mpc-package/skins/active-skin.txt (unless --skins or --list-container is supplied).
#                    Not combinable with --skins or --list-container.
#   --list-container C  panel or popup: the list container of THIS package only (default: the token list.container of components/sizes.json, committed: popup). The skin is generated
#                    from components/ into a copy under the package's scratch folder (the repository's skin/ is never touched) and Content/sizes.json carries the same token;
#                    the validator checks the pair. Through build-k61.sh / build-xl.sh: `-- --list-container popup`. Not combinable with --skins.
#   --cmake-arg ARG  an extra argument of the CMake configure step of the plugin module, e.g. --cmake-arg -DSYNTHYBOY_MPC_SPECTRUM=ON (repeatable; no
#                    spaces inside an argument). A CMake tree keeps the options of earlier runs in its cache: when one tree is used for several variants
#                    (--build-dir), pass every option of the variant each time. Not applied to the --bench trees.
#   --bench          also build synthyboy_bench and synthyboy_noteon_bench for each architecture (own CMake tree with SYNTHYBOY_BUILD_TESTS=ON, libstdc++
#                    linked statically) into <out>/bench-<arch>/; they are measurement tools and not part of the plugin folder
#   --release        the public release: -DSYNTHYBOY_MPC_DEV_LOG=OFF (no developer log, no diagnostic files in /tmp; the plugin binary holds no log tag: `strings synthyboy-*.so | grep -c "mpckit\|startup"`
#                    style checks are in docs/ui-components/LOGGING.md). Without it the build is what it always was (log and files on).
#   --skin-only      copy skin/ and run the SDK validation into <out>/ without C++ cross-compilation
#   --no-validate    skip the SDK validator at the end (for tests without binaries)
#   --xpl-presets P  preset browser (.xpl) set: xl, k61 or both generate ONE shared set (written with the XL's plugin path; the Key 61 loads it as it is) from
#                    script/src/presets/**/*.sbpreset into <out>/Safian - VST - SynthyBoy/Presets/ (scripts/gen-xpl-presets.py through the plugin's own effGetChunk);
#                    off leaves it out (default: xl). The .xpl files are build output, never committed. A failed generation aborts the build before any package is replaced.
#   --dump-tool F    the native dump_mpc_chunks tool (default: build-native-<arch>/ of the checkout, built natively by this script)
#   --dump-plugin F  the native synthyboy_mpc library the tool loads (same default)
#   --chunks DIR     use an existing dump_mpc_chunks output directory instead of running the tool
#
# Environment: MPC_SDK (required: path to the MPC plugin SDK), MPC_BUILD_IMAGE or ARMV7_IMAGE (the Docker image; default: the pinned Debian 12 image below;
# an image that already has the cross compilers skips the apt-get step), MPC_DOCKER (the docker command, default: docker).
#
# The plugin folder is assembled from the binaries of THIS run only (VST/ is emptied first), so plugin.json never lists a binary of an older build.
# Why Debian 12: its toolchain (GCC 12.2, glibc 2.36, libstdc++ 3.4.30) is below the glibc 2.39 of the MPC OS 3 firmware, which the SDK
# validator enforces. The source tree is mounted read-only; nothing is written outside the
# build directory and the output folder. Exit codes: 0 built, 2 usage, 3 Docker is not usable (the manual commands are printed), 1 build / check failed.

set -euo pipefail

IMAGE_DEFAULT="debian:12-slim@sha256:734a72b3d6142a71993b4bc580ca01d8ca687f77a2c422d96a961d3376b179bc"
me="build-mpc.sh"

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
arch=all
scratch="/tmp/synthyboy-$(id -u)/$(printf '%s\n' "$repo_root" | cksum | cut -d' ' -f1)/mpc"
out_dir="$scratch/package"
build_dir="$scratch/tree"
jobs=2
skins_dir=""
skin_archive=""
list_container=""
skin_only=0
with_bench=0
release=0
xpl_presets="xl"
dump_tool=""
dump_plugin=""
chunks_dir=""
validate=1
module="shell-mpc/synthyboy_mpc.so"; binary_base="synthyboy"
helper_path="shell-mpc/overlay/gpu-helper/synthyboy-overlay-gpu"
PLUGIN_NAME="Safian - VST - SynthyBoy"
cmake_args=()
orig_args=("$@")   # kept for the re-run under the tree lock below
image="${MPC_BUILD_IMAGE:-${ARMV7_IMAGE:-$IMAGE_DEFAULT}}"
docker_cmd="${MPC_DOCKER:-docker}"

usage() { sed -n '/^# Usage/,/^$/p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; }

while [[ $# -gt 0 ]]; do
    case "$1" in
        --arch|--out|--jobs|--build-dir|--skins|--skin-archive|--list-container|--cmake-arg|--xpl-presets|--dump-tool|--dump-plugin|--chunks)
            [[ $# -ge 2 ]] || { echo "$me: $1 needs a value" >&2; exit 2; }
            case "$1" in
                --arch) arch="$2" ;;
                --out) out_dir="$2" ;;
                --jobs) jobs="$2" ;;
                --build-dir) build_dir="$2" ;;
                --skins) skins_dir="$2" ;;
                --skin-archive) skin_archive="$2" ;;
                --list-container) list_container="$2" ;;
                --xpl-presets) xpl_presets="$2" ;;
                --dump-tool) dump_tool="$2" ;;
                --dump-plugin) dump_plugin="$2" ;;
                --chunks) chunks_dir="$2" ;;
                --cmake-arg)
                    case "$2" in
                        -D?*|-U?*|-G?*|-T?*|-A?*) ;;
                        *) echo "$me: --cmake-arg needs a CMake option (for example -DNAME=VALUE), got: $2" >&2; exit 2 ;;
                    esac
                    case "$2" in
                        *[[:space:]]*) echo "$me: --cmake-arg: no spaces inside an argument: $2" >&2; exit 2 ;;
                    esac
                    cmake_args+=("$2") ;;
            esac
            shift 2 ;;
        --bench) with_bench=1; shift ;;
        --release) release=1; shift ;;
        --skin-only) skin_only=1; shift ;;
        --no-validate) validate=0; shift ;;
        -h|--help) usage; exit 0 ;;
        *) echo "$me: unknown option: $1 (see --help)" >&2; exit 2 ;;
    esac
done

if [[ -n "$skin_archive" && ( -n "$skins_dir" || -n "$list_container" ) ]]; then
    echo "$me: --skin-archive cannot be combined with --skins or --list-container" >&2
    exit 2
fi

if [[ -z "$skin_archive" && -z "$skins_dir" && -z "$list_container" ]]; then
    active_skin="$(cat "$repo_root/mpc-package/skins/active-skin.txt")"
    case "$active_skin" in
        Neon.zip|Neon-Light.zip|Studio.zip|Ebony.zip|Porcelain.zip) ;;
        *) echo "$me: invalid default skin selection: $active_skin" >&2; exit 2 ;;
    esac
    skin_archive="$repo_root/mpc-package/skins/$active_skin"
fi
if [[ -n "$skin_archive" && ! -f "$skin_archive" ]]; then
    echo "$me: skin archive does not exist: $skin_archive" >&2
    exit 2
fi

native_skin=OFF
if [[ -z "$skins_dir" ]]; then
    native_skin=ON
fi

# always explicit: the build tree is reused, so a value left in its CMake cache by an earlier --release run would otherwise stay (a "developer" package without the log)
if [[ "$release" == 1 ]]; then
    cmake_args+=("-DSYNTHYBOY_MPC_DEV_LOG=OFF")
else
    cmake_args+=("-DSYNTHYBOY_MPC_DEV_LOG=ON")
fi

case "$arch" in
    arm32) archs=(arm32) ;;
    arm64) archs=(arm64) ;;
    all) archs=(arm32 arm64) ;;
    *) echo "$me: --arch must be arm32, arm64 or all (got: $arch)" >&2; exit 2 ;;
esac
case "$xpl_presets" in
    xl|k61|both|off) ;;
    *) echo "$me: --xpl-presets must be xl, k61, both or off (got: $xpl_presets)" >&2; exit 2 ;;
esac
if [[ -n "$skins_dir" && ! -d "$skins_dir" ]]; then echo "$me: --skins: not a directory: $skins_dir" >&2; exit 2; fi
# the list container of THIS package (panel | popup): the skin is generated from components/ into the package's own folder (never into the repository) and Content/sizes.json carries the same token
skin_source="${skins_dir:-$repo_root/skin}"
list_container_checks=()
if [[ -n "$list_container" ]]; then
    case "$list_container" in
        panel|popup) ;;
        *) echo "$me: --list-container must be panel or popup (got: $list_container)" >&2; exit 2 ;;
    esac
    [[ -z "$skins_dir" ]] || { echo "$me: --list-container generates the skin; it cannot be combined with --skins" >&2; exit 2; }
    skin_source="$scratch/skin-$list_container"
    rm -rf "$skin_source"
    mkdir -p "$scratch"
    cp -R "$repo_root/skin" "$skin_source"
    python3 "$repo_root/scripts/sync-skin-from-components.py" --skin-dir "$skin_source" --list-container "$list_container" > /dev/null || { echo "$me: the $list_container skin could not be generated" >&2; exit 1; }
    list_container_checks=(--list-container "$list_container")
fi
[[ "$jobs" =~ ^[0-9]+$ && "$jobs" -ge 1 ]] || { echo "$me: --jobs needs a positive number" >&2; exit 2; }

if [[ -z "${MPC_SDK:-}" ]]; then
    echo "$me: MPC_SDK environment variable is required" >&2
    exit 2
fi

# the machine's heavy slots (scripts/slot-lib.sh): the native build and every Docker build take one slot each, so at most 2 run at once however many gates run side by side
# shellcheck source=scripts/slot-lib.sh
. "$repo_root/scripts/slot-lib.sh"
sb_slot_init "$repo_root"

# ---- gates that run side by side ---------------------------------------------------------------------------------------------------------------------
# A gate is a background job with its own log (gate_dir/<name>.log, exit code in <name>.rc). gate_wait prints the log of each finished gate; the first failing gate stops the
# others, shows its log and aborts the build before any package is produced or replaced.
gate_dir="$(mktemp -d)"
gate_pids=()
container_names=()   # the Docker build containers of this run (docker_build names them): killing the process tree of a gate stops only the docker client, never the container
gate_start() { # name command...
    local name="$1"; shift
    ( set +e; "$@" > "$gate_dir/$name.log" 2>&1; echo $? > "$gate_dir/$name.rc" ) &   # set +e: the exit code of the gate must always reach the .rc file
    gate_pids+=("$!")
}
gate_kill_tree() { local c; for c in $(pgrep -P "$1" 2>/dev/null); do gate_kill_tree "$c"; done; kill "$1" 2>/dev/null || true; }
# Stops every gate: the containers first (docker kill: the container's PID 1 is a bash that ignores the TERM the docker client would forward, so it would run on, hold a build slot and
# could still write into --out), then the process trees of the gates, then waits until no container of this run is left (at most 30 s).
gate_stop_all() {
    local p n i
    for n in ${container_names[@]+"${container_names[@]}"}; do "$docker_cmd" kill "$n" >/dev/null 2>&1 || true; done
    for p in ${gate_pids[@]+"${gate_pids[@]}"}; do gate_kill_tree "$p"; done
    for n in ${container_names[@]+"${container_names[@]}"}; do
        for i in $(seq 1 60); do
            [[ -n "$("$docker_cmd" ps -q --filter "name=^${n}$" 2>/dev/null)" ]] || break
            sleep 0.5
        done
    done
}
trap 'gate_stop_all; rm -rf "$gate_dir"' EXIT
trap 'exit 1' HUP INT TERM
gate_wait() { # names...
    local pending=("$@") rest n rc
    while (( ${#pending[@]} )); do
        rest=()
        for n in "${pending[@]}"; do
            if [[ -f "$gate_dir/$n.rc" ]]; then
                rc="$(<"$gate_dir/$n.rc")"
                cat "$gate_dir/$n.log"
                if [[ "$rc" != 0 ]]; then
                    gate_stop_all
                    echo "$me: gate '$n' failed (exit $rc); output above; aborting before any package is produced" >&2
                    exit 1
                fi
            else
                rest+=("$n")
            fi
        done
        pending=(${rest[@]+"${rest[@]}"})
        if (( ${#pending[@]} )); then sleep 1; fi
    done
}

# ---- 0. the .xpl set of the Sounds browser: generated from script/src/presets, before anything is built or replaced ----------------
# A failure here aborts the build: a package is never shipped without its .xpl set (--xpl-presets off leaves the set out on purpose). It runs as a gate next to the Docker builds
# (its inputs are the sources and its own native tree, nothing the cross builds write).
xpl_set=""
xpl_work=""
preset_source="$repo_root/script/src/presets"
step_xpl() {
    local native_dir sb_count
    if [[ -z "$chunks_dir" ]]; then
        # one native tree per --arch value (arm32, arm64, all): a Key 61 build and an XL build in one checkout (build-k61.sh next to build-xl.sh) never share a tree
        native_dir="$repo_root/build-native-$arch"
        find_native() {
            if [[ -z "$dump_tool" ]]; then
                for candidate in "$native_dir/shell-mpc/dump_mpc_chunks" "$native_dir/dump_mpc_chunks"; do
                    if [[ -x "$candidate" ]]; then dump_tool="$candidate"; break; fi
                done
            fi
            if [[ -z "$dump_plugin" ]]; then
                for candidate in "$native_dir/shell-mpc/synthyboy_mpc.dylib" "$native_dir/shell-mpc/synthyboy_mpc.so"; do
                    if [[ -f "$candidate" ]]; then dump_plugin="$candidate"; break; fi
                done
            fi
        }
        if [[ -z "$dump_tool" || -z "$dump_plugin" ]]; then
            # always (re)build: an existing native tree may be older than the sources, and stale chunks would ship (the incremental build is quick when nothing changed)
            echo "$me: building the native dump tool and plugin in $native_dir"
            (cd "$repo_root" \
                && cmake -S . -B "$native_dir" -G Ninja -DCMAKE_BUILD_TYPE=Release -DSYNTHYBOY_BUILD_MPC_SHELL=ON -DMPC_SDK_DIR="$MPC_SDK" >/dev/null \
                && sb_slot cmake --build "$native_dir" --target synthyboy_mpc dump_mpc_chunks -j"$jobs") \
                || { echo "$me: the native build of the dump tool failed; no .xpl set, aborting" >&2; exit 1; }
        fi
        find_native
        [[ -n "$dump_tool" && -x "$dump_tool" && -n "$dump_plugin" && -f "$dump_plugin" ]] \
            || { echo "$me: dump_mpc_chunks / synthyboy_mpc not found after the native build, aborting" >&2; exit 1; }
        chunks_dir="$xpl_work/chunks"
        "$dump_tool" "$dump_plugin" "$preset_source" "$chunks_dir" >/dev/null \
            || { echo "$me: dump_mpc_chunks failed, aborting" >&2; exit 1; }
    fi
    python3 "$repo_root/scripts/gen-xpl-presets.py" --presets "$preset_source" --chunks "$chunks_dir" --device xl --out "$xpl_set" \
        || { echo "$me: .xpl generation failed, aborting" >&2; exit 1; }
    sb_count="$(find "$preset_source" -name '*.sbpreset' | wc -l | tr -d ' ')"
    python3 "$repo_root/scripts/check-xpl-set.py" "$xpl_set" --expect-count "$sb_count" \
        || { echo "$me: the generated .xpl set failed check-xpl-set.py (expected $sb_count files), aborting" >&2; exit 1; }
}
if [[ "$skin_only" != 1 && "$xpl_presets" != "off" ]]; then
    xpl_work="$(mktemp -d)"
    xpl_set="$xpl_work/Presets"
    trap 'gate_stop_all; rm -rf "$xpl_work" "$gate_dir"' EXIT   # replaced by cleanup_stage below, which stops the gates and removes both too
fi

if [[ "$skin_only" != 1 ]]; then
    if ! command -v "$docker_cmd" >/dev/null 2>&1 || ! "$docker_cmd" info >/dev/null 2>&1; then
        echo "$me: Docker is not installed or its daemon is not running." >&2
        cat >&2 <<'EOF'
Docker is not usable. On a Debian 12 x86_64 or aarch64 Linux host run (from the repository root; use "arm-linux-gnueabihf" + armv7-linux-gnueabihf.cmake for
--arch arm32 and "aarch64-linux-gnu" + aarch64-linux-gnu.cmake for --arch arm64):

  sudo apt-get update && sudo apt-get install -y --no-install-recommends cmake ninja-build git ca-certificates file \
      binutils-aarch64-linux-gnu g++-aarch64-linux-gnu gcc-aarch64-linux-gnu binutils-arm-linux-gnueabihf g++-arm-linux-gnueabihf gcc-arm-linux-gnueabihf
  cmake -S . -B build-mpc/tree/arm64 -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/aarch64-linux-gnu.cmake \
      -DSYNTHYBOY_BUILD_TESTS=OFF -DSYNTHYBOY_BUILD_MPC_SHELL=ON \
      -DMPC_SDK_DIR=$PWD/mpc-plugin-builder-sdk
  cmake --build build-mpc/tree/arm64 --target synthyboy_mpc --parallel 2
  # the result: build-mpc/tree/arm64/shell-mpc/synthyboy_mpc.so (strip it with aarch64-linux-gnu-strip --strip-unneeded)

The glibc / libstdc++ of the build host are what the module needs on the device: build on Debian 12 (glibc 2.36), not on a newer distribution (the MPC
OS 3 firmware has glibc 2.39).
EOF
        exit 3
    fi
fi

mkdir -p "$out_dir"
out_dir="$(cd "$out_dir" && pwd)"
if [[ "$skin_only" != 1 ]]; then
    for a in "${archs[@]}"; do
        mkdir -p "$build_dir/$a" "$build_dir/$a-bench"
    done
    build_dir="$(cd "$build_dir" && pwd)"
    if [[ -z "${SB_TREE_LOCKED:-}" ]]; then   # two runs must not write the same tree: the script runs again under one lock per architecture tree (scripts/tree-lock.py; exit 75 when a tree is taken)
        lock_files=()
        for a in "${archs[@]}"; do lock_files+=("$build_dir/$a.lock"); done
        SB_TREE_LOCKED=1 exec python3 "$repo_root/scripts/tree-lock.py" "${lock_files[@]}" -- bash "$repo_root/scripts/build-mpc.sh" ${orig_args[@]+"${orig_args[@]}"}
    fi
fi

if [[ -n "$skin_archive" ]]; then
    # Skin Studio and release use the same archive identity and extraction gate.
    echo "$me: selected skin archive $skin_archive"
    python3 "$repo_root/util/skine_editor/skin_package.py" stage "$skin_archive" "$gate_dir/skin-archive" || exit 1
    skin_source="$gate_dir/skin-archive/Plugin Skins"
fi

echo "$me: image $image, architectures: ${archs[*]}"
echo "$me: source $repo_root (read-only), build trees $build_dir/<arch>, jobs $jobs"

# ---- 1. the modules (and the benchmarks), one container per architecture ----------------------------------------------------------------------------
# Runs as root inside the container (apt needs it); the results are handed back to the host user at the end of mpc-container-build.sh.
# The gates start together: the skin schema check of the skin source (a strict part of the final validation of step 2, here only to fail before the long builds), the .xpl set (step 0)
# and one Docker build per architecture (each through a heavy slot; separate build trees and logs). Nothing is assembled until every one of them has passed.
docker_build() { # arch
    echo "$me: === building $1 ==="
    sb_slot "$docker_cmd" run --rm --name "$(container_name "$1")" \
        -v "$repo_root":/src:ro -v "$build_dir/$1":/build -v "$build_dir/$1-bench":/build-bench -v "$out_dir":/out -v "$MPC_SDK":/mpc-sdk:ro \
        -e ARCH="$1" -e JOBS="$jobs" -e NATIVE_SKIN="$native_skin" -e CMAKE_EXTRA_ARGS="${cmake_args[*]:-}" -e WITH_BENCH="$with_bench" -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)" -e MPC_SDK_DIR=/mpc-sdk \
        "$image" bash /src/scripts/mpc-container-build.sh
}
container_name() { echo "synthyboy-mpc-build-$$-$1"; }
if [[ "$skin_only" != 1 ]]; then
    python3 "$repo_root/script/gen-preset-pack.py" --check
    started=()
    for a in "${archs[@]}"; do container_names+=("$(container_name "$a")"); done
    gate_start skin_schema python3 "$repo_root/scripts/validate_synthyboy_skin.py" --schema-only ${list_container_checks[@]+"${list_container_checks[@]}"} "$skin_source"; started+=(skin_schema)
    if [[ "$xpl_presets" != "off" ]]; then gate_start xpl step_xpl; started+=(xpl); fi
    for a in "${archs[@]}"; do gate_start "build_$a" docker_build "$a"; started+=("build_$a"); done
    gate_wait "${started[@]}"
fi

# ---- 2. the plugin folder (shared by both architectures) --------------------------------------------------------------------------------------------
plugin_folder="$out_dir/$PLUGIN_NAME"
# The SDK first writes a stock editor. Keep its intermediate tree out of
# the published package even when generation or final validation fails.
package_stage="$(mktemp -d "$out_dir/.synthyboy-build.XXXXXX")"
published_folder="$plugin_folder"
plugin_folder="$package_stage/$PLUGIN_NAME"
cleanup_stage() {
    if [[ -d "$package_stage/previous" && ! -e "$published_folder" ]]; then
        mv "$package_stage/previous" "$published_folder" || return 1
    fi
    rm -rf "$package_stage"
    if [[ -n "$xpl_work" ]]; then rm -rf "$xpl_work"; fi
    gate_stop_all
    rm -rf "$gate_dir"
}
trap cleanup_stage EXIT
trap 'exit 1' HUP INT TERM
if [[ -d "$published_folder" ]]; then
    cp -Rp "$published_folder" "$plugin_folder"
fi
mkdir -p "$plugin_folder"
if [[ "$skin_only" != 1 ]]; then
    rm -rf "$plugin_folder/VST"
    mkdir -p "$plugin_folder/VST"
    for a in "${archs[@]}"; do
        cp "$build_dir/$a/${module%.so}.stripped.so" "$plugin_folder/VST/$binary_base-$a.so"
    done

    # The GPU helper of the overlay (always built on ARM; scripts/mpc-container-build.sh): VST/synthyboy-overlay-gpu-<arch>, next to the plugin binary
    # (the plugin looks for it there).
    for a in "${archs[@]}"; do
        helper="$build_dir/$a/$helper_path.stripped"
        if [[ -f "$helper" ]]; then
            cp "$helper" "$plugin_folder/VST/$(basename "$helper_path")-$a"
            chmod 755 "$plugin_folder/VST/$(basename "$helper_path")-$a"
        fi
    done
fi

if [[ "$skin_only" != 1 ]]; then
    # Create Content/ folder (empty if nothing to put there)
    mkdir -p "$plugin_folder/Content"

    # Copy the generated factory preset pack
    rm -rf "$plugin_folder/Content/presets"
    cp -R "$repo_root/content/presets" "$plugin_folder/Content/presets"

    # Copy theme token tables (read by the plugin at startup; single source of truth)
    # shellcheck source=scripts/stage-theme-content.sh
    . "$repo_root/scripts/stage-theme-content.sh"
    stage_mpc_theme_content "$repo_root" "$plugin_folder" "$list_container"
fi

# The .xpl presets of the Akai host's Sounds browser (<out>/Safian - VST - SynthyBoy/Presets/): the set generated in step 0 from script/src/presets (written with the XL's plugin
# path; the Key 61 loads it as it is). --xpl-presets off leaves it out.
if [[ "$skin_only" != 1 && "$xpl_presets" != "off" ]]; then
    rm -rf "$plugin_folder/Presets"
    cp -R "$xpl_set" "$plugin_folder/Presets"
fi

if [[ "$skin_only" != 1 ]]; then
    # Copy the factory content packs (wavetables, samples, instruments, impulse responses: scripts/gen-content-pack.py writes them, they are committed) to Content/packs/<pack id>/:
    # that is where the plugin's content store looks for the files a preset names (pack id + file, shell-mpc/synthyboy_mpc.cpp addPackRoot). A pack folder is named by its id.
    rm -rf "$plugin_folder/Content/packs"
    for pack_dir in factory-wavetables factory-samples; do
        pack_id="$(sed -n 's/^  "id": "\(.*\)",$/\1/p' "$repo_root/content/$pack_dir/contentpack.json")"
        mkdir -p "$plugin_folder/Content/packs"
        cp -R "$repo_root/content/$pack_dir" "$plugin_folder/Content/packs/$pack_id"
    done
fi

if [[ -n "$skin_archive" ]]; then
    mkdir -p "$plugin_folder/Content"
    cp "$gate_dir/skin-archive/colors.json" "$plugin_folder/Content/colors.json"
    if [[ "$skin_only" == 1 ]]; then
        cp "$repo_root/components/sizes.json" "$plugin_folder/Content/sizes.json"
    fi
fi

# Plugin Skins/: the committed skin (skin/ in the repository, hand-maintained, never generated) or the directory given with --skins
rm -rf "$plugin_folder/Plugin Skins"
cp -R "$skin_source" "$plugin_folder/Plugin Skins"

# plugin.json and version.xml: the committed files (mpc-package/) are copied; plugin.json gets its version and build from version.xml and keeps file32 / file64 only for the binaries that exist
# (a --skin-only folder without any binary keeps both). Nothing is generated.
pkg_src="$repo_root/mpc-package"
python3 -I - "$pkg_src/plugin.json" "$plugin_folder" "$skin_only" <<'PYTHON'
import json
import re
import sys
from pathlib import Path

source, folder, skin_only = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3] == "1"
manifest = json.loads(source.read_text(encoding="utf-8"))
# the product version has one source, <version>major.minor.patch.build</version> of version.xml; plugin.json gets "version" and "build" from it
m = re.search(r"<version>\s*(\d+\.\d+\.\d+)\.(\d+)\s*</version>", (source.parent / "version.xml").read_text(encoding="utf-8"))
if not m:
    sys.exit("build-mpc.sh: no <version>major.minor.patch.build</version> in %s" % (source.parent / "version.xml"))
manifest = {k: v for key, value in manifest.items() for k, v in (
    [("version", m.group(1)), ("build", int(m.group(2))), (key, value)] if key == "description" else [(key, value)])}
missing = [k for k in ("file32", "file64") if k in manifest and not (folder / manifest[k]).is_file()]
present = [k for k in ("file32", "file64") if k in manifest and k not in missing]
if not present and not skin_only:
    sys.exit("build-mpc.sh: none of the binaries named in %s is in %s" % (source, folder))
if present:
    for k in missing:
        del manifest[k]
(folder / "plugin.json").write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
(folder / "version.xml").write_bytes((source.parent / "version.xml").read_bytes())
PYTHON
skin_checks=()
if [[ "$native_skin" == ON ]]; then
    skin_checks+=(--check-display-bindings)
fi
if [[ "$skin_only" == 1 ]]; then
    skin_checks+=(--skin-only)
fi
# the skin validation and the SDK validator (step 3) only read the finished folder: they run side by side
gate_start skin_final python3 "$repo_root/scripts/validate_synthyboy_skin.py" ${skin_checks[@]+"${skin_checks[@]}"} ${list_container_checks[@]+"${list_container_checks[@]}"} "$plugin_folder"

# ---- 3. the SDK's own validator on the finished folder ----------------------------------------------------------------------------------------------
# Its schema lists both file32 and file64 as required, while the SDK documentation says a 32-bit MPC uses only file32 and a 64-bit one
# only file64. With both binaries built there is nothing to accept. A single-architecture build accepts exactly the one finding about the key of the
# architecture that was not built; any other error fails the build.
# Second accepted finding: the number of tabs of the skin's TUI.json is the number accepted (if > 32, any other count is an error). The Key 61
# (MPC 3.10.1.12) loads such a skin (docs/MPC.md).
if [[ "$validate" == 1 ]]; then
    echo "$me: running SDK validator on $plugin_folder"
    report="$(python3 "$MPC_SDK/tools/validate.py" "$plugin_folder" 2>&1 || true)"
    expected_missing=""
    [[ "$arch" == arm32 ]] && expected_missing="file64"
    [[ "$arch" == arm64 ]] && expected_missing="file32"
    # the number of tabs the skin has: exactly this finding is accepted if > 32
    layout_tabs="$(python3 -c 'import json,sys; print(len(json.load(open(sys.argv[1]))["pageData"]["tabs"]))' "$plugin_folder/Plugin Skins/TUI.json" 2>/dev/null || echo 15)"
    filtered_report="$(echo "$report" | grep -v "^ERROR  TUI.json: ${layout_tabs} tabs; at most 32 are supported\$" || true)"
    if [[ "$skin_only" == 1 ]]; then
        # no binary is built: the validator's findings about the missing binaries (the keys, or the files plugin.json names) are expected
        filtered_report="$(echo "$filtered_report" | grep -v "plugin.json is missing required keys: " | grep -Ev '^ERROR  plugin.json "file(32|64)" = .* does not exist in the plugin folder$' || true)"
    elif [[ -n "$expected_missing" ]]; then
        filtered_report="$(echo "$filtered_report" | grep -v "plugin.json is missing required keys: $expected_missing\$" || true)"
    fi
    # Keep accepted findings visible alongside the SDK totals.
    echo "$report"
    other="$(echo "$filtered_report" | grep '^ERROR' || true)"
    if [[ -n "$other" ]] || ! echo "$report" | grep -q '^OK'; then echo "$me: SDK validator failed" >&2; exit 1; fi
    if [[ "$skin_only" == 1 ]] && echo "$report" | grep -q '^ERROR'; then
        echo "$me: note: validator reported missing binaries, expected for --skin-only"
    elif [[ -n "$expected_missing" ]] && echo "$report" | grep -q '^ERROR'; then
        echo "$me: note: the validator's $expected_missing finding is expected (--arch $arch builds one binary only)"
    fi
fi

gate_wait skin_final

# Serialize the directory replacement when builds share one output root.
python3 - "$plugin_folder" "$published_folder" "$package_stage/previous" <<'PYTHON'
import fcntl
import os
from pathlib import Path
import sys

staged, published, previous = map(Path, sys.argv[1:])
directory = os.open(published.parent, os.O_RDONLY)
try:
    fcntl.flock(directory, fcntl.LOCK_EX)
    if published.exists():
        published.rename(previous)
    try:
        staged.rename(published)
    except BaseException:
        if previous.exists():
            previous.rename(published)
        raise
finally:
    os.close(directory)
PYTHON
plugin_folder="$published_folder"
echo "$me: done $plugin_folder"
if [[ "$with_bench" == 1 ]]; then for a in "${archs[@]}"; do echo "$me: benchmarks: $out_dir/bench-$a/"; done; fi
