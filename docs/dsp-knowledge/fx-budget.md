# FX cost budget

## Facts

[Base and worst-stack results](../measurements/README.md#m-001) show that tier low can exceed a Key 61 block without limiting effect work. The budgeted stress permutations are recorded in [m-009](../measurements/README.md#m-009), [m-010](../measurements/README.md#m-010) and [m-157](../measurements/README.md#m-157). Results apply to the measured patch and stacks, not every combination.

## Admission

`kFxBudgetLowPct` sets the low tier budget to 35% of a block. Admit a prefix in rack and chain order: Main, Bus 1, Bus 2. Splitters and Reverb with `reverb.force_enable` count toward the budget and are always admitted. `fx=all` lifts the budget. The bypass retains stored parameters and applies loudness compensation.

`Quality::fxBudgetPct` and `fx_budget.cpp` account for unmodulated configurations when parameters, mask or budget change. The check is deterministic and allocation-free. `IEngine::fxBudgetStatus`, `FxChain::overBudgetModules()` and `overBudgetSlots()` expose state. `tier_bench --fx-budget PCT` overrides the limit and `--fx-budget-status` reports it. See `test_fx_budget.cpp` for order, determinism and crossfade behavior.

## Calibration

Key 61, 1608 MHz, core 3, tier `low`, Acid Saw Reso 8 notes, 16 identical instances in the Main rack, cost = `(median - base) / 16`, one run per config (`measured: .hw-local/mpc-perf/key61-night-2026-11-21/fx-stack/screen-table.md`; final-run figures where higher; hundredths of a percent in `fx_budget.cpp`). Only default settings of other keys (chorus voices, delay times, drive, etc.) were measured; each module reuses its calibrated value across those settings.

| Module | Config | Measured / Policy |
|---|---|---|
| Compressor | Three bands | Compress and Limit use the screening costs ([m-034](../measurements/README.md#m-034), [m-005](../measurements/README.md#m-005)). Classic peak uses the largest paired median of the three Key 61 rounds with a reserve for variation and DSP changes ([m-158](../measurements/README.md#m-158)). |
| Compressor | Single band: Compress / Limit / wavetable synth | [m-035](../measurements/README.md#m-035) |
| Compressor | Low / High band (two bands) | uses the original multiband screening figures |
| Chorus | default settings | [m-006](../measurements/README.md#m-006) |
| Phaser | default settings | [m-007](../measurements/README.md#m-007) |
| Flanger | — | not measured: uses Chorus figure |
| Delay | hq off, by style (Mono / Stereo / Ping pong / Mid ping pong / Tap) | [m-036](../measurements/README.md#m-036) (summary [m-008](../measurements/README.md#m-008)) |
| Delay | hq on, same styles | [m-037](../measurements/README.md#m-037) (summary [m-008](../measurements/README.md#m-008)) |
| Distortion | type 0 .. 13, no filter | [m-038](../measurements/README.md#m-038) |
| Distortion | type 0 .. 13, filter Pre (Post: not measured, uses Pre figure) | [m-039](../measurements/README.md#m-039) |
| EQ | SVF shelf law / RBJ law with second mid band (without: not measured, uses same) | [m-040](../measurements/README.md#m-040) |
| FX filter | model 0 .. 26 | [m-041](../measurements/README.md#m-041) |
| Utility | mono bass on (off: not measured, uses same) | [m-042](../measurements/README.md#m-042) |
| Reverb, Hyper / Dimension, Bode, Convolve | conservative reservation across configurations; device probes cover specific settings ([m-085](../measurements/README.md#m-085)) | 20.00 % placeholder (twice the dearest measured) |
| Splitters | L/H, M/S ; L/M/H (not measured) | 1.50 % ; 3.00 % placeholder |

## Measurement scope

Untested calibration entries use the approximations in the table. [Compressor device calibration](../measurements/README.md#m-158) provides the configuration-specific reservation for the three-band classic Peak mode; the low rack admission test covers the Strings chain including its final EQ.

Host-only comparisons for compressor, delay and full preset rendering: [m-011](../measurements/README.md#m-011) through [m-014](../measurements/README.md#m-014). The splitter `DbGainCache` uses the exact float bits as a per-parameter key and returns 1 for either sign of zero dB. `test_splitter_gain_cache.cpp` covers special floating-point cases and randomized blocks.

## Reverb & non-uniform Convolve on-device cost

- **Reverb (`types 0..5`) & 3-stage non-uniform `ConvPlan` Convolve:** Measured on MPC Key 61 (core 3, 44.1 kHz): Reverb [m-068](../measurements/README.md#m-068), Convolve [m-069](../measurements/README.md#m-069). `test: core/tests/test_fx.cpp`, `core/fx-extra-b/tests/test_convolve.cpp`.
