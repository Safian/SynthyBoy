#!/usr/bin/env bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: tools/host-param-map/dump-device-package.sh PLUGIN_FOLDER OUT.tsv
# Runs dump_host_params on a built aarch64 device package in a Linux container and writes its listing for `host_param_map.py doc --dump OUT.tsv`.
# Environment: MPC_SDK (path to the MPC plugin SDK), DUMP_IMAGE (an arm64 image with g++; default debian:bookworm, g++ is then installed in the container).
set -euo pipefail
[ $# -eq 2 ] && [ -n "${MPC_SDK:-}" ] || { sed -n '4,6p' "$0"; exit 2; }
root="$(cd "$(dirname "$0")/../.." && pwd)"
lib="$(cd "$1/VST" && ls ./*arm64.so | head -1)"
docker run --rm --platform linux/arm64 -v "$root:/src:ro" -v "$MPC_SDK/framework:/sdk:ro" -v "$(cd "$1" && pwd):/plugin:ro" "${DUMP_IMAGE:-debian:bookworm}" bash -c '
    set -e
    command -v g++ >/dev/null || { apt-get update && apt-get install -y g++; } >/dev/null 2>&1
    g++ -std=c++17 -w -I /sdk /src/tools/host-param-map/dump_host_params.cpp -o /tmp/dump -ldl
    /tmp/dump "/plugin/VST/$1"' _ "$(basename "$lib")" > "$2"
echo "dump-device-package: $(wc -l < "$2" | tr -d ' ') parameters"
