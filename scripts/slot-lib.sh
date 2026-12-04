# SynthyBoy - the machine's heavy-job slots for the scripts that start several heavy builds at once (shell-mpc/accept.sh, scripts/build-mpc.sh).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Sourced (POSIX sh and bash), never run. The Safian rule: at most 2 heavy jobs on the machine at once, each with -j4, every heavy command through
# /Users/szabi/Documents/Projects/Safian/.hw-local/tools/buildslot.sh. A script that runs its heavy steps concurrently takes one slot PER step:
#
#   . scripts/slot-lib.sh; sb_slot_init "$repo_root"
#   sb_slot cmake --build tree -j4 --target synthyboy_mpc
#
# - no buildslot.sh next to the checkout (a clone without the Safian workspace) or SB_NO_SLOT=1: the command runs directly;
# - SB_BUILDSLOT=<path> names another buildslot.sh;
# - the script itself already runs under buildslot.sh (the caller wrapped it): that slot is the script's own, nothing nests (two wrapped runs would hold both slots and
#   wait for each other for ever). Do not wrap these scripts in buildslot.sh when you want their steps to run side by side: they take the slots themselves.

SB_SLOT_CMD=""

sb_slot_init() {
    SB_SLOT_CMD=""
    [ -z "${SB_NO_SLOT:-}" ] || return 0
    _sb_bs="${SB_BUILDSLOT:-}"
    if [ -z "$_sb_bs" ]; then
        _sb_common="$(git -C "$1" rev-parse --path-format=absolute --git-common-dir 2>/dev/null)" || _sb_common=""
        [ -z "$_sb_common" ] || _sb_bs="$(cd "$_sb_common/../.." 2>/dev/null && pwd)/.hw-local/tools/buildslot.sh"
    fi
    [ -f "$_sb_bs" ] || return 0
    _sb_p=$$
    _sb_n=0
    while [ "$_sb_n" -lt 12 ] && [ -n "$_sb_p" ] && [ "$_sb_p" -gt 1 ]; do
        case "$(ps -o command= -p "$_sb_p" 2>/dev/null || true)" in
            *buildslot.sh*) return 0 ;;
        esac
        _sb_p="$( (ps -o ppid= -p "$_sb_p" 2>/dev/null || true) | tr -d ' ')"
        _sb_n=$((_sb_n + 1))
    done
    SB_SLOT_CMD="bash $_sb_bs"
}

sb_slot() {
    if [ -n "$SB_SLOT_CMD" ]; then
        $SB_SLOT_CMD "$@"
    else
        "$@"
    fi
}
