# Test recipes

Follow the [project testing policy](../../AGENTS.md#build-and-check).

- **Signals must not hide the defect:** no signal whose zero crossings or whole periods line up
  with the defect; the defect's
  effect must be at least 10x the threshold.
- **Ratios are not proofs:** an RMS ratio bound depends on phases; prove silence with exact
  zeros. (spectral_a_waiting_voice_is_silent)
- Keep assertions inside the rendered buffer. For suspected uninitialized-memory access on Mac use `MallocScribble=1`.
- Verify vector/scalar parity for the actual compile flags, and inspect release objects for fused operations. See [vector paths](vector-paths.md). Use `qemu-aarch64 -L /usr/aarch64-linux-gnu` or `qemu-arm -L /usr/arm-linux-gnueabihf` for correctness, without timing claims.
- `shell-mpc/host-sim-run.sh` allows state round-trip differences only for live native UI, Q and overlay handles.
  `check_param_table.py --round-trip-mask` classifies each index in `host_list.inc`. Reserved, engine, pad and Play parameters require an exact match.
  The SDK prints up to five mismatches in ascending order. Accept a truncated list only when every remaining index is live and the reported count fits.
- Compare fields instead of using `memcmp` on structs with padding.
- For a source cleanup, compare the raw left and right channels from `renderRaw` in [the factory preset loop](../../core/tests/test_output_stage_presets.cpp) before the output stage. Keep the preset order, compiler flags, profiles and content identical. [Local comparison](../measurements/README.md#m-1153).
- Reproduce a race by repeatedly exercising the relevant control path concurrently with audio. Example: `synthyboy_test_fx_worker_race`.

- **LFO loop migration:** To check continuity, compare the authored values immediately before and after the engine's jump. In the engine the phase parameter sets the return position for Loop at point and the end of the held interval for Loop and hold. The stored shape editor loop marker is independent. Envelopes have no repeated interval. Source: `core/engine/env_lfo/lfo.h` (`LfoCore::advance` and `position`). Test: `core/tests/test_voice_legato_env.cpp` `lfo_loop_returns_to_the_phase_point_and_loop_and_hold_ends_there`, including the first wrap. With both editor links enabled, verify the full-cycle endpoints and the internal return ordinate after editing either an overlapping or an independent endpoint.

- **Sine helper bounds:** `fastmath::sinCycles` returns zero for finite magnitudes of at least 2²³
  and for infinity, and returns NaN unchanged, before it converts a table index. The lane form
  `WtOsc::sinCycles4` takes only |c| < 2²³ (test: `core/tests/test_warp_lanes.cpp`).
- **Fast exp2 non-finite input** (tested: `fast_exp2_preserves_nan_and_saturates_infinities`).
  Run with `-fsanitize=float-cast-overflow` to catch a NaN converted to an integer
  exponent even when the numerical result happens to propagate NaN.

## What a test asserts

- Every test case states one expected behaviour in its name and checks it in its body; a case that only prints (a timing report, a baseline recorder) is a benchmark, not a test, and lives in `bench/` or runs by hand.
- A bound or constant names its source in a short comment: a row `m-NNN` of `docs/measurements/measurements.csv`, a specification (the tolerance is written at the check with the section it comes from), or a one-line derivation. A number without a source is deleted with its check.
- No recorded checksum and no frozen copy of earlier code: an optimised path is compared with the plain path of the same build in the same run (an in-engine reference switch such as `setSavingsOff`, `setReference`, `scalarOnly`, or the float definition of an integer form), so no value differs per architecture or compiler. A `*-CHECKSUM` line may be printed for a before / after comparison by hand; no test compares it with a stored value.
- Flush-to-zero is set with `sbtest::FlushMode` (`core/tests/fp_flush_mode.h`: FZ on ARM, FTZ | DAZ on x86); an `__x86_64__` / `__aarch64__` / `__arm__` branch in a test selects real platform behaviour only (float modes, NEON lanes, device names).
- There is no `known_failing` label. A test that needs an external tool skips itself when the tool is absent (`scripts/tests/test_open_mpc_release.py`); `scripts/tests/run_py_test.py` reports a file whose tests were all skipped as Not Run (exit 77), never as a pass.

## Which check runs when

| Request | Command or workflow | Coverage |
|---|---|---|
| Reference environment | [Workflow definition](../../.github/workflows/ci.yml) | Use the pinned image and Python dependencies for local artwork comparisons. |
| Full local check | `scripts/check-merged.sh --full` | Full CTest and `shell-mpc/accept.py` including host simulation, sanitizers, release strings and ARM denormals. Use `--list` on the latter for details, `--keep-going` to see every failure of one run. |
| Device build | [Device build commands](../MPC.md#build) | Presets, Docker cross-build, skin and SDK validation. No CTest or host tests. |
| Install | `scripts/install-mpc-package.sh` | Skin validation before SSH transfer. |
| Release | `scripts/package-mpc-release.py` | Plugin skin validation. Run release checks separately per the [release guide](../RELEASE.md). |
| Hardware | [Benchmarks](../PERFORMANCE.md), [UI tests](../../scripts/xl-ui-test/README.md), `mpc-tab-latency`, `mpc-switch-latency`, `mpc-open-screen` | Serialize access with `DEVICE-LOCK` or `DEVICE-LOCK-XL`. |

Label meaning in the core build: `slow` (about 5 s or more alone, left out of the quick set), `audit` (parameter semantics and scan), `full` (the `_full` entries), `timing` (a wall clock or CPU time bound: the entry is `RUN_SERIAL`).

### Gates that run only locally

Cross-builds and shell-host tests require local MPC SDK headers. Set `MPC_SDK` for these operations. The acceptance build trees live under the system temporary directory. Set `TMPDIR` to choose a dedicated scratch directory.

### Parallel rules

Use four jobs for the local presets. Limit heavy local commands to two concurrent slots with `buildslot.sh`. For Mac timings see [shell acceptance](../measurements/README.md#m-127) and [native build and full suite](../measurements/README.md#m-128).

- Timing tests run alone via `RUN_SERIAL`. Select them with `ctest -L timing`. Register individual timed cases with `synthyboy_add_test(... TIMING_CASES <case>)`. CTest separates `<name>_timing` and any `<name>_full_timing` from parallel cases via `--only` and `--skip`. Serialize hardware steps per device.
- **No shared paths**: a test makes its scratch path with `sbtest::uniqueTempPath (tag)` (core), `mkdtemp` or a `$$` / pid name (shell tests, scripts); never a fixed `/tmp` name. The developer log of the plugin is `/tmp/synthyboy-dev.log` by default (the device tools read it); the environment variable `MPCKIT_LOG_FILE` (read once at start) gives a process its own file, `<file>.conf` is then its control file: every ctest entry and every `accept.py` job that loads the plugin sets it (`SYNTHYBOY_MPC_PROFILE_REPORT` likewise). `build-mpc.sh` keeps one native tree per `--arch` value.
- **Not parallel by construction**: two runs of the same `build-native-<arch>`, and the other `/tmp/synthyboy-*` diagnostic files the plugin writes (status, overlay switches).
- Python: one ctest entry per file, `ctest -j4 -R ^synthyboy_py_`; a Python without Pillow / numpy / pypdf shows the affected files as `Not Run` (exit code 77 of `run_py_test.py`), The Python CI job installs them and runs all script tests, including the slow ones. The two C++ jobs split the remaining tests by the slow label.

Additional checks on request

- `scripts/xl-ui-test/test_*.py` (ctest `synthyboy_py_xl_ui_*`, helpers of the device runner, no device needed) and `.agents/skills/mpc-open-screen/test_mpc_screen.py` (ctest `synthyboy_py_mpc_open_screen`, `mpc-screen.py` against a fake device) are registered in `scripts/tests/CMakeLists.txt`.
- `shell-mpc/overlay/tests/compute_bench.cpp`: a benchmark of one filter curve, run on a device; not a test.
- `shell-mpc/tests/run_arm_denormal_check.sh --cross-check`: the static ARM32 and AArch64 binaries of the denormal check (the native run is in `accept.py`).
- The [parameter audit scan](../../tools/param-audit/CMakeLists.txt) runs the quick scan in four shards. Each writes one JSONL file and exits with status 1 if any verdict is `DEAD`. The separate `synthyboy_test_param_semantics` checks parameter behavior.
- [`synthyboy_knob_audit`](../../tools/param-audit/knob_audit.cpp) (built by name, not a test) sets every switch and list of a page and turns each knob the page still offers: a knob without effect has to be dimmed or bound to another value. `--dimmed` finds the opposite. Its bases cannot cover every patch, so check a finding against the engine.
- A shell host test outside `accept.py`: `cmake -S . -B build-shell -G Ninja -DSYNTHYBOY_BUILD_TESTS=ON -DSYNTHYBOY_BUILD_MPC_SHELL=ON -DMPC_SDK_DIR=$MPC_SDK && cmake --build build-shell -j4 && ctest --test-dir build-shell -LE slow -R _host`
  (the shell host tests are built by `all` there).

## Compiled content publication

`ContentHub` hands custom LFO shapes and modulation curves to one audio consumer per engine.
An empty hub returns an empty snapshot. After publication the renderer keeps its slot until
the next acquisition that advances it. The reader does one relaxed load and, when an update
is pending, one acquire-release exchange. The publisher reclaims returned slots outside the
audio callback. A generation travels with its own data and invalidates the instance's matrix
and voice caches. Source: `core/engine/voice/voice_content.h` and `core/engine/synth_engine.cpp`.

The regressions in `core/tests/test_threads.cpp` retain a snapshot through 64 updates, check coherent
data, monotonic generations and the final publication count with two writers, and render
two independent instances while each receives alternating LFO and slot curves. The last
test checks both the live LFO source and the modulated cutoff against the same snapshot.

### Decoded content hand over to the audio thread

`SynthEngine::announceContent` (`core/engine/synth_engine_content.cpp`) pins the newest `ContentSet` for a block. It is wait free: at most `kContentAnnounceTries` (3) attempts of
read `current`, pin it in the hazard slot the audio thread does not use, read `current` again; the set read last stays pinned in the other slot, so a block whose every attempt lost against
a publication keeps a valid set (one publication old) and tries again at the next block. The publisher (`publishContent`) stores `current`, then reads both slots and frees every set that is
neither current nor pinned; the audio thread frees nothing. The slot of the older set is cleared after the period start tick, when every voice has rebound to the new set (before that
the voices that are still bound to it keep it alive).
Test: `core/tests/test_content_announce.cpp` (`content_announce_*`). A hook between the pin and the check lets the test make a publication win every attempt (the publisher thread
completes two publications inside the window): the block makes 3 attempts and keeps its set, the set the engine holds is never marked freed, the audio thread makes no allocation
and no free, and after the publisher stops one more publication leaves only the pinned and the current set alive.
A freed set is only marked and kept in a ring of 256 so that the check reads valid memory (the ring also keeps an address from being reused).
For short blocks, `announceContent` keeps `contentHeld` while `controlPos != 0`. The process loop also holds it during a table crossfade. See `content_announce_stress_16_and_48_frame_blocks` for repeated publication during short blocks.

### Program change with content that is not ready

The [preset swap contract](preset-swap.md#cold-program-requests) defines readiness, scheduling and concurrent edits. Key 61 measurements [m-120](../measurements/README.md#m-120) and [m-121](../measurements/README.md#m-121) cover synchronous loading costs.

- `shell-mpc/tests/program_change_content_host.cpp` holds the worker before commit. The request returns in less than a tenth of the synchronous build time for an equally cold 256-frame table. Before the swap the audio matches continued playback of the previous preset. After the swap it matches a synchronous load from the same voice state. With two requests in flight, only the newest applies.
- `core/tests/test_content_prepare.cpp` checks readiness and bit identity of offline preparation, including Spectral analysis.

### Latency plan of the racks

`FxChain::update` reports `configuredNow ()` true in its derivation path and, in its settled path (nothing in the derivation moved), only when the latency of the chain's own rack
(`rackLatency (rackId, false)` and `(rackId, true)`, read after the modules' own `update`) differs from the one stored by the update before. `SynthEngine::process` derives the latency
plan, the five compensation delays and the reported latency only when the mixer settings changed or a chain says so. A module latency can change with the content or the quality without a
parameter changing; the modules that exist today (the look-ahead of the compressor's limiter; the distortion has a constant 7 samples) change theirs only with a parameter or the oversampling key of the derivation, which the full
pass sees, so the settled comparison is a guard that a future module cannot skip. Test: `core/tests/test_latency_plan.cpp`: two engines (`synth::kSavingLatencyKey` off derives the plan every
period, as before) over a patch with a limiter in Main, an oversampled distortion in Bus 1 and a delay in Bus 2, at the three tiers, through parameter, quality, content, mixer, rack and preset
changes: every block and every `latencySamples ()` is bit identical; 0 derivations in 200 steady blocks against 800 (a derivation per control period); a latency that moves without a
parameter (`setRackLatencyOffsetForTest`) is picked up in one derivation and reported.

### Voice or effect class of a parameter (block snapshot)

`SynthEngine::process` hands the voices a new epoch (they drop what they derived from the parameters) only when a changed key can be read by a voice. A key is effect only
(`paramIsEffectOnly`, `core/engine/synth_engine.cpp`) when its name has an effect prefix (`paramIsEffectOnly` lists them) **and** no voice read table
names its table position: every field of `ParamIndex` (the positions of every key the voice code, the matrix and the engine resolve once), the library oscillator keys (`libKeys`) and the
noise filter key. A later voice parameter that is added to `ParamIndex` or `libKeys` with an effect looking name is therefore voice visible without touching a list. A key a voice reads by a
lookup outside these tables is caught by the source scan: `param_snapshot_a_key_a_voice_reads_is_never_effect_only` takes every string literal of `core/engine/{voice,osc,matrix,env_lfo,dsp}`
that is a parameter key and requires it not to be effect only. Behaviour: `param_snapshot_effect_only_keys_*` moves each effect only key alone (a random and an
extreme value) under two voice heavy patches (three unison oscillators with warps, sub, noise, two filters in series, free running / keyed / mono LFOs, eight slots, effects in all racks; and a mono legato
portamento patch) at the three tiers, with notes started and stopped in between, and requires the engine that rebuilds the whole snapshot (`kSavingParamDiff`) and the one that follows the changed keys
to be bit identical (quick: every 8th key, `SB_TEST_FULL=1`: every key).

## Test suite timing

Tests of about 5 s or more alone carry the label `slow`. One of them is `synthyboy_py_skin_sync`
(`scripts/sync-skin-from-components.py --check`: `skin/` equals what `components/` generate).

## Quick set and full set (workflow)

```sh
# once: a development build (core and tests only; ccache is used when it is installed, SYNTHYBOY_USE_CCACHE=OFF turns it off)
cmake --preset dev && cmake --build --preset dev          # build-dev/ ; or: cmake -S . -B build -G Ninja

# quick excludes slow tests and reduces heavy cases
ctest --preset quick                                       # or: ctest --test-dir build -j4 -LE slow --output-on-failure

# full set: every test, the heavy cases in full (the entries <name>_full, label slow), the audits
ctest --preset full                                        # or: ctest --test-dir build -j4 --output-on-failure
```

- List slow entries with `ctest -N -L slow` and run them with `ctest -L slow`.
- **`SB_TEST_FULL`**: `sbtest::full ()` in `core/tests/test_runner.h` treats an unset, empty or `0` value as quick and `1` as full. Each reduction appears in the log and the summary:
  ```
  [ SKIP-QUICK ] random patches: reduced from 80 to 10 (140 check(s) not run), run with SB_TEST_FULL=1
  quick run: 14 heavy case part(s) reduced or skipped, 866 check(s) not run; SB_TEST_FULL=1 runs them all
  ```
  Each binary registered via `synthyboy_add_full_run` in `core/tests/CMakeLists.txt` has a CTest entry `<name>_full` (labels `slow;full`) that runs the same executable with `SB_TEST_FULL=1`; `ctest` includes both in the full selection.
  The quick run takes a strided sample of the exhaustive 2^32 float sweeps (every 257th pattern, the neighbourhood of the constants of the code
  under test and of every binade boundary), every 29th combination of the matrix grid, fewer random patches / presets / blocks, every Nth row of the reference tables,
  and leaves out whole cases. Release verification uses the full set.
- **A new heavy case**: use `sbtest::quickScaled (what, fullValue, quickValue, skippedChecks)` for an amount of work (it returns `fullValue` with `SB_TEST_FULL=1`, otherwise `quickValue`, and
  prints the line) or `if (sbtest::skipInQuick (what, skippedChecks, reason)) return;` at the top of a case; register the binary with `synthyboy_add_full_run (<target>)` in
  `core/tests/CMakeLists.txt`. `skippedChecks` is `full - quick` measured with `./<binary> <case>` with and without `SB_TEST_FULL=1`; the two sums must stay equal to the full count.
  Under a sanitizer or `SBTEST_INSTRUMENTED=1` the existing `sbtest::instrumented ()` reduction is still used first.
- **Only the tests of a changed area**: `ctest --test-dir build -R <regex>`, with `-j4`. The quick entry only: anchor it, `-R '^synthyboy_test_voice_opt$'`; both entries: `-R voice_opt`.
  Examples: filters `-R 'filter|diode|filters_extra'`, oscillators `-R 'osc|wt_osc|content_opt|lib_'`, effects `-R 'fx|fxopt|alias|compressor'`,
  voice and matrix `-R 'voice|param_snapshot|engine'`. One case of one binary: `build/core/tests/synthyboy_test_voice_opt <part of the case name>` (add `SB_TEST_FULL=1` for the
  full case).
- See [parallel rules](#parallel-rules) for timing cases. On a four-vCPU VM use `-j2`: at `-j4` tests slow down and can exceed their timeouts.
- **ASan / UBSan and TSan: `scripts/test-sanitizers.sh [asan|tsan|all]`** (`--help`; builds only the selected test targets in `build-asan` / `build-tsan` and runs them: ASan + UBSan on `threads`, `fuzz_smoke`, `fx_worker_race`, TSan on the two thread tests `threads` and `fx_worker_race`; `--regex` selects other tests, e.g. `--regex voice`). The instrumented binaries are 5 to 20 times slower and set `sbtest::instrumented ()`, which reduces the work of the
  thread and engine tests by itself):
  ```sh
  cmake -S . -B build-asan -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
        -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer"
  cmake --build build-asan && ctest --test-dir build-asan -j2 -LE slow --output-on-failure
  ```
  Use `-R` for a requested subset. For release coverage include the slow `_full` entries.
  TSan: the same with `-fsanitize=thread`, `-R 'threads|fx_worker_race|helper_thread'`. On a Linux host with a high ASLR entropy the runtime needs `sudo sysctl vm.mmap_rnd_bits=28`.

`ctest -LE audit` leaves out both [parameter audits](../../tools/param-audit/CMakeLists.txt); see [local checks](#which-check-runs-when) for coverage.

## Native selection and loading contracts

The Voice proxies read one kValue snapshot for both coordinates and the selected parameter. Writes require a live reported revision of the current preset. The choice_list_host test covers the full selection matrix, hidden page, unreported link, preset mismatch and suspension.

See [preset swap](preset-swap.md#cold-program-requests) for scheduling and failure handling. The program_change_content_host test uses the public content decoding API for cache configuration and slot readiness. Its normal asynchronous path does not induce thread-launch failure.

Voice and Filter use `PresetCellBank`. Exercise both delayed host writes and list selection across a change of preset, including a new preset that reuses the same target. Inactive Filter cells must refresh their readout source while refusing edits. The compiled plugin supplies the indirect Voice and Filter targets to the host map. Check the generated table with `python3 tools/host-param-map/host_param_map.py doc --check --plugin "$PLUGIN"` and the index order with `python3 scripts/host-list-lock.py check`. `renumber` moves the Parameter strings and numeric Q-Link entries of the skin with the entries.

Use `python3 scripts/check-skin-overlap.py skin/TUI.json --active` for coincident input rectangles. Independent gates still require checking their producers. In the full LFO/RND editor the dedicated picker owns Add when supported, while Play uses the shared opener. Check both with the last modulation slot free and again with every slot occupied.

`check-skin-overlap.py --stacks` lists each group of stacked rectangles. A new group needs a review even when its gates are exclusive. Use the same host map for the module, generated skin, archive and device tests. An old index may now name a different control.
