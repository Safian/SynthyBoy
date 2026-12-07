# Preset swap

## Facts

- **One entry point.** `IEngine::setPresetParams` only stages the values; `IEngine::beginPreset` publishes them (shell: `applyStateImpl`, `finishProgramLoad` in `shell-mpc/synthyboy_mpc.cpp`). The audio thread keeps the parameter snapshot and the content of the old state while a stage is open (`presetStaged` against `presetApplied`).
- **The ramp.** With sound at the output (peak above `kPresetSilentPeak`) the output goes down linearly over `kPresetFadeSeconds` (8 ms, `core/engine/synth_engine.h`); at the first block start after the ramp `applyPresetBoundary` runs and the staged state is taken. With silence the swap is at the next block start. Events that arrive between the request and the swap (at most `kPresetDeferredEvents`) are kept and played in the new state.
- **What the swap restores** (what a fresh engine starts with): voices (killed and reset, derived caches dropped by a new `baseEpoch`), held keys, note and voice counters, the effect racks (state and LFO phases), the global LFO phases and random seeds, the start ledger, the smoothed master gain (at its target at once), the output stage trim of the shell (`OutputStage::snapGain` when `presetSwaps()` moves). Controllers of the player (bend, mod wheel, pedal) and the mixer masks are not part of it.
- **A module keeps a memory of the note counter** (Hyperdim, Bode retrigger): their `reset` clears it.
- **A library oscillator starts every note alike** (Sample, Granular, Spectral, Multisample: `LibOsc::resetForNote`, `core/engine/osc/lib_osc.cpp`): the reset clears the lane gains and the flag that says an update has run (`anyPlaying`), so the first control period of every note has the lane gains at their targets, with no ramp up from the cleared lanes.
- `test: core/tests/test_preset_swap.cpp` (the same preset is bit-identical fresh, after one note and after fifty notes plus another preset, with no exception; first note level; a held chord has no step above the bound of ramp length and level; the first note after a switch equals the fresh preset; every effect restarts as new).

## External preset conversion

- The preset converter uses the source keyboard's one-based root index. Zero disables pitch conforming. The tempo LFO mapping is based on the source plug-in's displayed beat subdivisions, including dotted and triplet positions, and checked by rendering an isolated amplitude LFO.
- Imported curve segments fit the source bend setting to the engine's normalized exponential shape. The fit comes from isolating the amplitude modulation and sweeping the bend settings on an authored LFO. This is an approximation.
- `synthyboy_test_serum_import` checks the root enum, beat divisions, curve mapping, and exported MIDI note timing. The converter emits a report separately from the native preset.
