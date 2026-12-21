# Test recipes

Follow the [project testing policy](../../AGENTS.md#build-and-check).

- **Signals must not hide the defect:** no signal whose zero crossings or whole periods line up
  with the defect (a chirp's zero crossings fooled the granular loop test twice); the defect's
  effect must be at least 10x the threshold.
- **Ratios are not proofs:** "RMS ratio < 0.97" depended on phases; prove silence with exact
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

- **Chorus phase-table bounds** (tested: `core/tests/test_chorus_lanes.cpp`, Apple arm64).
  Include large negative phases and non-finite values in the four-lane comparison.
  The scalar and vector sine helpers return zero for integral phases of magnitude
  at least 2²³ and for infinity, and propagate NaN before converting a table index.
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
| Full local check | `scripts/check-merged.sh --full` | Full CTest and `shell-mpc/accept.py` including host simulation, sanitizers, release strings and ARM denormals. Use `--list` on the latter for details. |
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
- [`synthyboy_param_audit_scan`](../../tools/param-audit/CMakeLists.txt) runs the quick parameter scan. It writes `keys.jsonl` and exits with status 1 if any verdict is `DEAD`. The separate `synthyboy_test_param_semantics` checks parameter behavior.
- A shell host test outside `accept.py`: `cmake -S . -B build-shell -G Ninja -DSYNTHYBOY_BUILD_TESTS=ON -DSYNTHYBOY_BUILD_MPC_SHELL=ON -DMPC_SDK_DIR=$MPC_SDK && cmake --build build-shell -j4 && ctest --test-dir build-shell -LE slow -R _host`
  (the shell host tests are built by `all` there).

## Compiled content publication

`ContentHub` hands custom LFO shapes and modulation curves to one audio consumer per engine.
An empty hub returns an empty snapshot. After publication the renderer keeps its slot until
the next acquisition that advances it. The reader does one relaxed load and, when an update
is pending, one acquire-release exchange. The publisher reclaims returned slots outside the
audio callback. A generation travels with its own data and invalidates the instance's matrix
and voice caches. Source: `core/engine/voice/voice_content.h` and `core/engine/synth_engine.cpp`.

The old eight-slot ring freed a live snapshot under rapid updates. On Mac arm64, ASan
reported heap-use-after-free when a reader kept a snapshot through 16 publications. The
regressions in `core/tests/test_threads.cpp` retain a snapshot through 64 updates, check coherent
data, monotonic generations and the final publication count with two writers, and render
two independent instances while each receives alternating LFO and slot curves. The last
test checks both the live LFO source and the modulated cutoff against the same snapshot.
Restoring a process-static generation cache in the instrumented binary caused a TSan
data race between the instances' audio callbacks.

### Decoded content hand over to the audio thread

`SynthEngine::announceContent` (`core/engine/synth_engine_content.cpp`) pins the newest `ContentSet` for a block. It is wait free: at most `kContentAnnounceTries` (3) attempts of
read `current`, pin it in the hazard slot the audio thread does not use, read `current` again; the set read last stays pinned in the other slot, so a block whose every attempt lost against
a publication keeps a valid set (one publication old) and tries again at the next block. The publisher (`publishContent`) stores `current`, then reads both slots and frees every set that is
neither current nor pinned; the audio thread frees nothing. The slot of the older set is cleared after the period start tick, when every voice has rebound to the new set (before that
the voices that are still bound to it keep it alive). The previous single announce slot looped `do { read; announce } while (changed)` without an upper bound (lock free, not wait free).
Test: `core/tests/test_content_announce.cpp` (`content_announce_*`). A hook between the pin and the check lets the test make a publication win every attempt (the publisher thread
completes two publications inside the window): the block makes 3 attempts and keeps its set, the set the engine holds is never marked freed, the audio thread makes no allocation
and no free, and after the publisher stops one more publication leaves only the pinned and the current set alive. Mutations that the test fails: the publisher ignoring the two
slots (`violations`, `live`), the attempt count raised to a million (the lose-every-attempt case no longer ends). Quick run 0.2 to 0.3 s per case, `SB_TEST_FULL=1` 3 to 5 s per case.
A freed set is only marked and kept in a ring of 256 so that the check reads valid memory (the ring also keeps an address from being reused). measured: the same binary built with `-fsanitize=thread` (GCC 13.3, x86-64 Linux, `-O1`), quick and `SB_TEST_FULL=1` runs: 0 ThreadSanitizer reports, 0 failed cases; the free running full run needed at most 2 attempts in a block.
For short blocks, `announceContent` keeps `contentHeld` while `controlPos != 0`. The process loop also holds it during a table crossfade. See `content_announce_stress_16_and_48_frame_blocks` for repeated publication during short blocks.

### Program change with content that is not ready

The [preset swap contract](preset-swap.md#cold-program-requests) defines readiness, scheduling and concurrent edits. Key 61 measurements [m-120](../measurements/README.md#m-120) and [m-121](../measurements/README.md#m-121) cover synchronous loading costs.

- `shell-mpc/tests/program_change_content_host.cpp` holds the worker before commit. The request returns in less than a tenth of the synchronous build time for an equally cold 256-frame table. Before the swap the audio matches continued playback of the previous preset. After the swap it matches a synchronous load from the same voice state. With two requests in flight, only the newest applies.
- `core/tests/test_content_prepare.cpp` checks readiness and bit identity of offline preparation, including Spectral analysis. Forcing synchronous loads, bypassing the serial check or zeroing the Spectral mask breaks the corresponding checks.

### Latency plan of the racks

`FxChain::update` reports `configuredNow ()` true in its derivation path and, in its settled path (nothing in the derivation moved), only when the latency of the chain's own rack
(`rackLatency (rackId, false)` and `(rackId, true)`, read after the modules' own `update`) differs from the one stored by the update before. `SynthEngine::process` derives the latency
plan, the five compensation delays and the reported latency only when the mixer settings changed or a chain says so. A module latency can change with the content or the quality without a
parameter changing; the modules that exist today (limiter look-ahead, the 2x oversampled distortion) change theirs only with a parameter or the oversampling key of the derivation, which the full
pass sees, so the settled comparison is a guard that a future module cannot skip. Test: `core/tests/test_latency_plan.cpp`: two engines (`synth::kSavingLatencyKey` off derives the plan every
period, as before) over a patch with a limiter in Main, an oversampled distortion in Bus 1 and a delay in Bus 2, at the three tiers, through parameter, quality, content, mixer, rack and preset
changes: every block and every `latencySamples ()` is bit identical; 0 derivations in 200 steady blocks against 800 (a derivation per control period); a latency that moves without a
parameter (`setRackLatencyOffsetForTest`) is picked up in one derivation and reported. Mutation: the settled path ignoring the comparison fails `latency_plan_a_latency_that_moves_without_a_parameter_is_picked_up`.

### Voice or effect class of a parameter (block snapshot)

`SynthEngine::process` hands the voices a new epoch (they drop what they derived from the parameters) only when a changed key can be read by a voice. A key is effect only
(`paramIsEffectOnly`, `core/engine/synth_engine.cpp`) when its name has an effect prefix (the groups of the effect chain of `engine_support.cpp`) **and** no voice read table
names its table position: every field of `ParamIndex` (the positions of every key the voice code, the matrix and the engine resolve once), the library oscillator keys (`libKeys`) and the
noise filter key. A later voice parameter that is added to `ParamIndex` or `libKeys` with an effect looking name is therefore voice visible without touching a list. A key a voice reads by a
lookup outside these tables is caught by the source scan: `param_snapshot_a_key_a_voice_reads_is_never_effect_only` takes every string literal of `core/engine/{voice,osc,matrix,env_lfo,dsp}`
that is a parameter key (86 literals in 39 files) and requires it not to be effect only. Behaviour: `param_snapshot_effect_only_keys_*` moves each of the 691 effect only keys alone (a random and an
extreme value) under two voice heavy patches (three unison oscillators with warps, sub, noise, two filters in series, free running / keyed / mono LFOs, eight slots, effects in all racks; and a mono legato
portamento patch) at the three tiers, with notes started and stopped in between, and requires the engine that rebuilds the whole snapshot (`kSavingParamDiff`) and the one that follows the changed keys
to be bit identical (quick: every 8th key, `SB_TEST_FULL=1`: every key). Mutations: `osc3.warp.` added to the effect prefixes and the voice read exemption removed: the heavy poly patch
mismatches at `osc3.warp.type` and the source scan names the four `osc3.warp.*` keys; with the exemption kept the same prefix change passes (the voice read tables protect it).

## Test suite timing

Historical quick/full split benchmark on a shared x86-64 Linux VM (4 vCPU Xeon 2.1 GHz, GCC 13.3, Release, 172 tests). Allow tens of percent noise. Counts and outcomes below describe that snapshot.

- **before -j2**: `ctest -j2` on the tree before the quick / full split: 1171 s real (sum of the test times 2172 s). That run included `release_scripts` (208 s, fails here) and the
  545 s parameter audit scan.
- **alone**: `ctest -j1` without the parameter audit scan, one test at a time (1099 s sum, 171 tests; of which 372 s `output_stage_presets`, 146 s `release_scripts`, 119 s `preset_sanity`,
  98 s `voice_count_gain`).
- Seven binaries were run again by hand alone with `SB_TEST_FULL=1` to get the time of the full coverage.

Tests of 2 s or more (seconds; "alone, full" is the time of the coverage as it was before the split, "alone, quick" the time of the entry of `ctest -LE slow`):

| test | before -j2 | alone, full | alone, quick | result |
|---|---|---|---|---|
| synthyboy_test_output_stage_presets | 362.9 | 372.8 | same | Passed |
| synthyboy_test_voice_opt | 340.9 | 327.6 | 20.0 | Passed |
| synthyboy_test_release_scripts | 207.7 | 145.7 | same | Failed |
| synthyboy_preset_sanity | 150.2 | 118.6 | same | Passed |
| synthyboy_test_voice_count_gain | 96.3 | 98.5 | same | Passed |
| synthyboy_test_filter_savings | 68.8 | 71.9 | 3.8 | Passed |
| synthyboy_test_osc_types | 37.0 | 36.3 | 10.8 | Passed |
| synthyboy_test_fx | 25.4 | 25.1 | 15.0 | Passed |
| synthyboy_tier_bench_evict_flag | 24.8 | 23.8 | same | Passed |
| synthyboy_test_synth_engine | 22.7 | 21.4 | 5.8 | Passed |
| synthyboy_test_filter_pair | 21.5 | 20.6 | same | Passed |
| synthyboy_test_filter_response_rates | 15.2 | 14.9 | 5.8 | Passed |
| synthyboy_test_param_snapshot | 13.9 | 12.9 | 2.2 | Passed |
| synthyboy_test_param_semantics | 11.6 | 13.6 | same | Passed |
| synthyboy_test_rt | 8.8 | 10.1 | same | Passed |
| synthyboy_test_spectral | 7.3 | 7.2 | same | Passed |
| synthyboy_test_clap_content | 6.8 | 6.8 | same | Passed |
| synthyboy_test_filter_response | 6.6 | 6.2 | same | Failed |
| synthyboy_test_filters_extra | 6.4 | 6.5 | same | Passed |
| synthyboy_test_note_storm | 5.0 | 5.3 | same | Passed |
| synthyboy_test_voice | 4.9 | 4.9 | same | Passed |
| synthyboy_test_wt_osc_savings | 4.0 | 3.6 | same | Passed |
| synthyboy_test_state | 4.0 | 4.0 | same | Passed |
| synthyboy_test_fx_makeup | 3.6 | 3.5 | same | Passed |
| synthyboy_test_threads | 3.5 | 3.1 | same | Passed |
| synthyboy_fuzz_smoke | 3.4 | 3.0 | same | Passed |
| synthyboy_test_profile | 3.0 | 3.1 | same | Passed |
| synthyboy_test_wt_osc_shared_decim | 2.7 | 2.9 | same | Passed |
| synthyboy_test_spectral_add_harmonics | 2.8 | 2.8 | same | Passed |
| synthyboy_test_state_content (was test_state_v3) | 2.7 | 2.4 | same | Passed |
| synthyboy_test_fx_worker_race | 2.4 | 2.4 | same | Passed |
| synthyboy_test_compressor_opt | 2.1 | 2.1 | same | Passed |
| synthyboy_test_comb_pitch | 2.0 | 2.1 | same | Passed |
| synthyboy_test_unison_cap | 2.1 | 1.7 | same | Passed |

18 tests were over 10 s under -j2 and made 93 % of the sum (the owner counted 26 in a -j4 run, which inflates every time 2 to 3 times); the 125 tests under 2 s add up to 41 s.

### Tests that fail on this machine (not caused by the load, not changed by the split)

- `synthyboy_py_skin_sync` (`scripts/sync-skin-from-components.py --check`: skin/ equals what `components/` generate): label `slow`, about 32 s alone (24 cases, each compares a mutated copy of skin/ with the generator output, which is generated once per process; the plain command takes about 1.3 s with a warm probe cache, about 6 s on the first run after a header change). Full CTest and the manual CI Python job include it. The quick preset skips it.

- `synthyboy_test_filter_response` is borderline on this machine even alone: `worstMs < 5.0` (thread CPU time, best of 5) measured worst 4.79, 5.34 and 4.71 ms in three runs in a row,
  and failed once in the `ctest -j2` run of the full set (the quick set passed 3 of 3). It has `RUN_SERIAL`, so load from other ctest jobs is not the cause; the limit was not touched.

### Where the time of the heavy binaries goes (seconds per case, alone, `SB_TEST_FULL=1`)

| binary | case | s |
|---|---|---|
| voice_opt (328 s) | `matrix_zero_skip_gives_the_same_deltas_for_every_special_value` (full grid, 2 820 checks of the binary in total) | 219 |
| | `ffloor_on_the_bits_is_std_floor_for_every_pattern` (2^32 patterns) | 28 |
| | `ffloor_on_the_bits_is_std_floor_for_every_pattern_with_flush_to_zero` (2^32) | 20 |
| | `voice_opt_engine_factory_presets_are_bit_identical` | 17 |
| | `voice_opt_engine_random_patches_are_bit_identical` | 10 |
| | `voice_param_read_zero_test_on_the_bits_is_the_float_compare_for_every_pattern` (2^32) | 5.5 |
| filter_savings (72 s) | `..._integer_compares_match_the_float_forms_on_all_bit_patterns` (2^32 sweep) | 65 |
| | `..._diode_ramp_stays_within_half_a_db_of_the_piece_loop` | 6.7 |
| osc_types (36 s) | `render_osc_warp_bake_matches_the_live_warp` | 11 |
| | `osc_warps_odd_even_and_filter` | 7.3 |
| | `osc_spectral_morph_vectors`, `osc_xy_control_warp_axes`, `osc_xy_control_every_granular_axis` | 3.9, 2.1, 1.9 |
| fx (25 s) | `fx_reverb_tails_of_the_six_types`, `fx_svf_styles_2_to_5_vectors` | 6.8, 6.1 |
| engine (21 s) | `engine_is_finite_and_bounded_under_random_patches`, `engine_rt_sequence_is_finite`, `filters_stay_bounded` | 8.8, 6.8, 3.9 |
| filter_response_rates (15 s) | `filter_response_every_model_at_96000_is_finite_and_fast` | 14.8 |
| param_snapshot (13 s) | `param_snapshot_every_parameter_alone_high`, `..._low` | 8.2, 3.9 |

See the [quick and full comparison](#quick-set-and-full-set-workflow) for per-binary check counts.

## Build time (report, same VM, 4 jobs)

- **Full build** of everything `-DSYNTHYBOY_BUILD_TESTS=ON` (560 steps, Ninja `-j4`): 142 s. The compile steps add up to 552 s of CPU, the
  link steps to 11 s; linking is not the problem. A change of `core/tests/test_runner.h` (every test includes it) rebuilds 383 steps: 87 s.
- **ccache**: `SYNTHYBOY_USE_CCACHE` (top level `CMakeLists.txt`; default ON only when ccache is found, a missing ccache is no error, a launcher the caller set is kept) makes it the compiler
  launcher. Measured with ccache 4.9.1: first build in an empty cache 136 s (33 % of the 402 compiles were hits already inside that build: the same source with the same flags is compiled
  for several targets), the same build again in a new, empty build directory 3.6 s. Use it when switching branches or build directories; it does not shorten the edit-compile-run loop of a
  single changed test file.
- **The 5 slowest translation units** (compiled alone, `-ftime-report`; none is over 11 s, so there is no single file to split):   `core/engine/fx/fx_modules.cpp` 10.1 s, `core/tests/test_fx_*.cpp` 9.7 s, `bench/tier_bench.cpp` 8.6 s, `core/engine/voice/voice.cpp` 8.3 s,
  `tools/param-audit/contexts.cpp` 7.5 s. In the three that were profiled, parsing (headers and templates) is 11 to 18 % of the time, optimisation and code generation 79 to 86 %.
- **Unity build or precompiled headers would gain at most the parsing share** (10 to 18 % of the compile time of a file), so they are not worth the loss of isolation. Two cheaper facts:
  `core/tests/test_main.cpp` is compiled once per test executable, 128 times, 28 s of CPU in total (5 % of the compile time; ccache removes it); building it once as an object library would
  remove it without ccache.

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
  [ SKIP-QUICK ] voice_opt random patches: reduced from 80 to 10 (140 check(s) not run), run with SB_TEST_FULL=1
  quick run: 14 heavy case part(s) reduced or skipped, 866 check(s) not run; SB_TEST_FULL=1 runs them all
  ```
  Each binary registered via `synthyboy_add_full_run` in `core/tests/CMakeLists.txt` has a CTest entry `<name>_full` (labels `slow;full`) that runs the same executable with `SB_TEST_FULL=1`; `ctest` includes both in the full selection.
  VM sample from the split. Quick plus skipped checks equals full:

  | binary | before the split | `SB_TEST_FULL=1` | quick run | "not run" in the quick run | alone, full / quick (s) |
  |---|---|---|---|---|---|
  | voice_opt | 2820 | 2820 | 1954 | 866 | 328 / 20 |
  | engine | 3337 | 3337 | 3337 | 0 (the blocks per case are fewer) | 21 / 5.8 |
  | fx | 9263 | 9263 | 8695 | 568 | 25 / 15 |
  | osc_types | 4389 | 4389 | 3536 | 853 | 36 / 10.8 |
  | filter_savings | 361827 | 361827 | 361827 | 0 (a strided 2^32 sweep) | 72 / 3.8 |
  | param_snapshot | 81 | 81 | 81 | 0 (every 3rd parameter) | 13 / 2.2 |
  | filter_response_rates | 5359 | 5359 | 1579 | 3780 | 15 / 5.8 |

  What the quick run does: a strided sample of the exhaustive 2^32 float sweeps (every 257th pattern and, as no stride may skip an off by one, the neighbourhood of the constants of the code
  under test and of every binade boundary; the one pattern mutation of `flushDenormal` and the one pattern mutation of `ffloorBits` of the overlap report are caught in the quick run), every
  29th combination of the matrix grid, fewer random patches / presets / blocks, every Nth row of the reference tables, and five whole cases of `osc_types` left out. Release verification uses the full set.
- **A new heavy case**: use `sbtest::quickScaled (what, fullValue, quickValue, skippedChecks)` for an amount of work (it returns `fullValue` with `SB_TEST_FULL=1`, otherwise `quickValue`, and
  prints the line) or `if (sbtest::skipInQuick (what, skippedChecks, reason)) return;` at the top of a case; register the binary with `synthyboy_add_full_run (<target>)` in
  `core/tests/CMakeLists.txt`. `skippedChecks` is `full - quick` measured with `./<binary> <case>` with and without `SB_TEST_FULL=1`; the two sums must stay equal to the full count.
  Under a sanitizer or `SBTEST_INSTRUMENTED=1` the existing `sbtest::instrumented ()` reduction is still used first.
- **Only the tests of a changed area**: `ctest --test-dir build -R <regex>`, with `-j4`. The quick entry only: anchor it, `-R '^synthyboy_test_voice_opt$'`; both entries: `-R voice_opt`.
  Examples: filters `-R 'filter|diode|filters_extra|filter_pair'`, oscillators `-R 'osc|wt_osc|content_opt|lib_'`, effects `-R 'fx|fxopt|alias|compressor'`,
  voice and matrix `-R 'voice|param_snapshot|engine'`. One case of one binary: `build/core/tests/synthyboy_test_voice_opt <part of the case name>` (add `SB_TEST_FULL=1` for the
  full case).
- See [parallel rules](#parallel-rules) for timing cases. On the four-vCPU benchmark VM, use `-j2`. At `-j4`, some 5–25 s tests took 2–3 times longer and `tier_bench_evict_flag` exceeded 120 s (24 s alone, timeout 240 s).
- **ASan / UBSan and TSan: `scripts/test-sanitizers.sh [asan|tsan|all]`** (`--help`; builds only the selected test targets in `build-asan` / `build-tsan` and runs them: ASan + UBSan on `threads`, `fuzz_smoke`, `fx_worker_race`, TSan on the two thread tests `threads` and `fx_worker_race`; `--regex` selects other tests, e.g. `--regex voice`). The instrumented binaries are 5 to 20 times slower and set `sbtest::instrumented ()`, which reduces the work of the
  thread and engine tests by itself):
  ```sh
  cmake -S . -B build-asan -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
        -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer"
  cmake --build build-asan && ctest --test-dir build-asan -j2 -LE slow --output-on-failure
  ```
  Use `-R` for a requested subset. For release coverage include the slow `_full` entries.
  TSan: the same with `-fsanitize=thread`, `-R 'threads|fx_worker_race|helper_thread'`. On a Linux host with a high ASLR entropy the runtime needs `sudo sysctl vm.mmap_rnd_bits=28`.

### Result after the split (same VM, `ctest -j2`)

- Quick set (`ctest -j2 -LE slow`, 153 tests): 85.4, 86.0 and 84.2 s wall, all 153 pass; the sum of the test times is 165 s. The same selection of tests before the split (166 tests,
  the 6 that carried the label then left out) added up to 967 s (under -j2, so about 480 s wall at the best).
- Full set (`ctest -j2`, 179 tests, the 7 `_full` entries included): 1160 s wall against 1171 s before the split; the full set does the same work as before plus the quick entries of the
  seven binaries (about 70 s of test time), so it is not shorter; what changed is that most of it no longer has to run in the development loop. 174 of 179 pass; the failures were  machine reasons (`filter_response` once, `release_scripts`), a CPU ratio test that no longer exists and two entries that no longer exist.
- `ctest -LE audit` leaves out both [parameter audits](../../tools/param-audit/CMakeLists.txt); see [local checks](#which-check-runs-when) for coverage.

## Native selection and loading contracts

The Voice proxies read one kValue snapshot for both coordinates and the selected parameter. Writes require a live reported revision of the current preset. The choice_list_host test covers the full selection matrix, hidden page, unreported link, preset mismatch and suspension.

See [preset swap](preset-swap.md#cold-program-requests) for scheduling and failure handling. The program_change_content_host test uses the public content decoding API for cache configuration and slot readiness. Its normal asynchronous path does not induce thread-launch failure.

Voice and Filter use `PresetCellBank`. Exercise both delayed host writes and list selection across a change of preset, including a new preset that reuses the same target. Inactive Filter cells must refresh their readout source while refusing edits. The compiled plugin supplies the indirect Voice and Filter targets to the host map. Check the generated table with `python3 tools/host-param-map/host_param_map.py doc --check --plugin "$PLUGIN"` and the index order with `python3 scripts/host-list-lock.py check`. The removal preflight and renumbering tools share `scripts/host_references.py` for both Parameter strings and numeric Q-Link entries.

Use `python3 scripts/check-skin-overlap.py skin/TUI.json --active` for coincident input rectangles. Independent gates still require checking their producers. In the full LFO/RND editor the dedicated picker owns Add when supported, while Play uses the shared opener. Check both with the last modulation slot free and again with every slot occupied.

The internal review lists each group returned by `check-skin-overlap.py --stacks`. The active-overlap test compares the owner, bounds, type and member names against that table and requires a reason for each retained group. A new group needs a review even when the gates are exclusive. Use the same host map for the module, generated skin, archive and device tests. An old index may now name a different control.
