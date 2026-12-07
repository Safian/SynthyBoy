# Performance

Measurements for SynthyBoy, from the desktop benchmark to the MPC Key 61 and XL. Every number on a topic page has its evidence next to it: a measurement with its device, date and method, a source that was opened, or a test in the repository.

## Where to look

| Page | What it covers |
| :--- | :--- |
| [Measurement table](measurements/README.md) | Every number as a linkable row (`m-001` …): device, condition, method, evidence |
| [Measurement rules](dsp-knowledge/measurement.md) | A/B/A runs, drift, spread, what a number is worth |
| [Key 61 and XL platform](dsp-knowledge/platform-key61.md) | CPU, memory and cores of the two devices; what is fast and slow on the Cortex-A17 |
| [FX cost budget](dsp-knowledge/fx-budget.md) | Per-effect cost on the Key 61 and how the budget admits effects |
| [MPC display pipeline](dsp-knowledge/mpc-display.md) | The host's display path, page-loading latency and the plugin's overlay |
| [Vector paths](dsp-knowledge/vector-paths.md) | Each NEON path, its scalar reference and its bit-identity test |
| [Denormals](dsp-knowledge/arm-denormals.md) | Flush-to-zero protection on ARM32 and AArch64 |

The desktop benchmark below measures a different workload and serves as a development check, not as a device result.

## How

`bench/bench_engine.cpp` (`synthyboy_bench`, built with `SYNTHYBOY_BUILD_TESTS`): renders `--seconds` of audio (after one
second of warm-up) in blocks of `--block` frames through an engine, with `K` held notes (keys spread over five octaves,
velocities 0.6 .. 1.0) that are released and retriggered every second, and measures the time spent inside `IEngine::process()`
for every block (`std::chrono::steady_clock`). Real-time factor = audio seconds / seconds in `process()`. It prints the requested
configuration (K voices, everything else at full quality) and then one run per quality tier with that tier's quality (voices
8 / 16 / 32, unison cap 4 / 8 / 16, oversampling 1x / 2x / 2x, interpolation, bypassed effects: core/include/synthyboy/quality.h),
for two patches. Nothing is asserted.

* **default patch**: the table's defaults: one saw oscillator, one voice, filter 1 (Digital, 12 kHz), master -12 dB, no effects.
* **heavy patch**: three oscillators (saw, square, saw-to-square with the Vocode morph) with 7 unison voices each, two filters in series
  (Ladder + Analog), three LFOs and one envelope routed through the modulation matrix (5 slots), all nine effects on. On the low tier
  the unison cap (4) and the bypassed reverb and flanger make it cheaper than the same patch on the others: that is the point of the tiers.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
build/bench/synthyboy_bench --seconds 10          # both patches (--patch default | heavy | both)
```

The desktop defaults are 44.1 kHz, 128 frames per block and flush-to-zero on supported architectures.

## Device measurement protocol (`synthyboy_tier_bench`, `synthyboy_pmu_probe`)

The options of `bench/tier_bench.cpp` are listed by `--help` and the CSV columns are written by `--csv` (41 columns: configuration and timings, run health, hardware counters, cache coldness); both are read from the source, not repeated here. Evidence folders live under `.hw-local/mpc-perf/` next to the checkout. What a run needs:

- **Read-only probe first**: kernel, online and isolated CPUs, governor, thermal zones, the RT throttle (`sched_rt_runtime_us` / `sched_rt_period_us`), `perf_event_paranoid`, `CONFIG_PERF_EVENTS` and `CONFIG_SCHEDSTATS`, and the scheduling of the host's audio threads. The measuring thread is pinned to an isolated core (`--core`), optionally under `SCHED_FIFO` (`--rt N --rt-require`), with `--rt-gap` (default 12 ms every 64 blocks) so the kernel RT throttle never stalls it. Never stop the host process on the XL while a project is open.
- **A run is valid or it is dropped** (`valid = 0`, never averaged in, gate exit code 3 `GATE-INVALID`): `stall` (a block over 12 budget blocks), `run-delay` (run queue wait over 0.2 % from schedstat), `freq` (clock dropped by more than 2 %), `majflt` (major page faults while timed), `temp` (over 80 C). An invalid run is repeated up to `--retry-invalid` times.
- **Noise floor**: an A/A run of two copies of one binary in ABBA order, 20 passes (10 pairs), accepted when the 97.9 % interval of the paired ratio lies inside [0.99, 1.01] for at least 11 of 12 loads; otherwise `min-gain` is raised to the measured half-width.
- **A/B comparison**: `A B B A ...`, every pass a fresh process, K = 10 pairs, the ratios' order-statistic interval [rho(2), rho(9)] covers 97.9 %. With min-gain g (0.01 or the noise floor): `GAIN` when rho(9) < 1 - g, `REGRESSION` when rho(2) > 1 + g, otherwise `NO-CHANGE-PROVEN`. A gain is claimed only when both the milliseconds and the PMU cycles show it. The rules for what a number is worth are in [Measurement rules](dsp-knowledge/measurement.md).
- **Hardware counters** (`--pmu compute|cache`): valid when `pmu_scaling == 1.000` (no multiplexing); the read overhead (median block with and without `--pmu`) must stay within one point. If block time drifts between days but `cycles_mean` does not, the cause is the CPU clock; if both drift, memory layout or caching changed.
- **Regression gate**: a 3-pass run against a 5-pass baseline fails when p99 or median rise above `base * (1 + max(0.03, 2 * spread)) + 0.5` points, the max block above `base * (1 + max(0.10, 2 * spread)) + 2.0` points, blocks over 100 % above `base * 1.2 + 2`, `rss_kb` above `base * 1.05`, any major fault, or any new minor fault after warm-up.
- **Loads**: `worst` (3 oscillators x 16 unison, morph, warp, 9 effects), `heavy` (`bench/heavy_patch.h`), `basic` (the table default: one saw oscillator, one digital filter, 32 voices), `dist:<type>`, `warp:<type>:<amount>`, or a factory preset by name or path; `SET12` is the 12-load suite (synthetic extremes plus factory presets of pads, basses, leads and vocal sounds), `SET6` the quick one. `--modules` measures every module's cost as `median(case) - median(basic)`.
- **Cross build, A/B/A and test reports on a device**: `scripts/device-bench.py` (`--help`): `build ARCH OUT TARGET...` cross builds the bench and test targets (static libstdc++, dynamic glibc like the plugin), `run DEVICE OUT --bin NAME=FILE --abba LABEL BIN ROUNDS ARGS_A ARGS_B` takes the device lock, stages the binaries and `content/` under `/tmp/measure-round` of the device, runs A B A per round, writes one output file per run and removes the stage, `summary DIR LABEL...` gives the A and B ranges and whether every A lies on one side of every B. The savings that exist as switches (`core/include/synthyboy/measure_switch.h`) are switched off by `synthyboy_tier_bench --no-sw MASK`; `scripts/bench-preset.py` derives a bench load (parameters, modulation routes) from a factory preset.
- **Key 61 note-on comparison**: `.hw-local/mpc-perf/noteon-burst/run-noteon-burst.sh LABEL BASELINE_BINARY CANDIDATE_BINARY` stages the content once, holds one device lock and runs baseline, candidate, baseline.
