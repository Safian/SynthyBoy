# Performance

Measurements for SynthyBoy, from the desktop benchmark to the MPC Key 61 and XL. Every number on a topic page has its evidence next to it: a measurement with its device, date and method, a source that was opened, or a test in the repository.

## Where to look

| Page | What it covers |
| :--- | :--- |
| [Measurement table](measurements/README.md) | Every number as a linkable row (`m-001` …): device, condition, method, evidence |
| [Measurement protocol](perf/README.md) | How device runs are made: workload, device, sampling limits, spread, read-only probes |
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
build/bench/synthyboy_bench --engine own   --seconds 10          # both patches (--patch default | heavy | both)
```

The desktop defaults are 44.1 kHz, 128 frames per block and flush-to-zero on supported architectures.
