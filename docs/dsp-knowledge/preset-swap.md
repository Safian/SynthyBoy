# Preset swap

## Audio block order

[`SynthEngine::process`](../../core/engine/synth_engine.cpp) keeps the event cursor and snapshot decisions on the stack. The [engine header](../../core/engine/synth_engine.h) separates parameter writers, content publishers, resource transfers, display requests, published values and audio state.

1. `snapshotBlock` applies a due swap or defers events during the fade. It snapshots parameters and pins the assets.
2. `beginControlPeriod` ticks modulation, FX and latency at a control boundary, including when a host block spans several periods.
3. `dispatchEvents` replays deferred events before new input and returns the next chunk boundary.
4. `renderChunk` mixes voices, buses and master, runs the fade and advances the sequencers. The old content pin survives until both the control period and table crossfade have ended.
5. `finishBlock` records peaks, drains trailing events and publishes the requested readout.

The Key 61 median and p99 ranges overlap before and after the split for [basic](../measurements/README.md#m-701) and [heavy](../measurements/README.md#m-702). The synthetic heavy load exceeds the block budget in both versions.

## Facts

- **One entry point.** `IEngine::setPresetParams` only stages the values; `IEngine::beginPreset` publishes them (shell: `applyStateImpl` and `runProgramLoad` converge at `applyAudibleProgram` in `shell-mpc/synthyboy_mpc_lifecycle.inc`). The audio thread keeps the parameter snapshot and the content of the old state while a stage is open (`presetStaged` against `presetApplied`). `beginPreset` publishes the stage count it covers and the swap marks exactly that count as applied, so a stage whose request never came is covered by the next request.
- **The ramp.** With sound at the output (peak above `kPresetSilentPeak`) the output goes down linearly over `kPresetFadeSeconds` (8 ms, `core/engine/synth_engine.h`); at the first block start after the ramp `applyPresetBoundary` runs and the staged state is taken. With silence the swap is at the next block start. Events that arrive between the request and the swap (at most `kPresetDeferredEvents`) are kept and played in the new state. A host stop cancels older deferred events. If the fade queue cannot fit a release or stop, recovery clears its older events and runs a global All Sound Off before it replays the remaining stream.
- **What the swap restores** (what a fresh engine starts with): voices (killed and reset, derived caches dropped by a new `baseEpoch`), held keys, note and voice counters, the effect racks (state and LFO phases), the global LFO phases and random seeds, the start ledger, the smoothed master gain (at its target at once), the output stage trim of the shell (`OutputStage::snapGain` when `presetSwaps()` moves). Player controllers (bend, mod wheel, pedal) remain live. The audio thread retains the sounding Solo and Mute masks through staging and the fade, then takes the edited pair at the swap. MAIN Mute starts at its target on the first render and at each swap. Muting a silent output takes effect immediately. Live unmute and muting audible output ramp over the current control chunk. See `mixer_preset_keeps_the_old_masks_until_the_swap` and `mixer_master_mute_independent_of_fx_bypass`.
- **Concurrent parameter edits.** The mirror holds the desired value. Each engine cell has one publisher. Overlapping writers mark it for another pass without waiting. After two contended passes the display poll drains pending requests. Audio also picks up at most one per block so publication continues if the display thread cannot start. Both read the latest mirror, which is already the source for saving. Preset staging reconciles overlapping writes before publishing the swap.
- **Host and save state.** As soon as a background program load starts, the shell's parameter mirror, content, and desired mixer masks describe the requested preset. The mixer keeps its previous audible masks until the swap is ready. Both mixer edit paths update the desired masks; the swap publishes the latest edited masks. Chunk serialization takes the state lock before it reads parameters or masks and holds it through the content and shell metadata read. A concurrent whole-state load therefore cannot mix fields from different presets. The audio thread takes no state lock.
- **A module keeps a memory of the note counter** (Hyperdim, Bode retrigger): their `reset` clears it.
- **A library oscillator starts every note alike** (Sample, Granular, Spectral, Multisample: `LibOsc::resetForNote`, `core/engine/osc/lib_osc.cpp`): the reset clears the lane gains and the flag that says an update has run (`anyPlaying`), so the first control period of every note has the lane gains at their targets, with no ramp up from the cleared lanes.
- `test: core/tests/test_preset_swap.cpp` (the same preset is bit-identical fresh, after one note and after fifty notes plus another preset, with no exception; first note level; a held chord has no step above the bound of ramp length and level; the first note after a switch equals the fresh preset; every effect restarts as new).

## Project restore

After `effSetChunk`, a real parameter edit or a new program ends echo suppression. Reselecting the saved program once preserves the chunk. The fallback window allows twice the observed delay to the parameter pass ([m-700](../measurements/README.md#m-700)). That run showed a reserved parameter toggle. Full-table replays in both directions are additional cases in `shell-mpc/tests/play_restore_host.cpp`.

During this window a touch on Tuning KEY, the compact Play PAN/FILTER dial or a Voice step dial admits writes to just that native handle between touch-down and release. A new restore clears the gesture. The VST parameter callback carries no touch identity, so a write arriving before the observed touch or after release remains suppressed. A simultaneous replay of the touched handle cannot be distinguished from the gesture.

## Cold program requests

`applyProgramState` in `shell-mpc/synthyboy_mpc_program_state.inc` asks `backgroundLoadWanted` whether to decode in the background. It requires live audio, an engine and content store, asynchronous loads enabled, and a negative `IEngine::contentReadyFor` result. Samples, instruments, impulses, missing built-in or file tables and missing morph spectra can require preparation. Ready programs and `effSetChunk` load synchronously. Offline hosts such as `chunk_load_host` can request `kVendorSynchronousLoads` via `effVendorSpecific` after `effOpen` (see `shell-mpc/vendor_calls.h`).

During preparation the previous preset plays. Under `contentMutex`, `runProgramLoad` takes the latest parameter mirror and mixer edits. A changed `contentPublishSeq` (curve edit or undo) invalidates the decoded result and forces preparation from the current content. The wavetable registry queues disk writes separately.

Each instance owns up to two lazily started helpers and one replaceable waiting request. An in-flight decode can finish while the next selection proceeds on the second helper. When both are busy the newest selection replaces the unclaimed one. The serial is checked before decoding and again under the state lock before the swap. If no helper starts, synchronous fallback preserves the caller’s scheduling policy. Shutdown cancels the queued request and joins both helpers before releasing the content store. No helper waits for a slot while holding the state lock.

The program diagnostics separate skipped requests, completed decodes, stale results, full background commits, failed preparation and partial commits. A preparation exception leaves the current engine content in place without opening a stage. The host still names and saves the requested program. If engine publication fails after staging, mixer, limiter, trim and the matching swap request still complete. The new parameters can then refer to earlier content, so this is a partial commit. An overlay failure after the swap leaves the new sound intact. Either failure is surfaced through the content status for four seconds. The next selection clears the diagnostic. See `testLoadBurst` and `testLoadFailures` in `shell-mpc/tests/program_change_content_host.cpp`.

## Saving queued edits

While holding the state lock, [chunk capture](../../shell-mpc/synthyboy_mpc_program_state.inc) applies pending macro names, LFO shapes, Note and Velocity curves and PZ curves to a private copy. It uses the [display polls’ generation and validation checks](../../shell-mpc/synthyboy_mpc_content.inc) without draining the queues, committing undo or publishing to the engine. A poll takes the state lock before removing requests and holds it through publication. If the lock is busy, the requests stay queued for the next tick.
