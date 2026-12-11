# FX cost budget

## Facts

- The worst allowed effect stacks do not fit the block at tier low on the Key 61 (Acid Saw Reso 8 notes, block 2.902 ms, 3 runs, core 3, 1608 MHz): base without effects 21.0 % median / 44.5 % p99
  of the block; 16 multiband Limit compressors 175.7 / 230.8 %, every block over 100 %; the 16 dearest distinct configs 103.4 / 143.5 %; two of the dearest of each type 103.1 / 147.2 %.
  `measured: .hw-local/mpc-perf/key61-night-2026-11-21/fx-stack/final-table.md`
- Per-instance cost, % of the block, median of 16 identical instances minus the base, divided by 16: multiband Limit compressor 9.44, chorus 6.0, FX filter model 13 (Smear) 5.8-6.5, Compress / a wavetable synth 5.5, model 18
  4.9, phaser 4.3, delay hq 4.1 (hq off 2.2), distortion 06 with the pre filter 3.6, EQ with the second mid band 3.0, utility mono bass 1.5; full screened configs in the calibration table below ([m-005](../measurements/README.md#m-005)–[m-008](../measurements/README.md#m-008), [m-034](../measurements/README.md#m-034)–[m-042](../measurements/README.md#m-042)).
  `measured: fx-stack/screen-table.md`
- The p99 of a stack is about 1.2-1.25 times its summed median cost above the base p99: 16 Limit compressors summed 154.7 %, p99 +186.3 % (1.20); the 16 dearest distinct 82.4 %, +99.0 % (1.20); two of the
  dearest of each type 82.1 %, +102.7 % (1.25). `measured: final-table.md arithmetic`
- With the 35% budget, the median of three runs' p99 for V1 / V2 / V3 was 68.4 / 67.2 / 70.7% of a block. The p99 ranges were 65.6–69.5 / 67.1–70.6 / 68.8–73.1%. The **largest individual blocks across all three rounds** were 90.5 / 83.4 / 90.3%, with zero blocks over deadline. Without the budget, median p99 was 187.4 / 118.3 / 116.2%. The interleaved runs used eight held notes and the same three stacks on the Key 61. `measured: c7b707b0, .hw-local/mpc-perf/key61-night-2026-11-21/fx-budget/progress.log and raw/r{1,2,3}-FXV{1,2,3}-{A,B}.txt, CSV p99_pct, max_pct and blocks_over_100pct`

## Decisions

- Budget at tier low 35 % (`kFxBudgetLowPct`): base p99 44.5 + 1.25 x 35 = 88.3 %, under 90 %. 40 % (the first suggestion) gives 94.5 %, too close to a dropout (100 %) once the note starts, the display and a slower
  clock are added. HYPOTHESIS: the 1.25 factor holds for stacks that were not measured; V1–V3 are the three measured stacks above.
- Prefix admission in the chain order, not "skip the one that does not fit": the later effects are dropped, the user hears the first ones as in the chain; predictable and cheap to explain.
- A profile with `fx=all` lifts the budget (it asks for every effect); reverb with `reverb.force_enable` and the splitters are counted and never bypassed.
- Admission rules and implementation live in `Quality::fxBudgetPct` (`core/include/synthyboy/quality.h`) and `core/engine/fx/fx_budget.h` / `fx_budget.cpp` (deterministic, allocation-free, evaluated from unmodulated config keys only on parameter snapshot/mask/budget change); `IEngine::fxBudgetStatus` / `FxChain::overBudgetModules() / overBudgetSlots()` report state; `shell-mpc/device_profile.h` sets `kFxBudgetLowPct` (`35` % at `low`) and `tier_bench --fx-budget PCT` / `--fx-budget-status` override and inspect it.

## Calibration

Key 61, 1608 MHz, core 3, tier `low`, Acid Saw Reso 8 notes, 16 identical instances in the Main rack, cost = `(median - base) / 16`, one run per config (`measured: .hw-local/mpc-perf/key61-night-2026-11-21/fx-stack/screen-table.md`; final-run figures where higher; hundredths of a percent in `fx_budget.cpp`). Only default settings of other keys (chorus voices, delay times, drive, etc.) were measured; each module reuses its calibrated value across those settings.

| Module | Config | Measured / Policy |
|---|---|---|
| Compressor | Three bands | Compress and Limit use the screening costs ([m-034](../measurements/README.md#m-034), [m-005](../measurements/README.md#m-005)). Classic peak uses the largest paired median of the three Key 61 rounds with a reserve for variation and DSP changes ([m-158](../measurements/README.md#m-158), [m-667](../measurements/README.md#m-667)). |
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

## Open

- Measure the outstanding per-instance cost rows on the Key 61 (Flanger, Reverb, Hyper / Dimension, Bode, Convolve, Splitters, bands 1 / 2 of the compressor, the cheaper forms of EQ and Utility; A/B/A, [measurement.md](measurement.md)).
- The three V1–V3 admitted stacks were checked on the Key 61 over three rounds above and bound the evidence for the 35 % budget; other combinations remain unmeasured. After the CPU review round they were measured again with the budget in force: p99 48.2 / 55.4 / 58.5 % and largest block 62 / 72 / 75 % of the block, no block over 100 % ([m-157](../measurements/README.md#m-157)), against 68.4 / 67.2 / 70.7 and 90.5 / 83.4 / 90.3 before ([m-009](../measurements/README.md#m-009), [m-010](../measurements/README.md#m-010)).
- The compressor rows use the original screening costs except for the three-band classic peak mode. The configuration-specific reservation brings the full Strings chain, including its final EQ, within the Low budget. Confirm the current peak compressor and complete rack timing on the Key 61 with interleaved runs. [Compressor device calibration](../measurements/README.md#m-158), [Strings Low admission and waveform](../measurements/README.md#m-667).

## Host numbers of the CPU review round (x86-64 VM, labelled host numbers, not the device)

`measured:` executed instructions per 128 sample block (4 control periods of 32: `set ()` then `process ()` each), valgrind callgrind, scratch micro benchmark of the effect classes against the headers of 391febd and of the branch, `-O3`, 44.1 kHz, default-like settings:

| Effect (setting) | before | after | after / before |
|---|---|---|
| Compressor, single band Limit | 144 014 | 70 441 | 0.49 |
| Compressor, Multiband Limit | 453 749 | 210 421 | 0.46 |
| Compressor, Multiband Compress / a wavetable synth | 184 282 / 215 129 | 160 122 / 188 281 | 0.87 / 0.88 |
| Delay, cubic / hq | 38 386 / 83 442 | 33 523 / 37 106 | 0.87 / 0.44 |
| EQ, SVF shelf law / RBJ law, 4 bands | 50 005 / 43 362 | 39 650 / 34 378 | 0.79 / 0.79 |
| Distortion, type 0 / 0 with the filter / 9 with the filter / 6 / 3 | 67 271 / 84 192 / 82 884 / 70 088 / 55 059 | 43 799 / 59 280 / 48 353 / 44 999 / 37 695 | 0.65 / 0.70 / 0.58 / 0.64 / 0.68 |
| Distortion type 0, 2x oversampled | 162 699 | 117 396 | 0.72 |
| Phaser (fast, moving LFO) / Chorus / Flanger | 76 873 / 236 318 / 33 470 | 71 034 / 235 658 / 33 141 | 0.92 / 1.00 / 0.99 |
| `FxChain::update`, Main rack, 3 / 5 modules on, inputs unchanged (per control period) | 8 330 / 8 698 (the derivation of every period) | 1 493 / 2 191 | 0.18 / 0.25 |
| XL only: Reverb type 0 / HalfBand2x up and down | 571 252 / 51 826 | 504 041 / 37 056 | 0.88 / 0.72 |

Whole preset renders (valgrind, whole `synthyboy_preset_render` run of one preset): Pentatonic Step Pluck (Limit compressor, tier low) 3.935 G -> 3.581 G instructions (-9.0 %), Acid Saw Reso (tier high) -2.9 %, Cymbal Cloud Riser (plate reverb, tier high) -1.8 %, Lorenz Garden (tier low) -0.6 %, Tine Glass Keys (phaser, tier low) -0.4 %. Paired host A/B/A (`synthyboy_tier_bench --modules --module-group fx --module-reps 5 --seconds 1 --config low`, core 3, base new base new base, median of the cost above the base load, us per block): Delay 7.7 -> 3.7, Distortion 9.4 -> 6.2, EQ 7.8 -> 5.6, Phaser 16.9 -> 14.0, Utility 3.2 -> 1.5, FX Filter 5.2 -> 3.4 (the last two are the chain's derivation); Chorus 23.2 -> 20.9 and Compressor 24.3 -> 24.7 (default settings, not Limit) are inside the spread of the runs. The Mac / device speed of these changes is not measured. Of the 1104 float renders (184 presets, tiers low / medium / high, single note and chord) 1088 are bit identical to the code before; the 16 that differ are the Limit compressor presets Karplus Harp, Pentatonic Step Pluck and the Detonation Tail chord (the gain of the box filter, 3e-6 relative at most; -130 dB against the rms of the render for the first two, -83 dB at worst for the chord of Detonation Tail at tier low, where the ADAA distortion after the compressor conditions the difference) and Tine Glass Keys at tier low (the phaser guard, 9e-20 absolute).

**Splitter gain memo (x86-64 VM, host number).** `SplitterLH / LMH / MS::merge ()` and `reset ()` made one `pow (10, ..)` per dB parameter (3 to 5) on every call, also at 0 dB. `DbGainCache` (`core/fx-extra-a/include/synthyboy/fx/splitter_gain_cache.h`) keeps the last result per parameter keyed on the exact float bits and answers exactly 0 dB (either sign) with 1 (`pow (x, +-0) == 1`, C99 Annex F). `measured:` callgrind, `synthyboy_preset_render --tier low`, one preset with the splitter on: Mid Side Halo (M/S) `merge ()` 1,611 -> 1,523 instructions per call (10.10 M -> 9.55 M over 6,272 calls), whole run 3,025.30 M -> 3,024.75 M (-0.02 %); Detonation Tail (L/H) 2,955.40 M -> 2,954.32 M, Tri Band Split Texture (L/M/H) 2,677.95 M -> 2,677.25 M (-0.03 %). The three renders (single note and chord, float32) are byte identical to the code before. The saving is small on this libm; the Cortex-A17 / A76 gain is not measured. `test: core/fx-extra-a/tests/test_splitter_gain_cache.cpp` (frozen copies of the old `reset ()` / `merge ()` / `process ()`: the memo against `dbToGain ()` over specials, denormals, NaN payloads, infinities, 3,000 random values and 3,000 random bit patterns; the three splitters over randomised parameter walks and blocks longer than `maxBlock`; mutation: a key that ignores the sign bit fails all four tests).

`test: core/tests/test_fx_budget.cpp` (admission, order, racks, instance 0, determinism, no click, bit identity within budget and at tier high).


## Reverb & non-uniform Convolve on-device cost

- **Reverb (`types 0..5`) & 3-stage non-uniform `ConvPlan` Convolve:** Measured on MPC Key 61 (core 3, 44.1 kHz): Reverb [m-068](../measurements/README.md#m-068), Convolve up to 11.9 s IRs [m-069](../measurements/README.md#m-069). `test: core/tests/test_fx.cpp`, `core/fx-extra-b/tests/test_convolve.cpp`.

## Import report note

The importer evaluates the budget of tier low on the imported keys with `FxBudget::evaluate` and lists the bypassed units in the import report (area `fx`, path `fx.budget.low`, detail `fx_budget_tier_low_bypasses`, value the requested cost against the budget, ours the unit names, for example `Reverb (slot 2), EQ (slot 3)` for the factory pad); the other tiers have no budget.
