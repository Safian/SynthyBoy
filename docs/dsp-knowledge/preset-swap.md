# Preset swap

## Facts

- **One entry point.** `IEngine::setPresetParams` only stages the values; `IEngine::beginPreset` publishes them (shell: `applyStateImpl`, `finishProgramLoad` in `shell-mpc/synthyboy_mpc.cpp`). The audio thread keeps the parameter snapshot and the content of the old state while a stage is open (`presetStaged` against `presetApplied`).
- **The ramp.** With sound at the output (peak above `kPresetSilentPeak`) the output goes down linearly over `kPresetFadeSeconds` (8 ms, `core/engine/synth_engine.h`); at the first block start after the ramp `applyPresetBoundary` runs and the staged state is taken. With silence the swap is at the next block start. Events that arrive between the request and the swap (at most `kPresetDeferredEvents`) are kept and played in the new state.
- **What the swap restores** (what a fresh engine starts with): voices (killed and reset, derived caches dropped by a new `baseEpoch`), held keys, note and voice counters, the effect racks (state and LFO phases), the global LFO phases and random seeds, the start ledger, the smoothed master gain (at its target at once), the output stage trim of the shell (`OutputStage::snapGain` when `presetSwaps()` moves). Controllers of the player (bend, mod wheel, pedal) and the mixer masks are not part of it.
- **A module keeps a memory of the note counter** (Hyperdim, Bode retrigger): their `reset` clears it.
- `test: core/tests/test_preset_swap.cpp` (the same preset is bit-identical fresh, after one note and after fifty notes plus another preset; first note level; a held chord has no step above the bound of ramp length and level; the first note after a switch equals the fresh preset; every effect restarts as new).

## Open

- Spectral Vowel Freeze (one Spectral oscillator, manual position between two analysis frames) differs between its first note in an engine and every later note by float rounding (largest difference about 1e-7 of the level). Everything the voice, the oscillator and the scratch hold is equal at the note start (hashed), the difference arises later in the frame synthesis. The test accepts it for that preset only (`closeTo`).
