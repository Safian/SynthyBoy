# Measuring performance

## Facts

- **A single device run cannot be compared with an older run.** On the MPC Key 61 the same
  binary gave 0.6 and 1.6 blocks for the same worst note-on block within one session
  (2026-11-21, 5ef901c8 binary, Acid Saw Reso; MPC process CPU share 17 % -> 8 %, load 2.1 -> 1.3,
  clock 1608 MHz and temperature unchanged). `measured: .hw-local/mpc-perf/noteon-burst/control-rerun.md`
- **The rule: interleaved A/B/A** (A1 B1 A2 B2 A3) in one session, the device quiet (owner not
  playing, no install running). A difference counts only when every A run is on one side of
  every B run and the gap is several times the spread. `measured: abba-results.md, c1-abba-results.md`
- **Worst-block values are noisy:** about +-1 ms (+-0.3 blocks of 2.9 ms) between two runs of
  the same binary; p99 moves at most about 0.2 ms. Decisions on worst blocks need 3-5 runs per
  variant. `measured: budget-sweep-results.md (2026-11-21)`
- **Section means are stable:** the filter section mean per block spreads 0.002-0.005 ms over
  runs, so a 0.04 ms (5 %) change is clear. `measured: c1-abba-results.md`
- **Mac timing does not predict the Cortex-A17:** a change that is neutral on an M-series core
  (wide out-of-order) can matter on the A17, and the reverse (diode pair loop 2026-11-21: Mac
  2.29 -> 2.27 %, device pending). Use the Mac only to check that nothing got grossly slower.
- **Bench setup on the Key 61:** `synthyboy_tier_bench` armv7 static, core 3 (kernel-isolated),
  config `low`, governor performance at 1608 MHz. 
  `run-noteon-burst.sh`; docs: `docs/perf/README.md`.

## Decisions

- Device timing claims in plans, commit messages and TODO carry the method (A/B/A, runs) and
  the spread. Single-run numbers are labelled as such.

## Thermal limits and the run rule (XL, read-only, 2026-11-21)

- XL (RK3588): zones package, bigcore0, bigcore2, littlecore, center, gpu, npu (step_wise). Passive trips at 85 C on bigcore0, bigcore2, littlecore and gpu; the center zone has two ACTIVE trips (75 C and 85 C: the pwm-fan, cooling device0, max state 3); every zone has a critical trip at 115 C. Cooling devices: pwm-fan, cpufreq cpu0 / cpu4 / cpu6 (max 4 / 6 / 6), devfreq gpu (max 7). Idle-ish reading 62.8-64.7 C (load average 3), fan state 0.
- GPU devfreq (`fb000000.gpu`): simple_ondemand, 300..1000 MHz in 100 MHz steps.
- Rule for every device run (owner, 2026-11-21): record the start and end temperature of all zones; stop the run and cool down if any zone comes within 10 C of its first passive trip point: XL 75 C (the fan's first active trip is also 75 C), Key 61 85 C (our own limit, see platform-key61.md).

## Overlay thread split on the Key 61 (2026-11-21)

- Measured with an instrumented package (CPU scope timer per section, overhead about 0.25 pt of a core): the sb-overlay thread costs 5.4-9.7 % of one core, the helper 5-7 %; the FFT is 40 % of the thread on Macros (2.7 pt of a core), 0 elsewhere; `view.update` + `describe` are 45-88 % of the thread; about 83 % of a Macros / FX picture's wall time is `glFinish` (GPU-bound). The full table: archived-doc ('Measured baseline').
- A GPU-compute FFT is not worth it: it would save at most 2.7 pt of a core and adds driver CPU and latency.


## Mac bold-cut overlay timings

The [per-page table](../ui-map/bold-cut-mac-audit.md#overlay-work-per-update) compares the original gallery revisions with the native and opaque fallback paths of `c251bf06` on an Apple M5 Pro. The fixture uses the production Controller and times its `IView::update` and `IView::describe` calls. LFO and FX show the clearest reductions. The Play edit series overlaps and the Filter edit cost varies across runs. Draw calls to the stock host, VST report traffic and physical GPU time are outside this measurement. Raw samples and the probe are in `.hw-local/mpc-perf/mac-bold-cut/`.

## Key 61 Voice and Master page resources (2026-11-25)

The baseline 40 alternating footer taps had 53 MPC threads, 72 open descriptors and 265 mappings at every sample. Anonymous PSS returned to 761,820 KiB after settling. The display helper kept one thread. During the 47.43 s switching interval the MPC main thread consumed 33.23 s of CPU and the in-process overlay thread consumed 1.69 s. These process-level samples cannot identify allocations inside individual host widgets.

With the same native skin, a two-second C4 and its release generated 207 unbound LFO/spectrum host notifications on Voice and 204 on Master in the diagnostic baseline. Both counts fell to zero with the packaged-skin default. Master still published its live native values. Both pages were quiet during their initial four-second idle windows. Each group change sent one metadata notification and 16 Q-slot values. MPC then requested parameter names and display strings across the plugin. Incoming dispatcher reads are counted separately from outgoing automation. Opt-in debug traces record them as `ui-reads` and `ui-send`.

Raw process samples, package hashes, phase timestamps and notification logs are under the shared hardware evidence directory `.hw-local/mpc-perf/key61-voice-master-resources-20261125/`.

On the installed fix, the repeated 40-tap run ended at its starting RSS (905,796 KiB) and anonymous PSS (761,980 KiB), with 53 host threads and 72 descriptors at every sample. The helper retained one thread and 7,488 KiB anonymous PSS. The host main thread accumulated 37.77 CPU seconds during 47.57 seconds of switching. The samples identify the busiest thread but do not distinguish its host layout, painting or data-loading costs.

## Parameter key lookup (Mac arm64, 2026-11-25)

Against baseline `c06ac6f3`, an optimized C++17 microbenchmark searched all 2,637 keys 32 times per sample, checking pointer identity. Two alternating baseline/changed pairs with four samples each took 183–240 ms per baseline sample and 1.9–6.1 ms using the existing ID index with a final string comparison. This measures key lookup alone. The parameter suite verifies every table entry and rejects an unknown key with the same hash as a real key.

## Block snapshot after one changed parameter (Mac host, 2026-11-26)

Before, any changed parameter made the next block copy all 2,637 values, compile the modulation matrix, recompute the tuning table and invalidate every voice cache. Now the engine compares the loaded values with its snapshot and rebuilds only what the changed entries reach: the matrix only for a `modNN.*` parameter or new content (`ModMatrix::compile` reads nothing else), the tuning table only for `master.tuning.{scale,a4,mts}` or new content (a live MTS-ESP source is still asked every block), the voice caches (`baseEpoch`) only for a parameter that is not an effect-rack key. The FX budget and the effect update still run on every changed block. `test: core/tests/test_own_param_snapshot.cpp` (every table entry changed alone at tiers low and high, a random walk with content resets and note on/off, a whole-preset load, the rebuild counters) compares each block bit for bit with the full rebuild (`kOwnSavingParamDiff`).

Measured on an x86-64 Linux VM (not a device; the Cortex-A17 / A76 numbers are not measured), tier low, 44.1 kHz, 128 frames, Pad "Bowed MPE Strings" (about 70-90 us per block), pinned to one core, both engines in one process, the order alternating every iteration, 6,000 pairs per run, 3 runs. Paired cost of the changed block over the steady block before it, median of the run medians (range of the three runs):

| Changed parameter | full rebuild (before) | incremental (after) |
|---|---|---|
| 1 effect parameter (`reverb.mix`) | 4.8 us (4.7-5.6) | 1.8 us (1.8-2.1) |
| 1 voice parameter (`filter1.cutoff`) | 5.8 us (5.0-6.0) | 4.5 us (3.8-4.5) |
| 1 matrix slot parameter (`mod01.amount`) | 4.3 us (4.3-5.4) | 4.3 us (4.3-5.5) |

The gain is 3 us for an effect parameter and 1.3 us for a voice parameter; a slot parameter still compiles the matrix (no change by design). What remains of the 1.8 us for an effect parameter is the 2,637 comparisons, the FX budget evaluation and the effect and master updates, which run on every changed block. Across-process A/B/A runs of the old and the new binary on a 40 us block were dominated by VM noise (steady blocks differed by 10 us) and decide nothing. Bit identity against the old binary: 62 presets x tiers low / medium / high with 1-3 random parameters changed per block and a content reset every 97 blocks, identical hashes; a comparison of the `.hash` files of the two render folders on the 34 renders of the Bass presets at tier low: identical.

## The idle engine, the idle global LFOs and silent racks (x86-64 Linux VM, 2026-11-26)

measured: GCC 13.3 Release, 4 vCPU Xeon 2.1 GHz shared with other builds, `OwnEngine::process`, 48 kHz, 128 frame blocks, tier medium, no note, CPU time of the thread, minimum of 15 runs of 4000 blocks
(a scratch program, not in the repo; every number has tens of percent of noise).

- An engine with the default patch costs 2.0 to 2.1 us per block (four control periods). With the ten global LFOs and the four random LFOs of `OwnEngine::controlTick` not stepped (a temporary
  `getenv` switch, then removed) it costs 1.9 us: stepping the idle global LFOs is about 0.15 us per block, 0.005 % of the 2.9 ms of a 128 frame block at 44.1 kHz. A skip would have to keep what the
  stepping makes visible later: the free running phase that a voice reads at its start and a global slot reads while no voice sounds (`globals.lfoPhase`), the state of the mono LFO cores, and the
  random LFOs (`RandomLfo::advance` draws from a generator and integrates the Lorenz and Rossler styles step by step; there is no closed form). A closed form of the phase alone
  (`phase + n * rate * dt`) is not bit identical: the engine adds one float increment and wraps every period, and the rate follows the tempo and the last note of every period. It is not done.
- The same engine with oscillator 1 on, a Reverb in the Bus 1 rack and a Delay in the Bus 2 rack and no note (silent inputs) costs 49.8 us per block: the racks ran on zeros at tier medium and high
  then (at tier low `FxChain::process` skipped a rack whose input was exactly zero and whose output stayed below -120 dBFS, which is not bit identical). A skip that is bit
  identical needs a proof that the state of every module of the rack is exactly zero and stays so (a reverb or delay tail only decays towards zero, and the latency delays `IntDelay` still hold their
  last input): not available.
- **The silent rack rule holds at every tier since 2026-12-04 (T-047; the owner's approval of that day as relayed by the coordinator).** `FxChain::process`: a rack whose input has been exactly zero and whose output has stayed below -120 dBFS (peak under 1e-6) for 20 s, with no fade or reorder in progress, is not run. Its output is its zero input; a skipped block advances the free running phases of its modules (`FxChain::idleRack`: the LFOs of Chorus, Flanger, Phaser and of the Reverb tail) and leaves the rest of the state as it is; the first block with a non zero input runs the rack again. What changes in the sound at tiers medium and high: a tail below -120 dBFS is cut to exact zero 20 s after it got there, and a rack that slept wakes with the delay line contents it fell asleep with (below -120 dBFS) instead of what 20 s more of decay would have left. Nothing changes before the rack sleeps (bit for bit) and a rack whose tail is above -120 dBFS never sleeps. `test: core/tests/test_own_fx.cpp fx_silent_rack_sleeps_after_the_hold_at_every_tier_and_wakes_as_the_idled_chain, fx_silent_rack_with_a_tail_above_minus_120_dbfs_never_sleeps, fx_silent_rack_rule_leaves_a_module_with_mix_0_as_it_was_at_medium_and_high, fx_asleep_readout_follows_the_silent_rack_rule_at_every_tier`. The per module mute (a module whose mix is exactly 0 is not processed) stays a rule of the Control economy group.
  - Host cost of the idle engine with and without the rule: [m-110](../measurements/README.md#m-110) (`synthyboy_bench --idle --warmup 21`, the reference by `--no-fx-silent-skip` = `kOwnSavingFxSilentRack`).
  - The display reads which racks sleep from `LiveValues::fxAsleep` (bit 0 Main, 1 Bus 1, 2 Bus 2; `IEngine::copyReadout`): one atomic written by the audio thread when a bit changes; a bypassed rack and a rack with nothing on report 0.
  - Open (device session): the idle CPU of a silent instance with effects on the XL and the Key 61 before / after (interleaved A/B/A with `--no-fx-silent-skip`).

## Sub oscillator vs a wavetable oscillator in the sub role (Key 61, 2026-11-28)

- At 8 voices, tier low, the Sub (sine) adds 0.083 ms to the mean block time; Osc C in the same role (sine table, transpose -12, unison 1, no warp) adds 0.095 ms: 0.012 ms more (15 % more than the Sub, 0.4 % of the 2.902 ms block budget). With unison 7 that oscillator adds 0.205 ms. Interleaved, five runs per variant, no overlap between the variants, spread 0.002 .. 0.005 ms. `measured: .hw-local/mpc-perf/key61-sub-vs-osc-20261128/README.md`
- Not measured: four oscillators with unison and warp together (no fourth oscillator exists), other presets and voice counts.

## A fourth oscillator in place of the Sub: the heavy patch (Key 61, prototype, 2026-11-28)

- Prototype branch `agy/osc4-proto` (engine and benchmark only): Osc 4 runs the code of Osc 1..3; a built-in "Sub" table holds the six Sub waveforms as frames.
- Heavy patch (3 oscillators x 7 unison with morph and warp, Sub, noise, 2 filters, LFOs, effects), tier low, core 3, five interleaved runs: with the Sub replaced by Osc 4 as the sub the mean block time is the same (8 voices 2.942 against 2.946 ms, ranges overlap); with Osc 4 as a fourth heavy oscillator it is 3.024 ms (+0.078 ms, +2.6 %; at 4 voices 2.014 against 1.964 ms, +2.5 %), no overlap, p99 +0.18 ms. `measured: .hw-local/mpc-perf/key61-osc4-proto-20261128/README.md`
- The heavy patch is over the 2.902 ms block budget at 8 voices on this core without the fourth oscillator as well (mean 2.95 ms; p99 3.3 ms; at 4 voices p99 3.07 ms).
- With the default unison spread (100 %) Osc 4 in Wavetable mode plays the Sub table 3.01 dB quieter than the legacy Sub; at spread 0 % (and on `kOscTypeSub`, which forces single voice `spread = 0` on `WtOsc::renderSimple`) the six frames match the legacy Sub level (`<= 0.00003 dB` across all 14 converted factory presets, `synthyboy_preset_render` on Mac, 2026-11-29). The legacy `Voice::sub` renderer is removed.

