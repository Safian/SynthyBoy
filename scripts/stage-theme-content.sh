# Shared shell helpers for staging Content/{colors,sizes}.json where pluginFolderFor / contentDirFor look for them.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# POSIX sh compatible (sourced by both #!/bin/sh and #!/usr/bin/env bash scripts under set -u).

stage_mpc_theme_content() {
    _stc_root=$1
    _stc_pkg=$2
    mkdir -p "$_stc_pkg/Content"
    cp "$_stc_root/components/colors.json" "$_stc_pkg/Content/colors.json"
    if [ -n "${3:-}" ]; then   # the list container of this package (panel | popup): the token of sizes.json set for the package only
        sed "s/\"list.container\": *\"[a-z]*\"/\"list.container\": \"$3\"/" "$_stc_root/components/sizes.json" > "$_stc_pkg/Content/sizes.json"
    else
        cp "$_stc_root/components/sizes.json" "$_stc_pkg/Content/sizes.json"
    fi
}

stage_mpc_plugin_package() {
    _smp_root=$1
    _smp_pkg=$2
    _smp_lib=$3
    rm -rf "$_smp_pkg"
    mkdir -p "$_smp_pkg/VST" "$_smp_pkg/Content"
    cp "$_smp_lib" "$_smp_pkg/VST/"
    printf '{}\n' > "$_smp_pkg/plugin.json"
    stage_mpc_theme_content "$_smp_root" "$_smp_pkg"
}

find_mpc_theme_package() {
    _fmp_lib=$1
    _fmp_dir=$(CDPATH= cd -- "$(dirname "$_fmp_lib")" 2>/dev/null && pwd) || return 1
    while [ -n "$_fmp_dir" ]; do
        if [ -f "$_fmp_dir/plugin.json" ] && [ -f "$_fmp_dir/Content/colors.json" ] && [ -f "$_fmp_dir/Content/sizes.json" ]; then
            printf '%s\n' "$_fmp_dir"
            return 0
        fi
        [ "$_fmp_dir" = "/" ] && break
        _fmp_dir=$(dirname "$_fmp_dir")
    done
    return 1
}
