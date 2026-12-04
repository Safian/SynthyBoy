#!/bin/sh
# Acceptance for shell-mpc (native build + SDK host simulator). Needs MPC_SDK.
#
# The checks are the ones that were a single sequential script; they are now JOBS (shell functions below, every original line kept) that run side by side:
#   - the main tree and the five trees that depend only on the sources (tsan, asan core, live tsan, live asan, nolog) are configured and built concurrently, at most 2 at
#     once (the machine's heavy slots: scripts/slot-lib.sh, buildslot.sh, -j4 per build);
#   - every check group starts as soon as the tree it needs is built, at most 4 at once; the groups that load the dev-log plugin each write their own log file
#     (MPCKIT_LOG_FILE, shell-mpc/kit/log.h) so they never share /tmp/synthyboy-dev.log;
#   - the first failing job stops the others and its whole log is shown (the line `ACCEPT FAIL: <what>` names the check); all logs are kept in /tmp/synthyboy-<uid>/<checkout>/accept/logs/.
# `sh shell-mpc/accept.sh --list` prints the jobs and what each waits for, without building anything. Do not wrap this script in buildslot.sh: it takes the slots itself.
set -u
case "${1:-}" in -h|--help) sed -n '2,/^set -u/{/^set -u/!p;}' "$0"; exit 0 ;; esac
if [ "${1:-}" = "--list" ]; then MPC_SDK=${MPC_SDK:-none}; else : "${MPC_SDK:?MPC_SDK must point at mpc-plugin-builder-sdk}"; fi
cd "$(dirname "$0")/.." || exit 1
build_root="/tmp/synthyboy-$(id -u)/$(pwd -P | cksum | cut -d' ' -f1)/accept"
mkdir -p "$build_root" || exit 1
B=$build_root/build-mpc
LOGD=$build_root/logs
# the machine's heavy slots (scripts/slot-lib.sh)
. ./scripts/slot-lib.sh
sb_slot_init "$(pwd -P)"
# The build options of the shipped plugin (what the package has: pad pressure; the developer log is ON here, the release proof below builds it OFF).
# Every option is named so that a build directory that keeps the entries of earlier runs in its CMake cache cannot change the configuration.
BASE_OPTS="-DSYNTHYBOY_MPC_DEV_LOG=ON"
# variables the jobs share (set here, inherited by every job)
INC="-I core/include -I core/filters-extra/include -I core/shapes/include -I $MPC_SDK/framework"
LIVEINC="-I core/include -I core/filters-extra/include -I core/shapes/include -I shell-mpc -I $MPC_SDK/framework"
OVSRC=shell-mpc/overlay/tests
COREINC=$(for d in core/include core/*/include; do printf -- "-I %s " "$d"; done)
RT=shell-mpc/tests
HSR="sh shell-mpc/host-sim-run.sh $B/host_sim"   # accepts a state round-trip failure about display parameters only (LFO n Cursor: live values, not state)
T=${B}-tsan; A=${B}-asan; TL=${B}-live-tsan; AL=${B}-live-asan
. ./scripts/stage-theme-content.sh

# ThreadSanitizer runs: halt_on_error=0, exit code 66 on a report
run_tsan() {
    tsan_log=$1
    shift
    TSAN_OPTIONS="halt_on_error=0 exitcode=66" "$@" > "$tsan_log" 2>&1 || {
        tsan_rc=$?
        tail -40 "$tsan_log" >&2
        echo "ACCEPT FAIL: $1 exited $tsan_rc (see $tsan_log)" >&2
        exit 1
    }
}

# the theme-refusal check of programs_host (below): the plugin's dev log is the job's own file (MPCKIT_LOG_FILE), so what it logged is only what THIS job's runs logged
assert_theme_refusal() {
    _atr_label=$1; _atr_lib=$2; _atr_log=$3; _atr_pat=$4
    _atr_devlog=${MPCKIT_LOG_FILE:?every job that loads the plugin runs with its own MPCKIT_LOG_FILE}
    _atr_off=0
    [ -f "$_atr_devlog" ] && _atr_off=$(wc -c < "$_atr_devlog" | tr -d ' ')
    if $B/programs_host "$_atr_lib" none > "$_atr_log" 2>&1; then
        echo "ACCEPT FAIL: $_atr_label unexpectedly instantiated without Content/{colors,sizes}.json"
        exit 1
    fi
    grep -q "bad AEffect" "$_atr_log" || { cat "$_atr_log"; echo "ACCEPT FAIL: $_atr_label did not fail in VSTPluginMain"; exit 1; }
    if [ ! -f "$_atr_devlog" ] || ! tail -c +$((_atr_off + 1)) "$_atr_devlog" | grep -qE "startup theme load failed: .*$_atr_pat"; then
        echo "ACCEPT FAIL: $_atr_label did not log theme load failure ($_atr_pat) to $_atr_devlog"
        exit 1
    fi
}

# one build tree of the sanitizer / release variants (configure + build): the same commands as before, the build through a heavy slot with -j4
live_build() { # name, cmake options...
    n=$1; shift
    cmake -S . -B ${B}-live-$n -G Ninja $BASE_OPTS -DCMAKE_BUILD_TYPE=Release -DSYNTHYBOY_BUILD_TESTS=OFF -DSYNTHYBOY_BUILD_MPC_SHELL=ON -DMPC_SDK_DIR="$MPC_SDK" "$@" > ${B}-live-$n.configure.log 2>&1 && sb_slot cmake --build ${B}-live-$n -j4 --target synthyboy_mpc > ${B}-live-$n.build.log 2>&1 || { tail -30 ${B}-live-$n.build.log; echo "ACCEPT FAIL: build of the LFO display variant $n"; exit 1; }
}

job_main() { # the main tree: configure, build (plugin, dump tool, sound lab), warnings, library, host_sim; writes the facts the check jobs read
cmake -S . -B $B -G Ninja $BASE_OPTS -DCMAKE_BUILD_TYPE=Release -DSYNTHYBOY_BUILD_MPC_SHELL=ON -DMPC_SDK_DIR="$MPC_SDK" > $B.configure.log 2>&1 || { tail -40 $B.configure.log; echo "ACCEPT FAIL: cmake configure"; exit 1; }
sb_slot cmake --build $B -j4 --target synthyboy_mpc dump_mpc_chunks synthyboy_sound_lab > $B/build.log 2>&1 || { grep -E "error|Error|undefined|FAILED" -A6 $B/build.log | head -80; echo "ACCEPT FAIL: build"; exit 1; }
grep -n "synthyboy_mpc.cpp.*warning" $B/build.log | head -20 > $B/warn.log; [ -s $B/warn.log ] && { cat $B/warn.log; echo "ACCEPT FAIL: compiler warnings in shell-mpc"; exit 1; }
LIB=$(find $B -name '*synthyboy_mpc*.dylib' -o -name '*synthyboy_mpc*.so' | head -1)
[ -n "$LIB" ] || { echo "ACCEPT FAIL: built library not found under $B"; exit 1; }
[ -x $B/host_sim ] || c++ -std=c++17 -O2 -o $B/host_sim "$MPC_SDK/tools/host-sim/host_sim.cpp" || { echo "ACCEPT FAIL: host_sim build"; exit 1; }
ENGINE_N=$(python3 -c "import json;print(json.load(open('docs/params.json'))['count'])")
OVCORE=$(find $B/core -name '*.a' | tr '\n' ' ')
cat > "$B.env" <<ENV
LIB='$LIB'
ENGINE_N=$ENGINE_N
OVCORE='$OVCORE'
ENV
}

load_env() { # the facts of job_main
. "$B.env"
}

job_tree_tsan() { # ThreadSanitizer build of the plugin (stub_host, programs_host)
cmake -S . -B $T -G Ninja $BASE_OPTS -DCMAKE_BUILD_TYPE=RelWithDebInfo -DSYNTHYBOY_BUILD_TESTS=OFF -DSYNTHYBOY_BUILD_MPC_SHELL=ON -DMPC_SDK_DIR="$MPC_SDK" "-DCMAKE_CXX_FLAGS=-fsanitize=thread -g" "-DCMAKE_C_FLAGS=-fsanitize=thread -g" "-DCMAKE_MODULE_LINKER_FLAGS=-fsanitize=thread" > $T.configure.log 2>&1 && sb_slot cmake --build $T -j4 --target synthyboy_mpc > $T.build.log 2>&1 || { tail -30 $T.build.log; echo "ACCEPT FAIL: ThreadSanitizer build"; exit 1; }
}

job_tree_nolog() { # the release mode build (DEV_LOG=OFF) for the release proof
live_build nolog -DSYNTHYBOY_MPC_DEV_LOG=OFF
}

job_tree_asan() { # AddressSanitizer + UBSan build of the core (the overlay hosts)
cmake -S . -B "$A" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DSYNTHYBOY_BUILD_TESTS=OFF "-DCMAKE_CXX_FLAGS=-fsanitize=address,undefined" "-DCMAKE_C_FLAGS=-fsanitize=address,undefined" > "$A.configure.log" 2>&1 &&
    sb_slot cmake --build "$A" -j4 --target synthyboy_core > "$A.build.log" 2>&1 || { echo "ACCEPT FAIL: sanitized core build (see $A.configure.log and $A.build.log)"; exit 1; }
}

job_tree_tl() { # ThreadSanitizer build of the plugin with the LFO display (the live TSan checks)
cmake -S . -B $TL -G Ninja $BASE_OPTS -DCMAKE_BUILD_TYPE=RelWithDebInfo -DSYNTHYBOY_BUILD_TESTS=OFF -DSYNTHYBOY_BUILD_MPC_SHELL=ON -DMPC_SDK_DIR="$MPC_SDK" "-DCMAKE_CXX_FLAGS=-fsanitize=thread -g" "-DCMAKE_C_FLAGS=-fsanitize=thread -g" "-DCMAKE_MODULE_LINKER_FLAGS=-fsanitize=thread" > $TL.configure.log 2>&1 && sb_slot cmake --build $TL -j4 --target synthyboy_mpc > $TL.build.log 2>&1 || { tail -30 $TL.build.log; echo "ACCEPT FAIL: ThreadSanitizer build of the LFO display"; exit 1; }
}

job_tree_al() { # AddressSanitizer + UBSan build of the plugin (close stress, close hang)
cmake -S . -B $AL -G Ninja $BASE_OPTS -DCMAKE_BUILD_TYPE=RelWithDebInfo -DSYNTHYBOY_BUILD_TESTS=OFF -DSYNTHYBOY_BUILD_MPC_SHELL=ON -DMPC_SDK_DIR="$MPC_SDK" "-DCMAKE_CXX_FLAGS=-fsanitize=address,undefined -fno-omit-frame-pointer -g" "-DCMAKE_C_FLAGS=-fsanitize=address,undefined -fno-omit-frame-pointer -g" "-DCMAKE_MODULE_LINKER_FLAGS=-fsanitize=address,undefined" > $AL.configure.log 2>&1 && sb_slot cmake --build $AL -j4 --target synthyboy_mpc > $AL.build.log 2>&1 || { tail -30 $AL.build.log; echo "ACCEPT FAIL: AddressSanitizer build of the plugin"; exit 1; }
}

grp_hostsim() { # host_sim runs on the plugin, parameter table, exported symbols, source greps, paths and programs headers
load_env
$HSR "$LIB" $ENGINE_N $B/test.log test --seconds 3 --notes 48,52,55 --wav $B/test.wav; rc=$?
grep -E "^(FAIL|WARN)|Result|main pass" $B/test.log | head -40
[ $rc -eq 0 ] || { tail -25 $B/test.log; echo "ACCEPT FAIL: host_sim test exit $rc"; exit 1; }
grep -qE "produced silence|extremely quiet" $B/test.log && { echo "ACCEPT FAIL: silent output"; exit 1; }
$HSR "$LIB" $ENGINE_N $B/test32.log test --seconds 2 --block 32 --notes 60 || { grep -E "^(FAIL|WARN)|Result" $B/test32.log; echo "ACCEPT FAIL: host_sim test with --block 32"; exit 1; }
grep -qE "produced silence" $B/test32.log && { echo "ACCEPT FAIL: block 32 run"; exit 1; }
$B/host_sim "$LIB" dump > $B/dump.json 2> $B/dump.err || { tail -20 $B/dump.err; echo "ACCEPT FAIL: host_sim dump"; exit 1; }
# the names that do not fit the 31 characters of the host's buffer are shortened by the plugin (host_strings.h): the docs names go through the same function
c++ -std=c++17 -O1 -Wall -Wextra -Wpedantic -Werror -I shell-mpc -o $B/short_name_filter shell-mpc/tests/short_name_filter.cpp || { echo "ACCEPT FAIL: short_name_filter build"; exit 1; }
# the request that closes the host's list popup after a final row (host_popup_close.h)
c++ -std=c++17 -O1 -Wall -Wextra -Wpedantic -Werror -I shell-mpc -o $B/host_popup_close_host shell-mpc/tests/host_popup_close_host.cpp -lpthread || { echo "ACCEPT FAIL: host_popup_close_host build"; exit 1; }
$B/host_popup_close_host > $B/host-popup-close.log 2>&1 || { grep -E "^FAIL" $B/host-popup-close.log; echo "ACCEPT FAIL: host_popup_close_host"; exit 1; }
python3 - $B/dump.json docs/params.json $B/short_name_filter <<'PY' || { echo "ACCEPT FAIL: parameter table"; exit 1; }
import json, subprocess, sys
d = json.load(open(sys.argv[1])); p = json.load(open(sys.argv[2]))
a = [x["name"] for x in d["params"]]; b = [x["name"] for x in p["params"]]
b = subprocess.run([sys.argv[3]], input="\n".join(b) + "\n", capture_output=True, text=True, check=True).stdout.split("\n")[:-1]   # the names as the host gets them
ok = True
import re
hm = open("shell-mpc/host_param_map.h").read()   # the host map: legacy engine positions, the nine inert sub.* slots that stand for osc4.* parameters, the display block, the appended tail
legacy = int(re.search(r"kLegacyEngineHostCount = (\d+);", hm).group(1)); tail = int(re.search(r"kHostEngineTailBase == (\d+)", hm).group(1))
reused = {int(m.group(1)) for m in re.finditer(r"\{ (\d+), \"sub\.[a-z0-9_]+\",\s+\"osc4\.[a-z0-9_]+\" \}", hm)}
if p["count"] < legacy or len(a) != tail + (p["count"] - legacy - len(reused)): print(f"docs/params.json has {p['count']} parameters, host dump has {len(a)} (legacy {legacy}, tail {tail}, reused {len(reused)})"); ok = False
display = ["LFO %d Cursor" % n for n in (1, 2, 3, 4)] + ["Pad Pressure", "Pad Pressure Amount", "Overlay Instance"]   # the host indices after the legacy engine block (the Play, Q and native UI banks follow)
if len(a) <= tail or a[legacy:legacy + len(display)] != display: print(f"param count {len(a)}: the display parameters do not follow the {legacy} legacy engine positions: {a[legacy:legacy + len(display) + 3]}"); ok = False
for i in range(min(legacy, len(a))):   # the legacy positions carry the names of docs/params.json; a reused sub.* slot carries the name of its osc4.* parameter
    if i in reused:
        if not a[i].startswith("Osc 4"): print(f"param {i}: plugin '{a[i]}' is not the osc4.* parameter that stands for docs '{b[i]}'"); ok = False; break
    elif a[i] != b[i]: print(f"param {i}: plugin '{a[i]}' != docs '{b[i]}'"); ok = False; break
for k, v in (("name", "SynthyBoy"), ("vendor", "Safian"), ("uid", "SfSB"), ("isInstrument", True), ("numInputs", 0), ("numOutputs", 2)):
    if d.get(k) != v: print(f"{k}: {d.get(k)!r} != {v!r}"); ok = False
if "Init" not in d.get("programs", []): print("no program named Init:", d.get("programs")); ok = False
sys.exit(0 if ok else 1)
PY
EXP=$(nm -gU "$LIB" | awk '{print $NF}' | sort | tr '\n' ' ')
[ "$EXP" = "_VSTPluginMain " ] || { echo "exports: $EXP" | cut -c1-600; echo "ACCEPT FAIL: exported symbols must be only _VSTPluginMain"; exit 1; }
# the shell creates the own engine
grep -q "EngineKind::own" shell-mpc/synthyboy_mpc.cpp || { echo "ACCEPT FAIL: the source does not create the own engine"; exit 1; }
c++ -std=c++17 -O1 -Wall -Wextra -o $B/paths_test shell-mpc/tests/paths_test.cpp && $B/paths_test > $B/paths.log 2>&1 || { cat $B/paths.log 2>/dev/null | tail -12; echo "ACCEPT FAIL: paths_test (shell-mpc/plugin_paths.h)"; exit 1; }
for f in scripts/build-mpc.sh scripts/mpc-container-build.sh; do [ -f $f ] && bash -n $f || { echo "ACCEPT FAIL: $f missing or not valid bash"; exit 1; }; done
# factory presets as programs: the list header, then the library inside a plugin folder (Content/presets) and outside one
INC="-I core/include -I core/filters-extra/include -I core/shapes/include -I $MPC_SDK/framework"
c++ -std=c++17 -O1 -Wall -Wextra $INC -o $B/programs_test shell-mpc/tests/programs_test.cpp $B/core/libsynthyboy_core.a $B/core/shapes/libsynthyboy_shapes.a > $B/programs-build.log 2>&1 || { grep -E "error" -A4 $B/programs-build.log | head -30; echo "ACCEPT FAIL: programs_test build (shell-mpc/program_list.h)"; exit 1; }
$B/programs_test content/presets > $B/programs.log 2>&1 || { grep -E "^FAIL" $B/programs.log; echo "ACCEPT FAIL: programs_test"; exit 1; }
grep -q "synthyboy-overlay-status" "$LIB" || { echo "ACCEPT FAIL: the build has no overlay code"; exit 1; }
}

grp_package() { # the plugin inside a plugin folder: programs_host (theme refusals, no presets, a second package), host_sim of the packaged library, stub_host
load_env
PK="$B/pkg/Safian - VST - SynthyBoy"
stage_mpc_plugin_package . "$PK" "$LIB"
cp -R content/presets "$PK/Content/presets"
PLIB="$PK/VST/$(basename "$LIB")"
c++ -std=c++17 -O1 -Wall -Wextra $INC -o $B/programs_host shell-mpc/tests/programs_host.cpp $B/core/libsynthyboy_core.a $B/core/shapes/libsynthyboy_shapes.a || { echo "ACCEPT FAIL: programs_host build"; exit 1; }
BARE=$(mktemp -d); cp "$LIB" "$BARE/"   # outside any plugin folder: VSTPluginMain refuses to start without Content/{colors,sizes}.json
assert_theme_refusal "programs_host (library outside a plugin folder)" "$BARE/$(basename "$LIB")" "$B/programs-none.log" "colors\.json"
rm -rf "$BARE"
# a plugin folder without Content/, and one whose Content is a file: VSTPluginMain refuses to start and logs the theme load failure
NC="$B/pkg-nocontent/Safian - VST - SynthyBoy"; rm -rf $B/pkg-nocontent; mkdir -p "$NC/VST"; cp "$LIB" "$NC/VST/"; echo '{}' > "$NC/plugin.json"
assert_theme_refusal "programs_host (plugin folder without Content)" "$NC/VST/$(basename "$LIB")" "$B/programs-nocontent.log" "colors\.json"
echo x > "$NC/Content"
assert_theme_refusal "programs_host (plugin folder whose Content is a file)" "$NC/VST/$(basename "$LIB")" "$B/programs-badcontent.log" "colors\.json"
# a plugin folder with Content/{colors,sizes}.json and no Content/presets: loads and offers "Init" only
NP="$B/pkg-nopresets/Safian - VST - SynthyBoy"
stage_mpc_plugin_package . "$NP" "$LIB"
$B/programs_host "$NP/VST/$(basename "$LIB")" none > $B/programs-nopresets.log 2>&1 || { grep -E "^FAIL|^      " $B/programs-nopresets.log | head -12; echo "ACCEPT FAIL: programs_host (plugin folder with theme tokens only)"; exit 1; }
grep -q "catch (...)" shell-mpc/synthyboy_mpc.cpp || { echo "ACCEPT FAIL: no exception barrier in the shell"; exit 1; }
# a second package with fewer presets (a later version whose list differs): chunks of the first are loaded into it
P2="$B/pkg2/Safian - VST - SynthyBoy"
stage_mpc_plugin_package . "$P2" "$LIB"
cp -R content/presets "$P2/Content/presets"; rm -rf "$P2/Content/presets/Bass"
$B/programs_host "$PLIB" content/presets "$P2/VST/$(basename "$LIB")" "$P2/Content/presets" > $B/programs-pkg.log 2>&1 || { grep -E "^FAIL|^      " $B/programs-pkg.log | head -20; echo "ACCEPT FAIL: programs_host (library in a plugin folder with Content/presets)"; exit 1; }
$B/host_sim "$PLIB" dump > $B/dump-pkg.json 2> $B/dump-pkg.err || { tail -20 $B/dump-pkg.err; echo "ACCEPT FAIL: host_sim dump of the packaged library"; exit 1; }
python3 - $B/dump-pkg.json content/presets <<'PY' || { echo "ACCEPT FAIL: program list in the host_sim dump"; exit 1; }
import json, sys, pathlib
d = json.load(open(sys.argv[1])); pr = d.get("programs", [])
# the dump lists every factory preset of content/presets plus the built-in Init program: the count follows the folder, not a constant (it was 161 once and went stale)
expected = len(list(pathlib.Path(sys.argv[2]).rglob("*.sbpreset"))) + 1
ok = len(pr) == expected and pr[0] == "Init" and "808 Boom" in pr
if not ok: print("programs in the dump:", len(pr), "expected", expected, pr[:5])
sys.exit(0 if ok else 1)
PY
$HSR "$PLIB" $ENGINE_N $B/test-pkg.log test --seconds 2 --notes 48,55 || { grep -E "^(FAIL|WARN)|Result" $B/test-pkg.log; echo "ACCEPT FAIL: host_sim test of the packaged library"; exit 1; }
grep -qE "produced silence" $B/test-pkg.log && { echo "ACCEPT FAIL: host_sim test of the packaged library"; exit 1; }
grep -q 'Content/presets' scripts/build-mpc.sh || { echo "ACCEPT FAIL: scripts/build-mpc.sh does not copy content/presets to Content/presets"; exit 1; }
# stub host: state round trip with content, re-prepare on rate change, two-thread parameter writes (plain build, then ThreadSanitizer)
INC="-I core/include -I core/filters-extra/include -I core/shapes/include -I $MPC_SDK/framework"
c++ -std=c++17 -O1 $INC -o $B/stub_host shell-mpc/tests/stub_host.cpp $B/core/libsynthyboy_core.a $B/core/shapes/libsynthyboy_shapes.a || { echo "ACCEPT FAIL: stub_host build"; exit 1; }
$B/stub_host "$LIB" > $B/stub.log 2>&1 || { tail -15 $B/stub.log; echo "ACCEPT FAIL: stub_host"; exit 1; }
}

grp_tsan_plugin() { # stub_host and programs_host under ThreadSanitizer
load_env
wait_tree tsan
TLIB=$(find $T -name '*synthyboy_mpc*.dylib' -o -name '*synthyboy_mpc*.so' | head -1)
c++ -std=c++17 -O1 -g -fsanitize=thread $INC -o $T/stub_host shell-mpc/tests/stub_host.cpp $T/core/libsynthyboy_core.a $T/core/shapes/libsynthyboy_shapes.a || { echo "ACCEPT FAIL: tsan stub_host build"; exit 1; }
run_tsan "$T/stub.log" $T/stub_host "$TLIB"
if grep -q "WARNING: ThreadSanitizer" $T/stub.log; then
    echo "ThreadSanitizer reports: $(grep -c 'WARNING: ThreadSanitizer' $T/stub.log); innermost frames:"
    grep -A14 "WARNING: ThreadSanitizer" $T/stub.log | grep -E "#[0-1] " | sed 's/ (.*//' | sort | uniq -c | sort -rn | head -20
    echo "ACCEPT FAIL: data races (full report: $T/stub.log)"; exit 1
fi
grep -q "stub_host: OK" $T/stub.log || { tail -15 $T/stub.log; echo "ACCEPT FAIL: tsan stub_host"; exit 1; }
TPK="$T/pkg/Safian - VST - SynthyBoy"
stage_mpc_plugin_package . "$TPK" "$TLIB"
cp -R content/presets "$TPK/Content/presets"
c++ -std=c++17 -O1 -g -fsanitize=thread $INC -o $T/programs_host shell-mpc/tests/programs_host.cpp $T/core/libsynthyboy_core.a $T/core/shapes/libsynthyboy_shapes.a || { echo "ACCEPT FAIL: tsan programs_host build"; exit 1; }
T2="$T/pkg2/Safian - VST - SynthyBoy"
stage_mpc_plugin_package . "$T2" "$TLIB"
cp -R content/presets "$T2/Content/presets"; rm -rf "$T2/Content/presets/Bass"
run_tsan "$T/programs.log" $T/programs_host "$TPK/VST/$(basename "$TLIB")" content/presets "$T2/VST/$(basename "$TLIB")" "$T2/Content/presets"
if grep -q "WARNING: ThreadSanitizer" $T/programs.log; then
    echo "ThreadSanitizer reports in programs_host: $(grep -c 'WARNING: ThreadSanitizer' $T/programs.log); innermost frames:"
    grep -A14 "WARNING: ThreadSanitizer" $T/programs.log | grep -E "#[0-1] " | sed 's/ (.*//' | sort | uniq -c | sort -rn | head -20
    echo "ACCEPT FAIL: data races while changing programs (full report: $T/programs.log)"; exit 1
fi
grep -q "programs_host: OK" $T/programs.log || { grep -E "^FAIL|^      " $T/programs.log | head; echo "ACCEPT FAIL: tsan programs_host"; exit 1; }
}

grp_overlay_a() { # overlay hosts, plain builds (geometry, curve, Q-Link panel, views, GPU backend, display, page detector)
load_env
c++ -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined -I core/include -I core/filters-extra/include -I core/shapes/include -I shell-mpc/overlay -o $B/geometry_render_host $OVSRC/geometry_render_host.cpp || { echo "ACCEPT FAIL: geometry_render_host build"; exit 1; }
$B/geometry_render_host > $B/geometry-render.log 2>&1 || { grep -E "^FAIL|ERROR" $B/geometry-render.log | head; echo "ACCEPT FAIL: geometry_render_host (rotation mapping, renderer)"; exit 1; }
c++ -std=c++17 -O1 -Wall -Wextra -Wpedantic -Werror -I core/include -I core/filters-extra/include -I core/shapes/include -I shell-mpc/overlay -o $B/curve_host $OVSRC/curve_host.cpp $OVCORE -lpthread || { echo "ACCEPT FAIL: curve_host build"; exit 1; }
$B/curve_host > $B/curve-host.log 2>&1 || { grep -E "^FAIL" $B/curve-host.log; echo "ACCEPT FAIL: curve_host (curve source)"; exit 1; }
c++ -std=c++17 -O1 -Wall -Wextra -Wpedantic -Werror -I core/include -I core/filters-extra/include -I core/shapes/include -I shell-mpc/overlay -o $B/qlink_panel_host $OVSRC/qlink_panel_host.cpp $OVCORE -lpthread || { echo "ACCEPT FAIL: qlink_panel_host build"; exit 1; }
$B/qlink_panel_host > $B/qlink-panel-host.log 2>&1 || { grep -E "^FAIL|^      " $B/qlink-panel-host.log; echo "ACCEPT FAIL: qlink_panel_host (the host's Q-Link pop-up replayed against the key)"; exit 1; }
c++ -std=c++17 -O1 -Wall -Wextra -Wpedantic -Werror -I core/include -I core/filters-extra/include -I core/shapes/include -I shell-mpc/overlay -o $B/views_host $OVSRC/views_host.cpp $OVCORE -lpthread || { echo "ACCEPT FAIL: views_host build"; exit 1; }
$B/views_host > $B/views-host.log 2>&1 || { grep -E "^FAIL" $B/views-host.log; echo "ACCEPT FAIL: views_host (the views: LFO, oscillator, envelope, filter 2, several views in the controller)"; exit 1; }
c++ -std=c++17 -O1 -Wall -Wextra -Wpedantic -Werror -I core/include -I core/filters-extra/include -I core/shapes/include -I shell-mpc/overlay -o $B/gpu_backend_host $OVSRC/gpu_backend_host.cpp $OVCORE -lpthread || { echo "ACCEPT FAIL: gpu_backend_host build"; exit 1; }
$B/gpu_backend_host > $B/gpu-backend-host.log 2>&1 || { grep -E "^FAIL" $B/gpu-backend-host.log; echo "ACCEPT FAIL: gpu_backend_host (GPU helper health state machine and fallback with a fake helper)"; exit 1; }
# run-time discovery (discovery.h: the plane tables of BOTH devices, a busy plane, no free plane, the cores), the rotation found from the markers, the pace grid with a fake vblank clock, a plane another program takes
c++ -std=c++17 -O1 -Wall -Wextra -Wpedantic -Werror -I core/include -I core/filters-extra/include -I core/shapes/include -I shell-mpc/overlay -o $B/display_host $OVSRC/display_host.cpp $OVCORE -lpthread || { echo "ACCEPT FAIL: display_host build"; exit 1; }
$B/display_host > $B/display-host.log 2>&1 || { grep -E "^FAIL" $B/display-host.log; echo "ACCEPT FAIL: display_host (discovery of the display and the cores, rotation search, pace grid, lost plane)"; exit 1; }
# the page detector with real pictures of the Key 61 (the host's Q-Link panel over the right edge covers the right marker of the Play tab; the page must still be recognised)
c++ -std=c++17 -O1 -Wall -Wextra -Wpedantic -Werror -I shell-mpc/overlay -DQLINK_FIXTURE=\"shell-mpc/overlay/tests/fixtures/qlink_panel_fixtures.bin\" -o $B/page_detector_host $OVSRC/page_detector_host.cpp || { echo "ACCEPT FAIL: page_detector_host build"; exit 1; }
$B/page_detector_host > $B/page-detector-host.log 2>&1 || { grep -E "^FAIL" $B/page-detector-host.log; echo "ACCEPT FAIL: page_detector_host (the Play tab under the host's Q-Link panel)"; exit 1; }
}

grp_overlay_b() { # overlay hosts, plain builds (panel key, cells, clock) and the layer block / oscillator layout checks
load_env
# the key of the host's Q-Link panel (shell-mpc/overlay/panel_key.h): the reference of the strip, the band's left edge at the places of a slide, tolerance, popup, stale reference
c++ -std=c++17 -O1 -Wall -Wextra -Wpedantic -Werror -I shell-mpc/overlay -o $B/qlink_setting_host $OVSRC/qlink_setting_host.cpp || { echo "ACCEPT FAIL: qlink_setting_host build"; exit 1; }
$B/qlink_setting_host > $B/qlink-setting-host.log 2>&1 || { grep -E "^FAIL" $B/qlink-setting-host.log; echo "ACCEPT FAIL: qlink_setting_host (the host's Q-Link status option)"; exit 1; }
c++ -std=c++17 -O1 -Wall -Wextra -Wpedantic -Werror -I shell-mpc/overlay -o $B/stacking_host $OVSRC/stacking_host.cpp || { echo "ACCEPT FAIL: stacking_host build"; exit 1; }
$B/stacking_host > $B/stacking-host.log 2>&1 || { grep -E "^FAIL" $B/stacking-host.log; echo "ACCEPT FAIL: stacking_host (the zpos rule and the guard)"; exit 1; }
c++ -std=c++17 -O1 -Wall -Wextra -Wpedantic -Werror -I shell-mpc/overlay -o $B/panel_key_host $OVSRC/panel_key_host.cpp || { echo "ACCEPT FAIL: panel_key_host build"; exit 1; }
$B/panel_key_host > $B/panel-key-host.log 2>&1 || { grep -E "^FAIL" $B/panel-key-host.log; echo "ACCEPT FAIL: panel_key_host (the key of the host's Q-Link panel)"; exit 1; }
# the cached cells of the scene protocol (gpu/scene.h CellBegin, gpu/cell_plan.h): the hash, the plan of the layers, the damage between two pictures, the part to paint for the age of the back buffer, the CPU reference
c++ -std=c++17 -O1 -Wall -Wextra -Wpedantic -Werror -I shell-mpc/overlay -I shell-mpc -o $B/cell_plan_host $OVSRC/cell_plan_host.cpp || { echo "ACCEPT FAIL: cell_plan_host build"; exit 1; }
$B/cell_plan_host > $B/cell-plan-host.log 2>&1 || { grep -E "^FAIL" $B/cell-plan-host.log; echo "ACCEPT FAIL: cell_plan_host (cached cells: hash, plan, damage, paint boxes)"; exit 1; }
c++ -std=c++17 -O1 -Wall -Wextra -Wpedantic -Werror -I shell-mpc/overlay -o $B/cell_cache_host $OVSRC/cell_cache_host.cpp || { echo "ACCEPT FAIL: cell_cache_host build"; exit 1; }
$B/cell_cache_host > $B/cell-cache-host.log 2>&1 || { grep -E "^FAIL" $B/cell-cache-host.log; echo "ACCEPT FAIL: cell_cache_host (the layer cache and the partial picture: every buffer age)"; exit 1; }
c++ -std=c++17 -O1 -Wall -Wextra -Wpedantic -Werror -I shell-mpc/overlay -o $B/gpu_clock_host $OVSRC/gpu_clock_host.cpp || { echo "ACCEPT FAIL: gpu_clock_host build"; exit 1; }
$B/gpu_clock_host > $B/gpu-clock-host.log 2>&1 || { grep -E "^FAIL" $B/gpu-clock-host.log; echo "ACCEPT FAIL: gpu_clock_host (the GPU clock hint)"; exit 1; }
# the page guard state and the layer block of the GPU helper (gpu/guard_state.h, gpu/layer_block.h): plainly under AddressSanitizer + UBSan; the layer block stress test also under ThreadSanitizer
for t in guard_state_host layer_block_host; do
    c++ -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined -pthread -I shell-mpc/overlay -o $B/${t}_asan $OVSRC/$t.cpp || { echo "ACCEPT FAIL: $t asan build"; exit 1; }
    $B/${t}_asan > $B/$t-asan.log 2>&1 || { grep -E "^FAIL|ERROR|runtime error" $B/$t-asan.log | head; echo "ACCEPT FAIL: $t under AddressSanitizer / UBSan"; exit 1; }
done
c++ -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror -fsanitize=thread -pthread -I shell-mpc/overlay -o $B/layer_block_host_tsan $OVSRC/layer_block_host.cpp || { echo "ACCEPT FAIL: layer_block_host tsan build"; exit 1; }
$B/layer_block_host_tsan > $B/layer-block-host-tsan.log 2>&1 || { grep -E "^FAIL|ThreadSanitizer" $B/layer-block-host-tsan.log | head; echo "ACCEPT FAIL: layer_block_host under ThreadSanitizer"; exit 1; }
# the page of the oscillators as data: no two cells overlap, every cell in its zone, the value texts belong to their dials (the skin side is scripts/tests/test_osc_abc_layout.py)
COREINC=$(for d in core/include core/*/include; do printf -- "-I %s " "$d"; done)
c++ -std=c++17 -O1 -Wall -Wextra -Wpedantic -Werror -DSYNTHYBOY_REPO_ROOT=\"$PWD\" -I shell-mpc/overlay -I shell-mpc/ui -I shell-mpc $COREINC -o $B/osc_layout_host $OVSRC/osc_layout_host.cpp || { echo "ACCEPT FAIL: osc_layout_host build"; exit 1; }
$B/osc_layout_host > $B/osc-layout-host.log 2>&1 || { grep -E "^FAIL" $B/osc-layout-host.log; echo "ACCEPT FAIL: osc_layout_host (the oscillator page layout)"; exit 1; }
}

grp_overlay_asan() { # the controller, views and GPU backend under AddressSanitizer + UBSan, the UI components
load_env
wait_tree asan
ASAN_CORE=$(find "$A/core" -name '*.a' | tr '\n' ' ')
for t in qlink_panel_host views_host gpu_backend_host display_host cell_plan_host cell_cache_host controller_review_host; do
    c++ -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined -I core/include -I core/filters-extra/include -I core/shapes/include -I shell-mpc/overlay -I shell-mpc/ui -o $B/${t}_asan $OVSRC/$t.cpp $ASAN_CORE -lpthread || { echo "ACCEPT FAIL: $t asan build"; exit 1; }
    $B/${t}_asan > $B/$t-asan.log 2>&1 || { grep -E "^FAIL|ERROR|runtime error" $B/$t-asan.log | head; echo "ACCEPT FAIL: $t under AddressSanitizer / UBSan"; exit 1; }
    grep -qE "ERROR: AddressSanitizer|runtime error" $B/$t-asan.log && { grep -E "ERROR: AddressSanitizer|runtime error" $B/$t-asan.log | head -5; echo "ACCEPT FAIL: $t under AddressSanitizer / UBSan"; exit 1; }
done
# the four host tests of the pointer / pop-up work that had no sanitizer run (review of 2026-11-16): the setting file, the plane order, the key of the pop-up, the detector on the captured pictures
for t in qlink_setting_host stacking_host panel_key_host; do
    c++ -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined -I shell-mpc/overlay -o $B/${t}_asan $OVSRC/$t.cpp || { echo "ACCEPT FAIL: $t asan build"; exit 1; }
    $B/${t}_asan > $B/$t-asan.log 2>&1 || { grep -E "^FAIL|ERROR|runtime error" $B/$t-asan.log | head; echo "ACCEPT FAIL: $t under AddressSanitizer / UBSan"; exit 1; }
done
c++ -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined -I shell-mpc/overlay -DQLINK_FIXTURE=\"shell-mpc/overlay/tests/fixtures/qlink_panel_fixtures.bin\" -o $B/page_detector_host_asan $OVSRC/page_detector_host.cpp || { echo "ACCEPT FAIL: page_detector_host asan build"; exit 1; }
$B/page_detector_host_asan > $B/page-detector-asan.log 2>&1 || { grep -E "^FAIL|ERROR|runtime error" $B/page-detector-asan.log | head; echo "ACCEPT FAIL: page_detector_host under AddressSanitizer / UBSan"; exit 1; }
# Exercise the Q slots with the same sanitized core as the other overlay hosts.
# the plugin-drawn layer (shell-mpc/ui/, header only): its tests under AddressSanitizer + UBSan; the tests write PNGs
# into $B/ui-images (for a human; not compared)
mkdir -p $B/ui-images
for t in ui_time_ruler_host; do
    c++ -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined -I core/include -I core/filters-extra/include -I core/shapes/include -o $B/${t}_asan shell-mpc/ui/tests/$t.cpp || { echo "ACCEPT FAIL: $t build"; exit 1; }
    UI_OUT=$B/ui-images $B/${t}_asan > $B/$t.log 2>&1 || { grep -E "^FAIL|ERROR|runtime error" $B/$t.log | head; echo "ACCEPT FAIL: $t (UI components: interface, drawing, Q groups)"; exit 1; }
    grep -qE "ERROR: AddressSanitizer|runtime error" $B/$t.log && { grep -E "ERROR: AddressSanitizer|runtime error" $B/$t.log | head -5; echo "ACCEPT FAIL: $t under AddressSanitizer / UBSan"; exit 1; }
done
}

grp_drivers() { # the run_*.sh drivers: event inbox, content undo ring and curves, output stage
load_env
sh shell-mpc/tests/run_event_inbox_test.sh > $B/event-inbox.log 2>&1 || { grep -E "^FAIL|error" $B/event-inbox.log | head; echo "ACCEPT FAIL: event inbox test"; exit 1; }
sh shell-mpc/tests/run_content_undo_ring_test.sh > $B/content-undo-ring.log 2>&1 || { grep -E "^FAIL|error" $B/content-undo-ring.log | head; echo "ACCEPT FAIL: content undo ring test (UNDO / REDO revisions of curve edits)"; exit 1; }
sh shell-mpc/tests/run_content_undo_curves_test.sh > $B/content-undo-curves.log 2>&1 || { grep -E "^FAIL|error" $B/content-undo-curves.log | head; echo "ACCEPT FAIL: content undo curves test (UNDO / REDO restores the curves only)"; exit 1; }
sh shell-mpc/tests/run_output_stage_test.sh > $B/output-stage.log 2>&1 || { grep -E "^FAIL|error" $B/output-stage.log | head; echo "ACCEPT FAIL: output stage test"; exit 1; }
}

grp_ctest_hosts() { # the host checks that are ctest entries of the main tree (one parallel ctest call)
load_env
# The host checks that are ctest entries of this tree (built and run together; every one is independent: temp paths per process). choice_list_host is not here: it fails on develop (TODO.md T-229, label known_failing).
CTEST_HOSTS="mixer_binding_host filter_style_display_host fx_panel_props_host host_index_map_host lfo_choice_list_host log_off_host log_rt_host mixer_stereo_host preset_index_host stroke_strip_host theme_loader_host"
sb_slot cmake --build "$B" -j4 --target $CTEST_HOSTS > "$B/native-ui-build.log" 2>&1 || { tail -40 "$B/native-ui-build.log"; exit 1; }
ctest --test-dir "$B" -j4 -R "^($(echo $CTEST_HOSTS | tr ' ' '|'))$" --output-on-failure --no-tests=error || { echo "ACCEPT FAIL: the ctest host checks ($CTEST_HOSTS)"; exit 1; }
}

grp_play() { # the Play page's parameter table and the project save / reload
load_env
# the Play page's parameter table is built when the library is loaded, not by the first caller (the host may call getParameter / setParameter from the audio thread)
c++ -std=c++17 -O1 -Wall -Wextra -Werror -I core/include -I core/filters-extra/include -I core/shapes/include -I shell-mpc -o $B/play_params_rt_host shell-mpc/tests/play_params_rt_host.cpp $OVCORE -lpthread || { echo "ACCEPT FAIL: play_params_rt_host build"; exit 1; }
$B/play_params_rt_host > $B/play-params-rt.log 2>&1 || { grep -E "^FAIL" $B/play-params-rt.log; echo "ACCEPT FAIL: play_params_rt_host (the table of the Play proxies must exist before the first lookup, no allocation)"; exit 1; }
# saving and reloading a project with the Play page (docs/MPC.md "Project save and reload" (as of ef9bcb8d0)): the load orders a host could use (chunk only, write-back of every parameter before / after the chunk, program re-selection, the order seen on the Key 61), the restore window, the debug log
c++ -std=c++17 -O1 -Wall -Wextra -Werror -I core/include -I core/filters-extra/include -I core/shapes/include -I shell-mpc -I $MPC_SDK/framework -o $B/play_restore_host shell-mpc/tests/play_restore_host.cpp $OVCORE -lpthread || { echo "ACCEPT FAIL: play_restore_host build"; exit 1; }
$B/play_restore_host "$LIB" > $B/play-restore.log 2>&1 || { grep -E "^FAIL" $B/play-restore.log | cut -c1-400; echo "ACCEPT FAIL: play_restore_host (project save and reload of the Play page)"; exit 1; }
}

grp_stress_pad() { # close stress and pad pressure on the plugin
load_env
# instances created and closed on three threads while the display thread reports (docs/MPC.md "Closing an instance" (as of ef9bcb8d0)): the host is never called for an instance whose effClose returned
c++ -std=c++17 -O1 -Wall -Wextra -Werror -I core/include -I core/filters-extra/include -I core/shapes/include -I shell-mpc -I $MPC_SDK/framework -o $B/close_stress_host shell-mpc/tests/close_stress_host.cpp $OVCORE -lpthread || { echo "ACCEPT FAIL: close_stress_host build"; exit 1; }
$B/close_stress_host "$LIB" 120 > $B/close-stress.log 2>&1 || { grep -E "^FAIL" $B/close-stress.log; echo "ACCEPT FAIL: close_stress_host (host called after effClose)"; exit 1; }
grep -q "Overlay Instance" "$LIB" || { echo "ACCEPT FAIL: the build has no Overlay Instance parameter"; exit 1; }
# pad pressure to Filter 1 cutoff: pad_pressure.h and the plugin in the own engine (the pressure opens the filter)
c++ -std=c++17 -O1 -Wall -Wextra $LIVEINC -o $B/pad_pressure_host shell-mpc/tests/pad_pressure_host.cpp $B/core/libsynthyboy_core.a $B/core/shapes/libsynthyboy_shapes.a -lpthread || { echo "ACCEPT FAIL: pad_pressure_host build"; exit 1; }
$B/pad_pressure_host "$LIB" own > $B/pad-pressure-own.log 2>&1 || { grep -E "^FAIL" $B/pad-pressure-own.log; echo "ACCEPT FAIL: pad_pressure_host (own engine, Overlay Instance after the pad pressure parameters)"; exit 1; }
grep -E "^INFO" $B/pad-pressure-own.log
# (the names are asked of the built plugin: the compiler may fold the literal into the copy, so no string of the binary says it)
$B/host_sim "$LIB" dump 2>/dev/null | grep -q "Pad Pressure Amount" || { echo "ACCEPT FAIL: the build has no pad pressure code"; exit 1; }
}

grp_tsan_live_plugin() { # pad pressure and close stress under ThreadSanitizer
load_env
wait_tree tl
TLLIB=$(find $TL -name '*synthyboy_mpc*.dylib' -o -name '*synthyboy_mpc*.so' | head -1)
TSCORE=$(find $TL/core -name '*.a' | tr '\n' ' ')
# pad pressure under ThreadSanitizer (the settings are written by the host thread and read by the audio thread through the engine's atomic)
c++ -std=c++17 -O1 -g -fsanitize=thread $LIVEINC -o $TL/pad_pressure_host shell-mpc/tests/pad_pressure_host.cpp $TL/core/libsynthyboy_core.a $TL/core/shapes/libsynthyboy_shapes.a -lpthread || { echo "ACCEPT FAIL: tsan pad_pressure_host build"; exit 1; }
run_tsan "$TL/pad-pressure.log" $TL/pad_pressure_host "$TLLIB" own
if grep -q "WARNING: ThreadSanitizer" $TL/pad-pressure.log; then
    grep -A14 "WARNING: ThreadSanitizer" $TL/pad-pressure.log | grep -E "#[0-1] " | sed 's/ (.*//' | sort | uniq -c | sort -rn | head -20
    echo "ACCEPT FAIL: data races in the pad pressure (full report: $TL/pad-pressure.log)"; exit 1
fi
grep -q "^FAIL" $TL/pad-pressure.log && { grep "^FAIL" $TL/pad-pressure.log; echo "ACCEPT FAIL: tsan pad_pressure_host"; exit 1; }
# the same stress test under ThreadSanitizer (the display thread, the overlay thread and the host's threads) and under AddressSanitizer + UndefinedBehaviorSanitizer (a member used after it was destroyed, a leaked or doubly freed instance)
c++ -std=c++17 -O1 -g -fsanitize=thread -I core/include -I core/filters-extra/include -I core/shapes/include -I shell-mpc -I $MPC_SDK/framework -o $TL/close_stress_host shell-mpc/tests/close_stress_host.cpp $TSCORE -lpthread || { echo "ACCEPT FAIL: tsan close_stress_host build"; exit 1; }
run_tsan "$TL/close-stress.log" $TL/close_stress_host "$TLLIB" 40
grep -q "WARNING: ThreadSanitizer" $TL/close-stress.log && { grep -A14 "WARNING: ThreadSanitizer" $TL/close-stress.log | grep -E "#[0-1] " | sed 's/ (.*//' | sort | uniq -c | sort -rn | head -20; echo "ACCEPT FAIL: data races when instances are closed (full report: $TL/close-stress.log)"; exit 1; }
grep -q "^FAIL" $TL/close-stress.log && { grep "^FAIL" $TL/close-stress.log; echo "ACCEPT FAIL: tsan close_stress_host"; exit 1; }
grep -q "^OK" $TL/close-stress.log || { tail -5 $TL/close-stress.log; echo "ACCEPT FAIL: tsan close_stress_host did not finish"; exit 1; }
}

grp_tsan_live_overlay() { # the overlay thread and the GPU backend under ThreadSanitizer
load_env
wait_tree tl
TSCORE=$(find $TL/core -name '*.a' | tr '\n' ' ')
# the overlay thread (the tsan build above has the module in: it runs next to the display thread) and the controller on a real thread against changing parameters, markers and instances
for t in curve_host gpu_backend_host; do
    c++ -std=c++17 -O1 -g -fsanitize=thread -I core/include -I core/filters-extra/include -I core/shapes/include -I shell-mpc/overlay -o $TL/$t shell-mpc/overlay/tests/$t.cpp $TSCORE -lpthread || { echo "ACCEPT FAIL: tsan $t build"; exit 1; }
    run_tsan "$TL/$t.log" $TL/$t
    if grep -q "WARNING: ThreadSanitizer" $TL/$t.log; then
        grep -A14 "WARNING: ThreadSanitizer" $TL/$t.log | grep -E "#[0-1] " | sed 's/ (.*//' | sort | uniq -c | sort -rn | head -20
        echo "ACCEPT FAIL: data races in the overlay ($t; full report: $TL/$t.log)"; exit 1
    fi
    grep -q "^FAIL" $TL/$t.log && { grep "^FAIL" $TL/$t.log; echo "ACCEPT FAIL: tsan $t"; exit 1; }
done
}

grp_asan_live() { # close stress and close hang under AddressSanitizer + UBSan
load_env
wait_tree al
ALIB="$(find $AL -name '*synthyboy_mpc*.dylib' -o -name '*synthyboy_mpc*.so' | head -1)"
ASCORE=$(find $AL/core -name '*.a' | tr '\n' ' ')
c++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -I core/include -I core/filters-extra/include -I core/shapes/include -I shell-mpc -I $MPC_SDK/framework -o $AL/close_stress_host shell-mpc/tests/close_stress_host.cpp $ASCORE -lpthread || { echo "ACCEPT FAIL: asan close_stress_host build"; exit 1; }
ASAN_OPTIONS="detect_leaks=0:halt_on_error=1" UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1" $AL/close_stress_host "$ALIB" 40 > $AL/close-stress.log 2>&1 || { tail -30 $AL/close-stress.log; echo "ACCEPT FAIL: asan close_stress_host (memory error when instances are closed)"; exit 1; }
grep -q "^OK" $AL/close-stress.log || { tail -5 $AL/close-stress.log; echo "ACCEPT FAIL: asan close_stress_host did not finish"; exit 1; }
# the plugin as the host loads it: a blocked host callback (effClose must not hang the host, no host call before the first dispatcher call)
c++ -std=c++17 -O1 -g -fsanitize=address,undefined -Wall -Wextra -I shell-mpc -I $MPC_SDK/framework -o $AL/close_hang_host $RT/close_hang_host.cpp -lpthread -ldl || { echo "ACCEPT FAIL: close_hang_host build"; exit 1; }
for v in "$ALIB" "$LIB"; do
    ASAN_OPTIONS="detect_leaks=0:halt_on_error=1" UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1" $AL/close_hang_host "$v" > $AL/close-hang.log 2>&1 || { grep -E "^FAIL|ERROR" $AL/close-hang.log | head; echo "ACCEPT FAIL: close_hang_host ($v)"; exit 1; }
done
}

grp_qrouter() { # the Q proxies' router and the step rule, plain, ASan + UBSan and ThreadSanitizer
load_env
wait_tree tl
# the Q proxies' router (shell-mpc/q_router.h): the logic alone (group, reads, writes, restore window, reports, no allocation), plainly and under ThreadSanitizer (audio, UI and display threads at once)
c++ -std=c++17 -O1 -Wall -Wextra -Wpedantic -Werror -I shell-mpc -o $B/q_router_host shell-mpc/tests/q_router_host.cpp -lpthread || { echo "ACCEPT FAIL: q_router_host build"; exit 1; }
$B/q_router_host > $B/q-router.log 2>&1 || { grep -E "^FAIL" $B/q-router.log; echo "ACCEPT FAIL: q_router_host (the Q proxies' router)"; exit 1; }
c++ -std=c++17 -O1 -g -fsanitize=thread -I shell-mpc -o $TL/q_router_host shell-mpc/tests/q_router_host.cpp -lpthread || { echo "ACCEPT FAIL: tsan q_router_host build"; exit 1; }
run_tsan "$TL/q-router.log" $TL/q_router_host
grep -q "WARNING: ThreadSanitizer" $TL/q-router.log && { grep -A14 "WARNING: ThreadSanitizer" $TL/q-router.log | grep -E "#[0-1] " | sed 's/ (.*//' | sort | uniq -c | sort -rn | head -20; echo "ACCEPT FAIL: data races in the Q router (full report: $TL/q-router.log)"; exit 1; }
grep -q "^FAIL" $TL/q-router.log && { grep "^FAIL" $TL/q-router.log; echo "ACCEPT FAIL: tsan q_router_host"; exit 1; }
# which parameters the Q proxies drive relatively (q_step_rule.h): the stepped ones and the integer steppers of up to 32 values; the quantised amounts that stay absolute are pinned
c++ -std=c++17 -O1 -Wall -Wextra -Wpedantic -Werror -I core/include -I core/filters-extra/include -I core/shapes/include -I shell-mpc -o $B/q_step_rule_host shell-mpc/tests/q_step_rule_host.cpp $OVCORE -lpthread || { echo "ACCEPT FAIL: q_step_rule_host build"; exit 1; }
$B/q_step_rule_host > $B/q-step-rule.log 2>&1 || { grep -E "^FAIL" $B/q-step-rule.log; echo "ACCEPT FAIL: q_step_rule_host (which parameters step relatively)"; exit 1; }
# the robustness review of the router (docs/MPC.md "Stepped targets" (as of ef9bcb8d0)): a group change must not leave the old step baseline (R1), and a write must not mix the index of one group with the view of another (R2); -O2, AddressSanitizer + UBSan, ThreadSanitizer
c++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I shell-mpc -o $B/q_router_review_host shell-mpc/tests/q_router_review_host.cpp -lpthread || { echo "ACCEPT FAIL: q_router_review_host build"; exit 1; }
$B/q_router_review_host > $B/q-router-review.log 2>&1 || { grep -E "^FAIL" $B/q-router-review.log; echo "ACCEPT FAIL: q_router_review_host (O2)"; exit 1; }
c++ -std=c++17 -O1 -g -fsanitize=address,undefined -I shell-mpc -o $B/q_router_review_asan shell-mpc/tests/q_router_review_host.cpp -lpthread || { echo "ACCEPT FAIL: q_router_review_host asan build"; exit 1; }
$B/q_router_review_asan > $B/q-router-review-asan.log 2>&1 || { grep -E "^FAIL|ERROR|runtime error" $B/q-router-review-asan.log | head; echo "ACCEPT FAIL: q_router_review_host under AddressSanitizer / UBSan"; exit 1; }
c++ -std=c++17 -O1 -g -fsanitize=thread -I shell-mpc -o $TL/q_router_review_host shell-mpc/tests/q_router_review_host.cpp -lpthread || { echo "ACCEPT FAIL: tsan q_router_review_host build"; exit 1; }
run_tsan "$TL/q-router-review.log" $TL/q_router_review_host
grep -qE "^FAIL|WARNING: ThreadSanitizer" $TL/q-router-review.log && { grep -E "^FAIL|WARNING" $TL/q-router-review.log | head; echo "ACCEPT FAIL: tsan q_router_review_host"; exit 1; }
# the layout lint of every plugin-drawn page (Init and every factory preset) against its baseline, and its own self test
}

grp_robust() { # the robustness review hosts: plain, AddressSanitizer + UBSan and ThreadSanitizer
load_env
wait_tree tl
# the robustness review (docs: .hw-local/mpc-ui-plans/robustness-review.md): the logic alone, plainly and under AddressSanitizer + UBSan (and ThreadSanitizer where threads are the point)
RT=shell-mpc/tests
for t in safe_file_host poll_guard_host display_thread_host startup_timing_host log_host; do
    c++ -std=c++17 -O1 -Wall -Wextra -Wpedantic -Werror -I shell-mpc -o $B/$t $RT/$t.cpp -lpthread || { echo "ACCEPT FAIL: $t build"; exit 1; }
    $B/$t > $B/$t.log 2>&1 || { grep -E "^FAIL" $B/$t.log; echo "ACCEPT FAIL: $t (robustness review)"; exit 1; }
    c++ -std=c++17 -O1 -g -fsanitize=address,undefined -I shell-mpc -o $B/${t}_asan $RT/$t.cpp -lpthread || { echo "ACCEPT FAIL: $t asan build"; exit 1; }
    $B/${t}_asan > $B/$t-asan.log 2>&1 || { grep -E "^FAIL|ERROR|runtime error" $B/$t-asan.log | head; echo "ACCEPT FAIL: $t under AddressSanitizer / UBSan"; exit 1; }
    c++ -std=c++17 -O1 -g -fsanitize=thread -I shell-mpc -o $TL/$t $RT/$t.cpp -lpthread || { echo "ACCEPT FAIL: tsan $t build"; exit 1; }
    run_tsan "$TL/$t.log" $TL/$t
    grep -qE "^FAIL|WARNING: ThreadSanitizer" $TL/$t.log && { grep -E "^FAIL|WARNING" $TL/$t.log | head; echo "ACCEPT FAIL: tsan $t"; exit 1; }
done
}

grp_robust2() { # host strings and chunk review hosts
load_env
for t in host_strings_host chunk_review_host; do
    c++ -std=c++17 -O1 -Wall -Wextra -Wpedantic -Werror -I core/include -I core/filters-extra/include -I core/shapes/include -I shell-mpc -o $B/$t $RT/$t.cpp $OVCORE -lpthread || { echo "ACCEPT FAIL: $t build"; exit 1; }
    $B/$t > $B/$t.log 2>&1 || { grep -E "^FAIL" $B/$t.log; echo "ACCEPT FAIL: $t (robustness review)"; exit 1; }
done
}

grp_misc() { # device profile, the chunk loader tool, the oscillator page headers, the document of the MPC
load_env
# the quality profile per device (shell-mpc/device_profile.h, docs/MPC.md "Quality profile per device"): the texts, the device table, the overrides; plainly and under AddressSanitizer + UBSan
c++ -std=c++17 -O1 -Wall -Wextra -Wpedantic -Werror -I core/include -I core/filters-extra/include -I core/shapes/include -o $B/device_profile_host shell-mpc/tests/device_profile_host.cpp || { echo "ACCEPT FAIL: device_profile_host build"; exit 1; }
$B/device_profile_host > $B/device-profile-host.log 2>&1 || { grep -E "^FAIL" $B/device-profile-host.log; echo "ACCEPT FAIL: device_profile_host (quality profile per device: texts, table, overrides)"; exit 1; }
c++ -std=c++17 -O1 -g -fsanitize=address,undefined -I core/include -I core/filters-extra/include -I core/shapes/include -o $B/device_profile_host_asan shell-mpc/tests/device_profile_host.cpp || { echo "ACCEPT FAIL: device_profile_host asan build"; exit 1; }
$B/device_profile_host_asan > $B/device-profile-host-asan.log 2>&1 || { grep -E "^FAIL|ERROR|runtime error" $B/device-profile-host-asan.log | head; echo "ACCEPT FAIL: device_profile_host under AddressSanitizer / UBSan"; exit 1; }
# the data of the FX tables is consistent (ui/fx_layout.h against the engine's parameter table), plainly and under AddressSanitizer + UBSan
# the tool of the Sounds-browser files loads a program or a chunk into the built plugin (the dumper of the Sounds-browser set): it must compile and the program of the first factory preset must load
c++ -std=c++17 -O1 -Wall -Wextra -Werror -I core/include -I core/filters-extra/include -I core/shapes/include -I $MPC_SDK/framework -I shell-mpc -o $B/chunk_load_host shell-mpc/tests/chunk_load_host.cpp $OVCORE -ldl || { echo "ACCEPT FAIL: chunk_load_host build"; exit 1; }
# the headers of the oscillator pages stand alone (osc_spec_page.h: the spec tables of the pages; osc_marks.h: the marks of the oscillator displays)
for h in osc_spec_page osc_marks; do
    echo "#include \"$h.h\"" > $B/hdr_$h.cpp
    c++ -std=c++17 -fsyntax-only -Wall -Wextra -Wpedantic -Werror -I core/include -I core/filters-extra/include -I core/shapes/include -I shell-mpc/overlay -I shell-mpc/ui $B/hdr_$h.cpp || { echo "ACCEPT FAIL: shell-mpc/overlay/$h.h does not compile on its own"; exit 1; }
done
# the document of the MPC (docs/MPC.md: structure, measured numbers only under the device observations)
python3 -m unittest scripts/tests/test_docs_mpc.py > $B/docs-test.log 2>&1 || { tail -25 $B/docs-test.log; echo "ACCEPT FAIL: the tests of docs/MPC.md"; exit 1; }
}

grp_release_proof() { # no developer log strings in the DEV_LOG=OFF binary
load_env
wait_tree nolog
# the release proof: no developer log strings in the DEV_LOG=OFF binary (and the same patterns are found in the default overlay build, so the check can see them)
NOLOG="$(find ${B}-live-nolog -name '*synthyboy_mpc*.dylib' -o -name '*synthyboy_mpc*.so' | head -1)"
LOGPAT="-dev\.log|-log\.conf|mpckit|engine created at|scan factory presets|VSTPluginMain returns"
strings -a "$NOLOG" | grep -E -e "$LOGPAT" | grep -v -E "^N[0-9]+mpckit[0-9]" > $B/nolog-strings.txt &&   # (the RTTI type names of the kit classes, N6mpckit9IInstanceE, are not log strings: the kit holds classes now, not only the log)
 { head -5 $B/nolog-strings.txt; echo "ACCEPT FAIL: log strings in the release (DEV_LOG=OFF) build"; exit 1; }
strings -a "$LIB" | grep -qE -e "$LOGPAT" || { echo "ACCEPT FAIL: the developer log is not in the default overlay build (the release proof would see nothing)"; exit 1; }
}

grp_drivers2() { # event inbox once more, the touch decoder, the ARM denormal check
load_env
# the lock free hand-over of the events between the threads (event_inbox.h): plainly and under ThreadSanitizer
sh shell-mpc/tests/run_event_inbox_test.sh > $B/event-inbox-2.log 2>&1 || { tail -15 $B/event-inbox-2.log; echo "ACCEPT FAIL: event_inbox_host"; exit 1; }
# the touch decoder and the evdev reader (touch_decoder.h, touch_linux.h; fakes for the syscalls, a capture of the Key 61 as a fixture): plainly with -Werror and under AddressSanitizer + UBSan
TOUCHFIX=-DTOUCH_FIXTURE=\"shell-mpc/overlay/tests/fixtures/key61-touch-capture-arm32.bin\"
c++ -std=c++17 -Wall -Wextra -Werror $TOUCHFIX -I shell-mpc/overlay -o $B/touch_host shell-mpc/overlay/tests/touch_host.cpp > $B/touch.log 2>&1 && $B/touch_host >> $B/touch.log 2>&1 || { grep -E "FAIL|error" $B/touch.log | head -20; echo "ACCEPT FAIL: touch_host"; exit 1; }
c++ -std=c++17 -Wall -Wextra -Werror $TOUCHFIX -fsanitize=address,undefined -fno-omit-frame-pointer -g -I shell-mpc/overlay -o $B/touch_host_asan shell-mpc/overlay/tests/touch_host.cpp >> $B/touch.log 2>&1 && $B/touch_host_asan >> $B/touch.log 2>&1 || { grep -E "FAIL|error" $B/touch.log | head -20; echo "ACCEPT FAIL: touch_host"; exit 1; }
# the denormal protection (ARM flush to zero scope, output stage) natively, and the plugin binary built above against it (cross builds of the static ARM binaries: run_arm_denormal_check.sh --cross-check)
bash shell-mpc/tests/run_arm_denormal_check.sh --plugin "$LIB" > $B/arm-denormal.log 2>&1 || { grep -E "^FAIL|error" $B/arm-denormal.log | head; echo "ACCEPT FAIL: the ARM denormal check"; exit 1; }
}

# ---- the jobs and their order -----------------------------------------------------------------------------------------------------------------------------
# name|pool|waits for|function. Pool heavy: a tree build (2 at a time, each through a slot with -j4); pool light: a check group (4 at a time). A job starts when every job it waits for
# has finished OK. The order is the start order: the main tree first, then the trees most checks wait for.
JOBS="
main|heavy||job_main
tl|heavy||job_tree_tl
al|heavy||job_tree_al
tsan|heavy||job_tree_tsan
asan|heavy||job_tree_asan
nolog|heavy||job_tree_nolog
hostsim|light|main|grp_hostsim
package|light|main|grp_package
overlay_a|light|main|grp_overlay_a
overlay_b|light|main|grp_overlay_b
drivers|light|main|grp_drivers
play|light|main|grp_play
stress_pad|light|main|grp_stress_pad
robust2|light|main|grp_robust2
misc|light|main|grp_misc
drivers2|light|main|grp_drivers2
ctest_hosts|heavy|main|grp_ctest_hosts
tsan_live_plugin|light|main tl|grp_tsan_live_plugin
tsan_live_overlay|light|main tl|grp_tsan_live_overlay
qrouter|light|main tl|grp_qrouter
robust|light|main tl|grp_robust
asan_live|light|main al|grp_asan_live
tsan_plugin|light|main tsan|grp_tsan_plugin
overlay_asan|light|main asan|grp_overlay_asan
release_proof|light|main nolog|grp_release_proof
"
HEAVY_MAX=2
LIGHT_MAX=4

if [ "${1:-}" = "--list" ]; then
    printf '%s\n' "$JOBS" | grep . | awk -F'|' '{ printf "%-18s %-6s waits for: %-10s %s\n", $1, $2, ($3 == "" ? "-" : $3), $4 }'
    exit 0
fi

# a job that needs a build tree waits until that tree's job has finished (the scheduler only starts it after that; this is the check that it did)
wait_tree() { [ -f "$LOGD/$1.rc" ] && [ "$(cat "$LOGD/$1.rc")" = 0 ] || { echo "ACCEPT FAIL: the build tree $1 is not built"; exit 1; }; }

job_field() { printf '%s\n' "$JOBS" | grep "^$1|" | cut -d'|' -f"$2"; }
without() { for _w in $2; do [ "$_w" = "$1" ] || printf '%s ' "$_w"; done; }
kill_tree() { for _c in $(pgrep -P "$1" 2>/dev/null); do kill_tree "$_c"; done; kill "$1" 2>/dev/null; }
stop_running() { for _r in $running; do kill_tree "$(cat "$LOGD/$_r.pid")"; done; }
trap 'stop_running; exit 130' INT TERM

start_job() { # name
    _fn=$(job_field "$1" 4)
    (
        # the plugin's dev log and profile report of this job only: no job shares /tmp/synthyboy-dev.log or /tmp/synthyboy-mpc-profile.txt with another
        export MPCKIT_LOG_FILE="$LOGD/$1.dev.log" SYNTHYBOY_MPC_PROFILE_REPORT="$LOGD/$1.profile.txt"
        ( "$_fn" ) > "$LOGD/$1.log" 2>&1
        echo $? > "$LOGD/$1.rc.tmp" && mv "$LOGD/$1.rc.tmp" "$LOGD/$1.rc"
    ) &
    echo $! > "$LOGD/$1.pid"
}

pool_count() { _n=0; for _r in $running; do [ "$(job_field "$_r" 2)" = "$1" ] && _n=$((_n + 1)); done; echo $_n; }

rm -rf "$LOGD"; mkdir -p "$LOGD"
pending=$(printf '%s\n' "$JOBS" | grep . | cut -d'|' -f1 | tr '\n' ' ')
running=""
finished=" "
while [ -n "$(echo $pending $running)" ]; do
    for n in $running; do
        [ -f "$LOGD/$n.rc" ] || continue
        rc=$(cat "$LOGD/$n.rc")
        running=$(without "$n" "$running")
        if [ "$rc" != 0 ]; then
            stop_running
            echo "==================== ACCEPT: job '$n' failed (exit $rc); its output follows; the logs of all jobs: $LOGD ===================="
            cat "$LOGD/$n.log"
            exit 1
        fi
        finished="$finished$n "
    done
    for n in $pending; do
        ready=1
        for d in $(job_field "$n" 3); do case "$finished" in *" $d "*) ;; *) ready=0 ;; esac; done
        [ $ready = 1 ] || continue
        pool=$(job_field "$n" 2)
        max=$LIGHT_MAX; [ "$pool" = heavy ] && max=$HEAVY_MAX
        [ "$(pool_count "$pool")" -lt "$max" ] || continue
        start_job "$n"
        pending=$(without "$n" "$pending")
        running="$running $n"
    done
    sleep 1
done
# every job passed: what they printed (the informational lines of the checks), in the order of the table
for n in $(printf '%s\n' "$JOBS" | grep . | cut -d'|' -f1); do
    [ -s "$LOGD/$n.log" ] && { echo "---- $n ----"; cat "$LOGD/$n.log"; }
done
echo "ACCEPT OK"
