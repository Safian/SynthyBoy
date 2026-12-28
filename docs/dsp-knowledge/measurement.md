# Measuring performance

## Facts

- **A single device run cannot be compared with an older run.** On the MPC Key 61 the same
  binary gave 0.6 and 1.6 blocks for the same worst note-on block within one session
  (Acid Saw Reso; MPC process CPU share 17 % -> 8 %, load 2.1 -> 1.3,
  clock 1608 MHz and temperature unchanged).
- **The rule: interleaved A/B/A** (A1 B1 A2 B2 A3) in one session, the device quiet (nobody
  playing, no install running). A difference counts only when every A run is on one side of
  every B run and the gap is several times the spread.
- **Worst-block values are noisy:** about +-1 ms (+-0.3 blocks of 2.9 ms) between two runs of
  the same binary; p99 moves at most about 0.2 ms. Decisions on worst blocks need 3-5 runs per
  variant.
- **Section means are stable:** the filter section mean per block spreads 0.002-0.005 ms over
  runs, so a 0.04 ms (5 %) change is clear.
- **Mac timing does not predict the Cortex-A17:** a change that is neutral on an M-series core
  (wide out-of-order) can matter on the A17, and the reverse. Use the Mac only to check that nothing got grossly slower.
- **Bench setup on the Key 61:** `synthyboy_tier_bench` armv7 static, core 3 (kernel-isolated),
  config `low`, performance governor at the [measured clock](../measurements/README.md#m-015).

## Decisions

- Device timing claims in plans, commit messages and TODO carry the method (A/B/A, runs) and
  the spread. Single-run numbers are labelled as such.

## Thermal limits and the run rule (XL, read-only)

- XL (RK3588): zones package, bigcore0, bigcore2, littlecore, center, gpu, npu (step_wise). Passive trips at 85 C on bigcore0, bigcore2, littlecore and gpu; the center zone has two ACTIVE trips (75 C and 85 C: the pwm-fan, cooling device0, max state 3); every zone has a critical trip at 115 C. Cooling devices: pwm-fan, cpufreq cpu0 / cpu4 / cpu6 (max 4 / 6 / 6), devfreq gpu (max 7). Idle-ish reading 62.8-64.7 C (load average 3), fan state 0.
- GPU devfreq (`fb000000.gpu`): simple_ondemand, [m-026](../measurements/README.md#m-026) in 100 MHz steps.
- Rule for every device run: record the start and end temperature of all zones; stop the run and cool down if any zone comes within 10 C of its first passive trip point: XL 75 C (the fan's first active trip is also 75 C), Key 61 85 C ([project limit](platform-key61.md#thermal-limits-read-only), no passive trip).

## Overlay thread split on the Key 61

- Measured with an instrumented package (CPU scope timer per section, overhead about 0.25 pt of a core): the sb-overlay thread costs 5.4-9.7 % of one core, the helper 5-7 %; the FFT is 40 % of the thread on Macros (2.7 pt of a core), 0 elsewhere; `view.update` + `describe` are 45-88 % of the thread; about 83 % of a Macros / FX picture's wall time is `glFinish` (GPU-bound).
- A GPU-compute FFT is not worth it: it would save at most 2.7 pt of a core and adds driver CPU and latency.


<a id="block-snapshot-after-one-changed-parameter-mac-host"></a>

## Block snapshot after one changed parameter

The reference rebuilds the entire snapshot. The optimized engine compares loaded values and rebuilds only affected dependencies: the matrix only for a `modNN.*` parameter or new content (`ModMatrix::compile` reads nothing else), the tuning table only for `master.tuning.{scale,a4}` or new content, the voice caches (`baseEpoch`) according to the [voice read tables](testing.md#voice-or-effect-class-of-a-parameter-block-snapshot). The FX budget and the effect update still run on every changed block. `test: core/tests/test_param_snapshot.cpp` (every table entry changed alone at tiers low and high, a random walk with content resets and note on/off, a whole-preset load, the rebuild counters) compares each block bit for bit with the full rebuild (`kSavingParamDiff`).

## Silent effect racks

- **The silent rack rule holds at every tier.** `FxChain::process`: a rack whose input has been exactly zero and whose output has stayed below -120 dBFS (peak under 1e-6) for 20 s, with no fade or reorder in progress, is not run. Its output is its zero input; a skipped block advances the free running phases of its modules (`FxChain::idleRack`: the LFOs of Chorus, Flanger and Phaser) and leaves the rest of the state as it is; the first block with a non zero input runs the rack again. What changes in the sound at tiers medium and high: a tail below -120 dBFS is cut to exact zero 20 s after it got there, and a rack that slept wakes with the delay line contents it fell asleep with (below -120 dBFS) instead of what 20 s more of decay would have left. Nothing changes before the rack sleeps (bit for bit) and a rack whose tail is above -120 dBFS never sleeps. `test: core/tests/test_fx_*.cpp fx_silent_rack_sleeps_after_the_hold_at_every_tier_and_wakes_as_the_idled_chain, fx_silent_rack_with_a_tail_above_minus_120_dbfs_never_sleeps, fx_silent_rack_rule_leaves_a_module_with_mix_0_as_it_was_at_medium_and_high, fx_asleep_readout_follows_the_silent_rack_rule_at_every_tier`. The per module mute (a module whose mix is exactly 0 is not processed) stays a rule of the Control economy group.
  - Host cost of the idle engine with and without the rule: [m-110](../measurements/README.md#m-110) (`synthyboy_bench --idle --warmup 21`, the reference by `--no-fx-silent-skip` = `kSavingFxSilentRack`).
  - The display reads which racks sleep from `LiveValues::fxAsleep` (bit 0 Main, 1 Bus 1, 2 Bus 2; `IEngine::copyReadout`): one atomic written by the audio thread when a bit changes; a bypassed rack and a rack with nothing on report 0.
  - Device idle CPU of a silent instance with a Reverb and a Delay on: [m-156](../measurements/README.md#m-156).

## Sub voice isolation

The current Sub type forces a single voice with zero unison spread so its six built-in waveforms retain the expected level. See [oscillator implementation](../../core/engine/osc/wt_osc.h) and the [oscillator reference](../usermanual/en/oscillators.md#sub-the-sub-type).

## Paced sweep and resource readiness

Separate CPU throughput from waveform reproducibility. The isolated benchmark submits blocks as fast as possible. On model changes `synth_engine_params.cpp` can wake the FX worker to build missing filter resources. `drainVoicePendingBatches` receives them at block boundaries. Thread progress relative to an unpaced render can vary.

The same binary can render different samples across launches when the helper thread adopts resources at different blocks: [Key](../measurements/README.md#m-1073), [XL](../measurements/README.md#m-1074), [XL repeat](../measurements/README.md#m-1075). Limiting host writes to direct engine keys keeps the difference ([Key](../measurements/README.md#m-1076), [XL](../measurements/README.md#m-1077)). Giving the helper time after model changes removes it ([Key](../measurements/README.md#m-1078), [XL](../measurements/README.md#m-1079)). The handoff traces ([Key](../measurements/README.md#m-1106), [XL](../measurements/README.md#m-1107)) count inter-callback worker events toward the following callback. No handoff coincides with the slow interval of the [voice analysis](voice-control.md#voice-count-and-block-cost).

In accelerated renders the adoption block of an extra filter can differ between runs, and the first differing sample can fall there ([Key](../measurements/README.md#m-1108), [XL](../measurements/README.md#m-1109)). [FilterUnit](../../core/engine/voice/filter_unit.h) writes zeros to that branch until both channels exist. Matching adoption blocks give identical PCM ([XL](../measurements/README.md#m-1110)). Accelerated rendering is not guaranteed to be deterministic. The uninstrumented [Key](../measurements/README.md#m-1111) and [XL](../measurements/README.md#m-1112) runs measure the whole plugin separately.

For waveform comparison schedule the start of each sweep block from a single monotonic origin plus block index times frames divided by sample rate. Sleep only in the external harness before the block. Compare every output byte within one device. The [Key](../measurements/README.md#m-1080) and [XL](../measurements/README.md#m-1081) paced runs matched. The pre-sleep lateness check does not measure wakeup jitter or establish host deadline compliance.

## Thread time, memory and scheduling

Use a paced companion run for the release sweep. Pin only the test process at launch and keep the normal helper policy for the release comparison. Sample thread CPU and monotonic wall time around events and processing, with output writes outside the interval. Use paired per-block differences for elapsed time off CPU. Subtracting separate percentiles would compare potentially different blocks. Sample thread context switches and faults around the interval. Compare only complete per-thread hardware counters within a device. L1 data reads and misses include probe overhead and do not measure DRAM traffic or retained heap size.

CPU and elapsed percentiles vary across runs, particularly on Key ([Key](../measurements/README.md#m-1125), [XL](../measurements/README.md#m-1126)). The throughput benchmarks ([Key](../measurements/README.md#m-1121), [XL](../measurements/README.md#m-1122)) use the thread clock, so scheduling alone cannot explain a CPU threshold failure.

Moving all existing test helpers to a different core ([Key](../measurements/README.md#m-1127), [XL](../measurements/README.md#m-1128)) and excluding the render core only for the display thread ([Key](../measurements/README.md#m-1129), [XL](../measurements/README.md#m-1130)) changed elapsed times inconsistently across devices. The host can render on multiple cores. Keep normal helper placement. Sleeping after a display tick to collect more updates barely changed display switch counts ([Key](../measurements/README.md#m-1123), [XL](../measurements/README.md#m-1124)). Keep the existing wake policy.

### Where the slow blocks occur

The [Key 61 ranking](../measurements/README.md#m-1131) repeatedly points to the overlap of EMS Ladder and Phaser under polyphony, plus a note retrigger. The [XL ranking](../measurements/README.md#m-1132) is less concentrated there. The model labels come from an earlier aligned trace with identical PCM. They identify a workload, not an individual culprit. The [EMS loop](../../core/filters-extra/src/stage_filter.cpp) and [Phaser pair](../../core/engine/voice/classic_filters.h) carry feedback state across samples. Removing stages or updating that state less often would change the sound. The slow Key blocks execute substantially more instructions and reads. Scheduling adds variability, but the thread CPU cost persists even when time off CPU is excluded.

Keep the [Key limitation](../VERSIONS.md#known-limitation-on-mpc-key-61) visible during alpha. Verify the packaged plugin in a busy project before publishing. Measure both filters separately inside the same blocks before changing either algorithm.

### Multiple instances

The [Key 61](../measurements/README.md#m-1135) and [XL](../measurements/README.md#m-1136) serial sweeps place every instance on one thread. Compare thread time with elapsed time to separate processing cost from time off CPU. On Key 61, the smaller multi-instance load occasionally ran late despite staying inside the CPU budget. At the largest load the computation itself exceeded the deadline. XL stayed inside both limits.

The [Key 61 project](../measurements/README.md#m-1137) and [XL project](../measurements/README.md#m-1138) use distinct presets and MIDI chords. The operating system reports the sum across all MPC threads, including the host. A total above one core is possible. Use the paired stopped reading as context. The [Key 61](../measurements/README.md#m-1164) and [XL](../measurements/README.md#m-1165) automation replays include internal stereo recordings. Neither contains a silent or repeated block. The relative timing shifts between takes are transient. Test the physical output separately to cover the downstream audio path.
