# Measuring performance

## Facts

- **A single device run cannot be compared with an older run.** On the MPC Key 61 the same
  binary gave 0.6 and 1.6 blocks for the same worst note-on block within one session
  (5ef901c8 binary, Acid Saw Reso; MPC process CPU share 17 % -> 8 %, load 2.1 -> 1.3,
  clock 1608 MHz and temperature unchanged).
- **The rule: interleaved A/B/A** (A1 B1 A2 B2 A3) in one session, the device quiet (nobody
  playing, no install running). A difference counts only when every A run is on one side of
  every B run and the gap is several times the spread. `measured: abba-results.md, c1-abba-results.md`
- **Worst-block values are noisy:** about +-1 ms (+-0.3 blocks of 2.9 ms) between two runs of
  the same binary; p99 moves at most about 0.2 ms. Decisions on worst blocks need 3-5 runs per
  variant. `measured: budget-sweep-results.md`
- **Section means are stable:** the filter section mean per block spreads 0.002-0.005 ms over
  runs, so a 0.04 ms (5 %) change is clear. `measured: c1-abba-results.md`
- **Mac timing does not predict the Cortex-A17:** a change that is neutral on an M-series core
  (wide out-of-order) can matter on the A17, and the reverse (diode pair loop: Mac
  2.29 -> 2.27 %, device pending). Use the Mac only to check that nothing got grossly slower.
- **Bench setup on the Key 61:** `synthyboy_tier_bench` armv7 static, core 3 (kernel-isolated),
  config `low`, performance governor at the [measured clock](../measurements/README.md#m-015). See [note-on comparisons](../PERFORMANCE.md) for `run-noteon-burst.sh`.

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


## Mac bold-cut overlay timings

The Apple M5 Pro benchmark compared gallery revisions with native and opaque fallback paths. The fixture uses the production Controller and times its `IView::update` and `IView::describe` calls. LFO and FX show the clearest reductions. The Play edit series overlaps and the Filter edit cost varies across runs. Draw calls to the stock host, VST report traffic and physical GPU time are outside this measurement.

## Key 61 Voice and Master page resources

The baseline 40 alternating footer taps had 53 MPC threads, 72 open descriptors and 265 mappings at every sample. Anonymous PSS returned to 761,820 KiB after settling. The display helper kept one thread. During the 47.43 s switching interval the MPC main thread consumed 33.23 s of CPU and the in-process overlay thread consumed 1.69 s. These process-level samples cannot identify allocations inside individual host widgets.

With the same native skin, a two-second C4 and its release generated 207 unbound LFO/spectrum host notifications on Voice and 204 on Master in the diagnostic baseline. Both counts fell to zero with the packaged-skin default. Master still published its live native values. Both pages were quiet during their initial four-second idle windows. Each group change sent one metadata notification and 16 Q-slot values. MPC then requested parameter names and display strings across the plugin. Incoming dispatcher reads are counted separately from outgoing automation. Opt-in debug traces record them as `ui-reads` and `ui-send`.

Raw process samples, package hashes, phase timestamps and notification logs are kept with the device evidence outside this repository.

On the installed fix, the repeated 40-tap run ended at its starting RSS (905,796 KiB) and anonymous PSS (761,980 KiB), with 53 host threads and 72 descriptors at every sample. The helper retained one thread and 7,488 KiB anonymous PSS. The host main thread accumulated 37.77 CPU seconds during 47.57 seconds of switching. The samples identify the busiest thread but do not distinguish its host layout, painting or data-loading costs.

## Parameter key lookup (Mac arm64)

Against baseline `c06ac6f3`, an optimized C++17 microbenchmark searched all 2,637 keys 32 times per sample, checking pointer identity. Two alternating baseline/changed pairs with four samples each took 183–240 ms per baseline sample and 1.9–6.1 ms using the existing ID index with a final string comparison. This measures key lookup alone. The parameter suite verifies every table entry and rejects an unknown key with the same hash as a real key.

<a id="block-snapshot-after-one-changed-parameter-mac-host"></a>

## Block snapshot after one changed parameter (Linux VM)

The reference rebuilds the entire snapshot. The optimized engine compares loaded values and rebuilds only affected dependencies: the matrix only for a `modNN.*` parameter or new content (`ModMatrix::compile` reads nothing else), the tuning table only for `master.tuning.{scale,a4,mts}` or new content (a live MTS-ESP source is queried every block, and disconnection restores local tuning once without repeated table rebuilds while offline), the voice caches (`baseEpoch`) according to the [voice read tables](testing.md#voice-or-effect-class-of-a-parameter-block-snapshot). The FX budget and the effect update still run on every changed block. `test: core/tests/test_param_snapshot.cpp` (every table entry changed alone at tiers low and high, a random walk with content resets and note on/off, a whole-preset load, the rebuild counters) compares each block bit for bit with the full rebuild (`kSavingParamDiff`).

Measured on an x86-64 Linux VM (no Cortex-A17 or A76 timing), tier low, 44.1 kHz, 128 frames, Pad "Bowed MPE Strings" (about 70-90 us per block), pinned to one core, both engines in one process, the order alternating every iteration, 6,000 pairs per run, 3 runs. Paired cost of the changed block over the steady block before it, median of the run medians (range of the three runs):

| Changed parameter | full rebuild (before) | incremental (after) |
|---|---|---|
| 1 effect parameter (`reverb.mix`) | 4.8 us (4.7-5.6) | 1.8 us (1.8-2.1) |
| 1 voice parameter (`filter1.cutoff`) | 5.8 us (5.0-6.0) | 4.5 us (3.8-4.5) |
| 1 matrix slot parameter (`mod01.amount`) | 4.3 us (4.3-5.4) | 4.3 us (4.3-5.5) |

The gain is 3 us for an effect parameter and 1.3 us for a voice parameter; a slot parameter still compiles the matrix (no change by design). What remains of the 1.8 us for an effect parameter is the 2,637 comparisons, the FX budget evaluation and the effect and master updates, which run on every changed block. Across-process A/B/A runs of the old and the new binary on a 40 us block were dominated by VM noise (steady blocks differed by 10 us) and decide nothing. Bit identity against the old binary: 62 presets x tiers low / medium / high with 1-3 random parameters changed per block and a content reset every 97 blocks, identical hashes; a comparison of the `.hash` files of the two render folders on the 34 renders of the Bass presets at tier low: identical.

## The idle engine, the idle global LFOs and silent racks (x86-64 Linux VM)

measured: GCC 13.3 Release, 4 vCPU Xeon 2.1 GHz shared with other builds, `SynthEngine::process`, 48 kHz, 128 frame blocks, tier medium, no note, CPU time of the thread, minimum of 15 runs of 4000 blocks
(a scratch program, not in the repo; every number has tens of percent of noise).

- An engine with the default patch costs 2.0 to 2.1 us per block (four control periods). With the ten global LFOs and the four random LFOs of `SynthEngine::controlTick` not stepped (a temporary
  `getenv` switch, then removed) it costs 1.9 us: stepping the idle global LFOs is about 0.15 us per block, 0.005 % of the 2.9 ms of a 128 frame block at 44.1 kHz. A skip would have to keep what the
  stepping makes visible later: the free running phase that a voice reads at its start and a global slot reads while no voice sounds (`globals.lfoPhase`), the state of the mono LFO cores, and the
  random LFOs (`RandomLfo::advance` draws from a generator and integrates the Lorenz and Rossler styles step by step; there is no closed form). A closed form of the phase alone
  (`phase + n * rate * dt`) is not bit identical: the engine adds one float increment and wraps every period, and the rate follows the tempo and the last note of every period. It is not done.
- The same engine with oscillator 1 on, a Reverb in the Bus 1 rack and a Delay in the Bus 2 rack and no note (silent inputs) costs 49.8 us per block: the racks ran on zeros at tier medium and high
  then (at tier low `FxChain::process` skipped a rack whose input was exactly zero and whose output stayed below -120 dBFS, which is not bit identical). A skip that is bit
  identical needs a proof that the state of every module of the rack is exactly zero and stays so (a reverb or delay tail only decays towards zero, and the latency delays `IntDelay` still hold their
  last input): not available.
- **The silent rack rule holds at every tier.** `FxChain::process`: a rack whose input has been exactly zero and whose output has stayed below -120 dBFS (peak under 1e-6) for 20 s, with no fade or reorder in progress, is not run. Its output is its zero input; a skipped block advances the free running phases of its modules (`FxChain::idleRack`: the LFOs of Chorus, Flanger, Phaser and of the Reverb tail) and leaves the rest of the state as it is; the first block with a non zero input runs the rack again. What changes in the sound at tiers medium and high: a tail below -120 dBFS is cut to exact zero 20 s after it got there, and a rack that slept wakes with the delay line contents it fell asleep with (below -120 dBFS) instead of what 20 s more of decay would have left. Nothing changes before the rack sleeps (bit for bit) and a rack whose tail is above -120 dBFS never sleeps. `test: core/tests/test_fx_*.cpp fx_silent_rack_sleeps_after_the_hold_at_every_tier_and_wakes_as_the_idled_chain, fx_silent_rack_with_a_tail_above_minus_120_dbfs_never_sleeps, fx_silent_rack_rule_leaves_a_module_with_mix_0_as_it_was_at_medium_and_high, fx_asleep_readout_follows_the_silent_rack_rule_at_every_tier`. The per module mute (a module whose mix is exactly 0 is not processed) stays a rule of the Control economy group.
  - Host cost of the idle engine with and without the rule: [m-110](../measurements/README.md#m-110) (`synthyboy_bench --idle --warmup 21`, the reference by `--no-fx-silent-skip` = `kSavingFxSilentRack`).
  - The display reads which racks sleep from `LiveValues::fxAsleep` (bit 0 Main, 1 Bus 1, 2 Bus 2; `IEngine::copyReadout`): one atomic written by the audio thread when a bit changes; a bypassed rack and a rack with nothing on report 0.
  - Device idle CPU of a silent instance with a Reverb and a Delay on: [m-156](../measurements/README.md#m-156).

## Sub oscillator vs a wavetable oscillator in the sub role (Key 61)

- At 8 voices, tier low, the Sub (sine) adds 0.083 ms to the mean block time; Osc C in the same role (sine table, transpose -12, unison 1, no warp) adds 0.095 ms: 0.012 ms more (15 % more than the Sub, 0.4 % of the 2.902 ms block budget). With unison 7 that oscillator adds 0.205 ms. Interleaved, five runs per variant, no overlap between the variants, spread 0.002 .. 0.005 ms.
- The two loads in this comparison use one oscillator as a sub. The result does not generalize to four heavily warped oscillators.

## Sub voice isolation

The current Sub type forces a single voice with zero unison spread so its six built-in waveforms retain the expected level. See [oscillator implementation](../../core/engine/osc/wt_osc.h) and the [oscillator reference](../usermanual/en/oscillators.md#sub-the-sub-type).

## Paced sweep and resource readiness

Separate CPU throughput from waveform reproducibility. The isolated benchmark submits blocks as fast as possible. On model changes `synth_engine_params.cpp` can wake the FX worker to build missing filter resources. `drainVoicePendingBatches` receives them at block boundaries. Thread progress relative to an unpaced render can vary.

The [Key control](../measurements/README.md#m-1073) matched. The [XL comparison](../measurements/README.md#m-1074) and [repeat](../measurements/README.md#m-1075) exposed different samples even across launches of the same binary. Limiting host writes to direct engine keys preserved this distinction on [Key](../measurements/README.md#m-1076) and [XL](../measurements/README.md#m-1077). Giving the helper time after the model changes stabilized [Key](../measurements/README.md#m-1078) and [XL](../measurements/README.md#m-1079). The [Key trace](../measurements/README.md#m-1106) and [XL trace](../measurements/README.md#m-1107) record request, completion and adoption against sweep block indices. Inter-callback worker events count toward the following callback. Neither handoff coincided with the slow interval identified by the [voice analysis](voice-control.md#voice-count-and-block-cost).

In the accelerated [Key](../measurements/README.md#m-1108) and [XL](../measurements/README.md#m-1109) runs the first differing XL sample aligned with the earlier of two adoption times for the second extra filter. [FilterUnit](../../core/engine/voice/filter_unit.h) writes zeros to that branch until both channels exist. The [XL timing control](../measurements/README.md#m-1110) matched the adoption blocks and restored identical PCM. This does not guarantee deterministic accelerated rendering. The uninstrumented [Key](../measurements/README.md#m-1111) and [XL](../measurements/README.md#m-1112) runs measure the whole plugin separately.

For waveform comparison schedule the start of each sweep block from a single monotonic origin plus block index times frames divided by sample rate. Sleep only in the external harness before the block. Compare every output byte within one device. The [Key](../measurements/README.md#m-1080) and [XL](../measurements/README.md#m-1081) paced runs matched. The pre-sleep lateness check does not measure wakeup jitter or establish host deadline compliance.

## Thread time, memory and scheduling

Use a paced companion run for the release sweep. Pin only the test process at launch and keep the normal helper policy for the release comparison. Sample thread CPU and monotonic wall time around events and processing, with output writes outside the interval. Use paired per-block differences for elapsed time off CPU. Subtracting separate percentiles would compare potentially different blocks. Sample thread context switches and faults around the interval. Compare only complete per-thread hardware counters within a device. L1 data reads and misses include probe overhead and do not measure DRAM traffic or retained heap size.

The [Key](../measurements/README.md#m-1125) and [XL](../measurements/README.md#m-1126) release pairs reduced retired instructions and L1 data reads. Neither recorded a major page fault in the paced sweep. CPU and elapsed percentiles varied across runs, particularly on Key. The independent throughput benchmarks ([Key](../measurements/README.md#m-1121), [XL](../measurements/README.md#m-1122)) use the thread clock, so scheduling alone cannot explain a CPU threshold failure.

Moving all existing test helpers to a different core ([Key](../measurements/README.md#m-1127), [XL](../measurements/README.md#m-1128)) and excluding the render core only for the display thread ([Key](../measurements/README.md#m-1129), [XL](../measurements/README.md#m-1130)) changed elapsed times inconsistently across devices. The host can render on multiple cores. Keep normal helper placement. Sleeping after a display tick to collect more updates barely changed display switch counts ([Key](../measurements/README.md#m-1123), [XL](../measurements/README.md#m-1124)). Keep the existing wake policy.

### Where the slow blocks occur

The [Key 61 ranking](../measurements/README.md#m-1131) repeatedly points to the overlap of EMS Ladder and Phaser under polyphony, plus a note retrigger. The [XL ranking](../measurements/README.md#m-1132) is less concentrated there. The model labels come from an earlier aligned trace with identical PCM. They identify a workload, not an individual culprit. The [EMS loop](../../core/filters-extra/src/filter.cpp) and [Phaser pair](../../core/engine/voice/classic_filters.h) carry feedback state across samples. Removing stages or updating that state less often would change the sound. The slow Key blocks execute substantially more instructions and reads. Scheduling adds variability, but the thread CPU cost persists even when time off CPU is excluded.

Keep the [Key limitation](../VERSIONS.md#known-limitation-on-mpc-key-61) visible during alpha. Verify the packaged plugin in a busy project before publishing. Measure both filters separately inside the same blocks before changing either algorithm.

### Multiple instances

The [Key 61](../measurements/README.md#m-1135) and [XL](../measurements/README.md#m-1136) serial sweeps place every instance on one thread. Compare thread time with elapsed time to separate processing cost from time off CPU. On Key 61, the smaller multi-instance load occasionally ran late despite staying inside the CPU budget. At the largest load the computation itself exceeded the deadline. XL stayed inside both limits.

The [Key 61 project](../measurements/README.md#m-1137) and [XL project](../measurements/README.md#m-1138) use distinct presets and MIDI chords. The operating system reports the sum across all MPC threads, including the host. A total above one core is possible. Use the paired stopped reading as context. The [Key 61](../measurements/README.md#m-1164) and [XL](../measurements/README.md#m-1165) automation replays include internal stereo recordings. Neither contains a silent or repeated block. The relative timing shifts between takes are transient. Test the physical output separately to cover the downstream audio path.

## Review trials

- The matched [Key 61](../measurements/README.md#m-1143) and [XL](../measurements/README.md#m-1144) sweeps do not separate the safety fixes, sparse modulation comparison or conditional retrigger evaluation from the baseline. Compare only within a device. The PCM check exercises the sweep, not every preset or IR.
- Reject the [EMS reciprocal](../measurements/README.md#m-1145) and [early rack sleep](../measurements/README.md#m-1149) for exact rendering. Both change samples. Budget for both wet paths during impulse replacement. The isolated run excludes IR preparation.
- [Voice scene reuse](../measurements/README.md#m-1147) saves redraw work on a static page. Check every visual dependency before enabling it. Lowering readout frequency globally keeps master peaks but reduces visual updates even on a visible page.
- [Safety probes](../measurements/README.md#m-1151) run on the devices with synthetic input. A simulated contact release tests slot handling independently of the physical panel.
- Dead code removal preserved [factory renders](../measurements/README.md#m-1153) and paired sweep PCM on [Key 61](../measurements/README.md#m-1154) and [XL](../measurements/README.md#m-1155). The sweep ranges overlap on each device. The [Key 61 serial stress case](../measurements/README.md#m-1160) has a lower thread p99 with overlapping deadline miss counts. The [XL case](../measurements/README.md#m-1161) stays within budget. A single pinned core cannot predict how the host distributes tracks.
- The installed binary still fails the [Key 61 gate](../measurements/README.md#m-1162) and passes the [XL gate](../measurements/README.md#m-1163).
