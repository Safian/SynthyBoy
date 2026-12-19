#!/bin/bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# The checks of a merged tree, run ONCE after an integration round (workers do not run them): native configure + build, the quick test
# set, and on request the thread sanitizer run, the parameter audit and the Key 61 package.
# usage: scripts/check-merged.sh [--tsan] [--audit] [--full] [--k61 | --k61-no-install] [--jobs N] [--log FILE] [--screen-base REF]
#   --tsan            also scripts/test-sanitizers.sh tsan
#   --audit           also the slow parameter audit ctest (synthyboy_param_audit_scan, about 10 minutes)
#   --full            the run before a push: full CTest and shell-mpc/accept.py (needs Open MPC tools and MPC_SDK)
#   --k61             also scripts/build-k61.sh (arm32 build, archive, install on the Key 61); --k61-no-install: build and archive only
#   --screen-base REF  compare the current UI against the commit before the work
#   --jobs N          build jobs (default 4); --log FILE: where the full output goes (default: a temporary file, its path is printed)
# Heavy steps take a build slot of the machine when it has one (scripts/slot-lib.sh; SB_BUILDSLOT names another buildslot.sh, SB_NO_SLOT=1 none).
# Stale screen photos are only reported.
# Prints one line per step (ok / FAILED with the failing lines); exit 1 when a step failed. Later steps still run after a failed one, except that with --full a failed Open MPC tool check ends the run at once.
set -u
REPO=$(cd "$(dirname "$0")/.." && pwd); cd "$REPO" || exit 2
tsan=0; audit=0; full=0; k61=; jobs=4; log=; screen_args=()
while [ $# -gt 0 ]; do
  case $1 in
    -h|--help) sed -n '5,14p' "$0"; exit 0 ;;
    --tsan) tsan=1; shift ;;
    --audit) audit=1; shift ;;
    --full) full=1; shift ;;
    --k61) k61=install; shift ;;
    --k61-no-install) k61=archive; shift ;;
    --jobs) jobs=$2; shift 2 ;;
    --log) log=$2; shift 2 ;;
    --screen-base) [ "$#" -ge 2 ] && [ -n "$2" ] || { echo "check-merged: --screen-base requires a revision" >&2; exit 2; }; screen_args=(--base "$2"); shift 2 ;;
    *) echo "check-merged: unknown argument $1 (see --help)" >&2; exit 2 ;;
  esac
done
[ -n "$log" ] || log=$(mktemp -t check-merged)
: > "$log"
. "$REPO/scripts/slot-lib.sh"
sb_slot_init "$REPO"
SLOT=(sb_slot)
bad=0
step() { # name, command...
  local name=$1; shift
  echo "== $name" >> "$log"
  if "$@" >> "$log" 2>&1; then echo "check-merged: $name ok"; else bad=1; echo "check-merged: $name FAILED"; fi
}
if [ "$full" = 1 ]; then
  step "Open MPC release tools" python3 scripts/tests/test_open_mpc_release.py --check-tools
  if [ "$bad" != 0 ]; then
    cat "$log"
    exit 1
  fi
fi
# Stale screen photos are reported, never a gate: a photo is renewed when its screen is next shown or in an idle update round (update-images skill).
if python3 scripts/screen_freshness.py ${screen_args[@]+"${screen_args[@]}"} >> "$log" 2>&1; then echo "check-merged: screen photos current"; else echo "check-merged: screen photos stale (not a gate; see the update-images skill)"; fi
step configure cmake --preset dev
step build ${SLOT[@]+"${SLOT[@]}"} cmake --build --preset dev -j"$jobs"
if [ $full = 1 ]; then
  step "ctest full" ${SLOT[@]+"${SLOT[@]}"} env SYNTHYBOY_REQUIRE_OPEN_MPC_TOOLS=1 ctest --preset full
  step "shell accept" ${SLOT[@]+"${SLOT[@]}"} python3 shell-mpc/accept.py
else
  step "ctest quick" ${SLOT[@]+"${SLOT[@]}"} ctest --preset quick
fi
grep -E "tests passed|\*\*\*Failed|\(Failed\)|Timeout" "$log" | sed 's/^/  /'
[ $tsan = 1 ] && { step tsan ${SLOT[@]+"${SLOT[@]}"} scripts/test-sanitizers.sh tsan; grep -E "WARNING: ThreadSanitizer|data race" "$log" | sort | uniq -c | head -5 | sed 's/^/  /'; }
[ $audit = 1 ] && step "param audit" ${SLOT[@]+"${SLOT[@]}"} ctest --preset full -R synthyboy_param_audit_scan
case $k61 in
  install) step "key 61 package" ${SLOT[@]+"${SLOT[@]}"} scripts/build-k61.sh --jobs "$jobs" ;;
  archive) step "key 61 package" ${SLOT[@]+"${SLOT[@]}"} scripts/build-k61.sh --jobs "$jobs" --no-install ;;
esac
[ -n "$k61" ] && grep -E "^build-k61.sh:|error:" "$log" | tail -3 | sed 's/^/  /'
echo "check-merged: log $log"
exit $bad
