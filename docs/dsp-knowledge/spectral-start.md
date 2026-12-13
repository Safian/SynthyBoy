# Spectral note start

## Start ledger

At tier low, the ledger distributes spectral note-on work over the control grid. A single note progresses immediately; a dense chord can hold some new voices silent until their first frames are ready. The core default is `kStartBudgetUs` in [start_ledger.h](../../core/spectral/include/synthyboy/spectral/start_ledger.h); the Key 61 uses the [device override](../MPC.md#quality-profile-per-device). The real-host callback comparison is recorded in `key61-night-2026-11-21/startbudget/results.md`. Standalone benchmark load is not equivalent to running alongside the host.

## Start cache

The low tier enables the process-wide lock-free cache for start frames. Medium and high leave it off. Its key covers inputs, channel and frame. Repeated notes can reuse frames; notes with changing input may miss. The cache keeps output bit-identical and does not change the ledger bookings. See `spectral_start_cache_repeated_chord_is_bit_identical_and_second_strike_hits`, `device_profile_host`, and the Key 61 interleaved results in `start-cache/job2-results.md`. Use `tier_bench --start-cache` and `--no-start-cache` to compare.

## Deferred start bounds at Key 61 900 us (16-note chord)

- **Units**: budget is modeled warm us per quad (`kStartFrameUs = 89`, `kStartShapeUs = 67`, times `channels` in `{1, 2}` from `SpectralVoice::startPattern`, S0 cost model, not wall time). Delay is measured in control periods ("ticks") of `kControlPeriod = 32` samples (`kStartTicksPerQuad = 4` ticks = 128 samples = 1 quad); sample-time equivalent is `ticks * 32 / sampleRate` (at Key 61's 44.1 kHz: 0.7256 ms/tick, 2.9025 ms/quad; at 48 kHz: 0.6667 ms/tick).
- **Assumptions & non-guarantee**: simultaneous 16-note strike on an initially empty `StartLedger` under Key 61's profile (`"low,startbudget=900"`, `maxVoices = 8`, `unison = 3`, `control = economy`, `start = stagger`), worst-case over all 4 note-serial offset residues (`first mod 4`) and all 4 strike phases (`phi` in `0..3`; `phi = 0` is worst). Default overflow policy (`master.voice.steal_priority = 0`, oldest killed/stolen first with `cancelSerial`) is worst-case for surviving voices because voices granted in tick 0 are discarded while their quad-0 work stays booked and every survivor waits for quad 1+. Start cache does not change ledger bookings or grant ticks. **Not a wall-time guarantee**: these bounds cover deterministic scheduler ticks / sample offsets only; hardware wall-clock latency also depends on cold caches, host scheduling, CPU clock, and concurrent load.
- **Pinned worst-case bounds at 900 us** (`test: core/spectral/tests/test_start_ledger.cpp start_ledger_key61_900us_16_note_chord_worst_case_bound`, `test: core/tests/test_osc_types.cpp spectral_key61_900us_16_note_chord_start_bound`):
  - Factory presets (16-note burst, Kill/Steal, 1 osc, U=2, mono): Chord Morph (poly 3) **8 ticks** (256 smp, 5.80 ms @ 44.1 kHz); Vowel Freeze / Gong Pad (poly 4) **12 ticks** (384 smp, 8.71 ms).
  - Key 61 profile cap (16-note burst, Kill/Steal to 8 notes, `unison <= 3`): 1 osc mono U=1 **16 ticks** (11.61 ms), U=2 **32 ticks** (23.22 ms), U=3 **48 ticks** (34.83 ms); 1 osc stereo U=3 **140 ticks** (101.59 ms); 1 osc Smear (mono or stereo) U=3 **96 ticks** (69.66 ms; stereo Smear books 1070 > 900 via the empty-ledger progress rule); 3 oscs mono U=3 **160 ticks** (116.10 ms); 3 oscs stereo U=3 **392 ticks** (284.44 ms, Key 61 legal worst case); 3 oscs stereo Smear U=3 **288 ticks** (208.98 ms).
  - Uncapped 16 notes (all 16 survive, 1 osc): mono U=1 **28 ticks** (20.32 ms), U=2 **60 ticks** (43.54 ms), U=3 **92 ticks** (66.76 ms), U=4 **124 ticks** (89.98 ms); stereo U=2 **184 ticks** (133.51 ms), U=3 **280 ticks** (203.17 ms).
- **Test commands**:
  - `ctest --test-dir <build> --output-on-failure -R "^(synthyboy_test_start_ledger|synthyboy_test_osc_types)$"`
  - `<build>/core/spectral/synthyboy_test_start_ledger start_ledger_key61_900us_16_note_chord_worst_case_bound`
  - `<build>/core/tests/synthyboy_test_osc_types spectral_key61_900us_16_note_chord_start_bound`

## Physical Key 61

The ARM engine tests cover scheduler offsets. The independent static benchmark compares process-block timing with the host running, using the three factory Spectral presets, 8/16 notes and Kill/Steal. Evidence: `key61-spectral-20261123-XGOS/results.md`. The two checks measure neither output arrival time nor audible chord timing.

## External spectra of the Mask / Vocode warps

- **Who reads them:** the Mask and Vocode warps (`spectral::isExternalWarp`) shape a frame by the magnitude spectrum of another oscillator or of the noise (`SpectralParams::external`, read in `applyWarp` when a frame is shaped). A voice makes a frame once per hop (`kHop` = 512 samples) in `SpectralVoice::process`, and the frames of a note start in `noteOn` and at multiples of `kStartStep` in its first hop. The unison voices of an oscillator sit at different quarters of the hop (`startPendingSpectral`), so with U unison voices at most min (U, 4) of the four quarters of a hop have a frame.
- A spectrum is computed when a frame is about to read it (`LibOsc::ensureExternalSpectra` before `noteOn` and before a `process` call for which `SpectralVoice::frameDueWithin` says a frame is due). It is the spectrum of the ring as it was at the refresh point: the samples the ring loses after that point are kept behind it (`kExtKeep` = 160 per source; without room, which needs renders without `update` in between, the transform runs before the write). Each frame reads the input at its refresh point.
- **Device cost** ([m-154](../measurements/README.md#m-154)): the timed load uses a Mask warp with four unison voices. The path that computes before a write for lack of room is not reached by the engine (it calls `update` before every render of at most 32 samples) and has no test of its own.

