# Measurements

Every measured number SynthyBoy relies on, one row each, with its device, condition, method and evidence.
Each row has an anchor: link to a single number with `docs/measurements/README.md#m-001`.

Source: `measurements.csv` (edit that file, then run `python3 scripts/build-measurements.py`).
Rows marked *host* are measured on a desktop VM, not on the device, and say so.

| # | Area | Metric | Value | Unit | Device | Condition | Method | Evidence |
| :-- | :-- | :-- | --: | :-- | :-- | :-- | :-- | :-- |
| <a id="m-001"></a>m-001 | FX budget | Base cost, no effects, median of block | **21.0** | % of block | MPC Key 61, tier low | 2026-11-21, Acid Saw Reso 8 notes, block 2.902 ms, 3 runs, core 3, 1608 MHz | device timing, median | [docs/dsp-knowledge/fx-budget.md](../dsp-knowledge/fx-budget.md) (facts) |
| <a id="m-002"></a>m-002 | FX budget | Base cost, no effects, p99 of block | **44.5** | % of block | MPC Key 61, tier low | 2026-11-21, same run as m-001 | device timing, p99 | [docs/dsp-knowledge/fx-budget.md](../dsp-knowledge/fx-budget.md) (facts) |
| <a id="m-003"></a>m-003 | FX budget | 16 multiband Limit compressors (worst stack), median | **175.7** | % of block | MPC Key 61, tier low | 2026-11-21, same run as m-001; every block over 100 % | device timing, median | [docs/dsp-knowledge/fx-budget.md](../dsp-knowledge/fx-budget.md) (facts) |
| <a id="m-004"></a>m-004 | FX budget | 16 multiband Limit compressors (worst stack), p99 | **230.8** | % of block | MPC Key 61, tier low | 2026-11-21, same run as m-001 | device timing, p99 | [docs/dsp-knowledge/fx-budget.md](../dsp-knowledge/fx-budget.md) (facts) |
| <a id="m-005"></a>m-005 | FX budget | Per-instance cost: multiband Limit compressor | **9.44** | % of block | MPC Key 61, tier low | 2026-11-21, median of 16 identical instances minus base, divided by 16 | device timing | [docs/dsp-knowledge/fx-budget.md](../dsp-knowledge/fx-budget.md) (facts) |
| <a id="m-006"></a>m-006 | FX budget | Per-instance cost: chorus | **6.0** | % of block | MPC Key 61, tier low | 2026-11-21, same method as m-005 | device timing | [docs/dsp-knowledge/fx-budget.md](../dsp-knowledge/fx-budget.md) (facts) |
| <a id="m-007"></a>m-007 | FX budget | Per-instance cost: phaser | **4.3** | % of block | MPC Key 61, tier low | 2026-11-21, same method as m-005 | device timing | [docs/dsp-knowledge/fx-budget.md](../dsp-knowledge/fx-budget.md) (facts) |
| <a id="m-008"></a>m-008 | FX budget | Per-instance cost: delay, hq on (hq off 2.2) | **4.1** | % of block | MPC Key 61, tier low | 2026-11-21, same method as m-005 | device timing | [docs/dsp-knowledge/fx-budget.md](../dsp-knowledge/fx-budget.md) (facts) |
| <a id="m-009"></a>m-009 | FX budget | With the 35 % budget: p99 of three rounds, median of runs (V1 / V2 / V3) | **68.4 / 67.2 / 70.7** | % of block | MPC Key 61, tier low | the budget in force; zero blocks over deadline | device timing, median of three runs | [docs/dsp-knowledge/fx-budget.md](../dsp-knowledge/fx-budget.md) (facts) |
| <a id="m-010"></a>m-010 | FX budget | With the 35 % budget: largest single block (V1 / V2 / V3) | **90.5 / 83.4 / 90.3** | % of block | MPC Key 61, tier low | the budget in force; zero blocks over deadline | device timing, maximum over three rounds | [docs/dsp-knowledge/fx-budget.md](../dsp-knowledge/fx-budget.md) (facts) |
| <a id="m-011"></a>m-011 | FX cost | Compressor, single band Limit: instructions after / before | **0.49** | ratio | x86-64 VM (host, not the device) *(host)* | 2026-11-26, 128-sample block, -O3, 44.1 kHz | valgrind callgrind, instructions per block | [docs/dsp-knowledge/fx-budget.md](../dsp-knowledge/fx-budget.md) (CPU review round) |
| <a id="m-012"></a>m-012 | FX cost | Compressor, multiband Limit: instructions after / before | **0.46** | ratio | x86-64 VM (host, not the device) *(host)* | 2026-11-26, same method as m-011 | valgrind callgrind | [docs/dsp-knowledge/fx-budget.md](../dsp-knowledge/fx-budget.md) (CPU review round) |
| <a id="m-013"></a>m-013 | FX cost | Delay, hq: instructions after / before | **0.44** | ratio | x86-64 VM (host, not the device) *(host)* | 2026-11-26, same method as m-011 | valgrind callgrind | [docs/dsp-knowledge/fx-budget.md](../dsp-knowledge/fx-budget.md) (CPU review round) |
| <a id="m-014"></a>m-014 | FX cost | Whole preset Pentatonic Step Pluck (tier low): instructions change | **-9.0** | % | x86-64 VM (host, not the device) *(host)* | 2026-11-26, whole preset render | valgrind callgrind, whole render | [docs/dsp-knowledge/fx-budget.md](../dsp-knowledge/fx-budget.md) (CPU review round) |
