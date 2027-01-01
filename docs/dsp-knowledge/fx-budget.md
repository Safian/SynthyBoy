# FX cost budget

## Facts

[Base and worst-stack results](../measurements/README.md#m-001) show that tier low can exceed a Key 61 block without limiting effect work. The budgeted stress permutations are recorded in [m-009](../measurements/README.md#m-009), [m-010](../measurements/README.md#m-010) and [m-157](../measurements/README.md#m-157). Results apply to the measured patch and stacks, not every combination.

## Module lifetime

`FxChain::prepare` builds the shared route table before any chain processes audio. Each slot links outgoing modules through their own storage. The audio thread is the sole producer. The builder detaches and frees the list before building the next type. A failed build gets one immediate retry. A second failure keeps the request for the next worker wake unless another type has superseded it.

Fixed and pooled modules receive their first reset on the preparing thread. A preset boundary, transport stop or reactivation resets only modules configured since their last reset. The first level update marks that configuration even at zero mix because a muted LFO may advance. Consecutive resets leave unused delay buffers untouched. Recovery from non-finite output always resets the affected DSP immediately.

The rack builds [Convolve impulses](../../core/fx-extra-b/README.md) on the helper thread. No selected impulse means bypass. While the first selected impulse builds, only the dry contribution of the mix law is audible. The wet signal fades in if audio ran during that wait. Replacements overlap the two wet paths for 10 ms with complementary linear gains. Both convolvers can execute FFT stages during the overlap. Builds resume with the latest settings after the fade, and the worker frees the outgoing state before allocating its replacement.

## Rest

`FxChain::process` stops running a rack once its input was zero and its output stayed below 1e-6 for 0.5 s plus the longest reach of the modules that are on: Delay 4.2 s, Reverb 3.0 s, Bode 5.1 s, Convolve 19.5 s, all others 0. The reach is that of the memory, not of the knobs, so an echo that is still to come is not cut. A fade or a reorder keeps the rack running.

## Admission

`kFxBudgetLowPct` sets the low tier budget to 35% of a block. Admit a prefix in rack and chain order: Main, Bus 1, Bus 2. Splitters and Reverb with `reverb.force_enable` count toward the budget and are always admitted. `fx=all` lifts the budget. The bypass retains stored parameters and applies loudness compensation.

`Quality::fxBudgetPct` and `fx_budget.cpp` account for unmodulated configurations when parameters, mask or budget change. The check is deterministic and allocation-free. `IEngine::fxBudgetStatus` exposes the state. `tier_bench --fx-budget PCT` overrides the limit and `--fx-budget-status` reports it. See `test_fx_budget.cpp` for order, determinism and crossfade behavior.

## Calibration

Key 61 calibration uses core 3 at 1608 MHz, low tier, Acid Saw Reso with eight notes and 16 identical Main instances. Cost is `(median - base) / 16` per configuration, retaining higher final-run figures. Reverb, Hyper / Dimension, Bode and Convolve run alone in `bench/fx_cost_bench.cpp`. Measure them again after a change of their code: the costs of the Mac do not carry over (Bode went from 1.65 to 7.25 % with its present filters, [m-085](../measurements/README.md#m-085)). `fx_budget.cpp` stores hundredths of a percent. Unlisted settings use the cost measured at their defaults, except the distortion types 14 .. 18 and the filter models 24, 27 and 28: their figures in `fx_budget.cpp` are estimates from the measured rows.

| Module | Config | Measured / Policy |
|---|---|---|
| Compressor | Three bands / one band / Limit | the largest paired costs of the peak detector and the limiter ([m-158](../measurements/README.md#m-158), [m-035](../measurements/README.md#m-035)) |
| Chorus | default settings | [m-006](../measurements/README.md#m-006) |
| Phaser | default settings | [m-007](../measurements/README.md#m-007) |
| Flanger | — | uses the Chorus figure |
| Delay | hq off, by style (Mono / Stereo / Ping pong / Mid ping pong / Tap) | [m-036](../measurements/README.md#m-036) (summary [m-008](../measurements/README.md#m-008)) |
| Delay | hq on, same styles | [m-037](../measurements/README.md#m-037) (summary [m-008](../measurements/README.md#m-008)) |
| Distortion | type 0 .. 13, no filter | [m-038](../measurements/README.md#m-038) |
| Distortion | type 0 .. 13, filter Pre (Post uses the Pre figure) | [m-039](../measurements/README.md#m-039) |
| EQ | second mid band on (off uses the same figure) | [m-040](../measurements/README.md#m-040) |
| FX filter | model 0 .. 28 (24, 27, 28 estimated) | [m-041](../measurements/README.md#m-041) |
| Utility | mono bass on (off uses the same figure) | [m-042](../measurements/README.md#m-042) |
| Reverb | by type | the effect alone ([m-1331](../measurements/README.md#m-1331)) and 0.72 % for the place in the rack ([m-1332](../measurements/README.md#m-1332)), plus 25 % reserve |
| Hyper / Dimension | by unison, Dimension on | the same |
| Bode | Blur on | the same |
| Convolve | no impulse (bypassed) | the same |
| Convolve | any impulse | 20.00 %, twice its median: it works in bursts, one block in a hundred takes 34 % ([m-1331](../measurements/README.md#m-1331)) |
| Splitters | L/H, M/S ; L/M/H | 1.50% and 3.00% reservations respectively |

## Measurement scope

The low rack admission test covers the Strings chain including its final EQ.

Host-only comparisons for compressor, delay and full preset rendering: [m-011](../measurements/README.md#m-011) through [m-014](../measurements/README.md#m-014). The splitter `DbGainCache` uses the exact float bits as a per-parameter key and returns 1 for either sign of zero dB. `test_splitter_gain_cache.cpp` covers special floating-point cases and randomized blocks.
