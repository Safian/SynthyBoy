# Voice Control execution

## Facts

[Voice::evaluateVoiceControl](../../core/engine/voice/voice.cpp) reads the [parameter table](../../core/src/param_table.cpp).

- Each note start or recall advances the 1–8 step sequence. A voice keeps its assigned number. Legato advances the step but retains random draws. The sequence resets on engine reset and at a preset boundary (see [applyPresetBoundary](../../core/engine/synth_engine_params.cpp)).
- Disabling `voicectl.on` (default on) neutralizes held voices, timing offsets and routes using Voice Index, Mod 1 or Mod 2 as primary or auxiliary sources. It preserves settings, routes and the counter.
- PAN / DETUNE TARGETS masks only pan and tuning on A–D and Noise. `voicectl.osc.d` maps to Osc D (`vc.mask[3]`). Cutoff, envelope variation, MOD1/MOD2 and global scaling remain independent. See `voice_voice_control_targets_are_pan_detune_only` and `voice_voicectl_osc_d_and_warp_z_and_ratio_src_and_mod_source_and_mixer_strips`.
- A new note has the noise level of its own velocity from the first sample; only a level change inside the note is ramped (`test: preset_sounds_the_same_fresh_after_one_note_and_after_fifty_notes_and_another_preset`).
- PAN moves twice its value: a step of 50% is a hard side, random 50% spreads over the whole width. Step DETUNE is in cents, random DETUNE at 100% is ±20 cents. The 10× switch scales random depth only. Generated and sample Noise take the same selected offset regardless of key tracking. See `voice_voice_control_noise_detune_and_random_tenfold`.
- Every oscillator, envelope and filter has random numbers of its own. CUTOFF moves the knob: a step of 100% is half its way (67.5 semitones), random only closes the filter (0 to −67.5 semitones at 100%). Test: `voice_voice_control_ranges_and_own_draws`.
- Envelope duration scales by `2^(step/100 + random*depth/100)` times the global percentage. This affects delay, attack, hold, decay and release. Sustain and curve values stay fixed. See `voice_voice_control_envelope_scaling_random_and_sources` and `voice_legato_note_takes_the_envelope_scaling_of_its_step_without_modulation`.
- The envelope and the LFO time scaling go from 10 to 1000 % on a logarithmic scale and are modulated per voice on it ([m-1273](../measurements/README.md#m-1273)). The LFO rate is divided by the percentage; Snap takes the 19 equal steps of the knob as ratios: 1/8, 1/7 .. 1/2, 2/3, 3/4, 1, 4/3, 3/2, 2 .. 8.
- `SynthEngine::controlTick` scales shared Free-run/mono and global RND clocks. Voice scales local/poly and HOST/KEY clocks. Each clock scales once. See `voice_voice_control_scales_shared_and_local_lfo_clocks`.
- `SynthEngine::updateClockRateMod` applies the slots on rate and key tracking to the shared clocks (Free-run and mono LFOs, Free-run random LFOs). Voice sources read the newest voice and keep its last value. Rise and Fall do not act there. The rate of an LFO follows its fourth-root dial law; random LFO rates and the key tracking offsets add the sum of their slots. See `voice_shared_lfo_clocks_follow_rate_modulation`.

## Stepped pitch modulation

- `osc#.octave_mod` moves the transpose in whole octaves (-4 .. 4), `osc#.semitone_mod` in whole semitones (-12 .. 12, [m-1326](../measurements/README.md#m-1326)); a route on `osc#.transpose` slides it. The knob is a stepped parameter: value `n` of `0 .. N` stands at `n / N` of the range, and the place moved by the modulation is read back as `min (N, floor ((N + 1) x))`, the published conversion of the [VST 3 stepped parameters](sources.md#stepped-parameters). It gives every one of the 60 measured points ([m-1249](../measurements/README.md#m-1249)). Code: `steppedMove`, `movedTranspose`. The moved knob stops at the end of its own range (12 semitones plus 1 stay 12, [m-1298](../measurements/README.md#m-1298)). A multisample takes its zone by the key moved this way, routes included ([m-1309](../measurements/README.md#m-1309)).

## Output limit

- The engine's output is linear up to 4.0 (12 dB above full scale) and clips hard there, behind the master volume (`outputLimit`, `core/engine/dsp/master_stage.h`). The clip flag reports samples above this limit. Test: `test_master_stage`, `engine_take_clip_flag_reports_safety_limit`.
- The limiter of the MPC shell comes behind it (`shell-mpc/output_stage.h`).

## MIDI note and clip lifecycle

- MIDI All Sound Off (CC 120) stops the addressed channel's voices with the engine's short kill ramp. All Notes Off (CC 123) releases them through the envelopes. Both clear the channel's held sequencer keys and pending clip launches or steps. Arpeggiated notes follow the channel of the key that supplies their pitch. Other channels keep their held keys and sounding voices.
- Simple key clips follow the last held key at their launch grid. If a pending launch is cancelled, the current clip continues when its trigger is still the last held key. Otherwise the next grid point releases the current clip and plays the last remaining trigger, if any.
- The host MIDI inbox reserves slots for note releases, pedal up, and CC 120/123. A host stop or a full inbox that rejects one of these events fences the old queue, then the audio callback emits a global All Sound Off before any newer events. The stop has its own slot in a full render block, and newer events retain their frame order.
- Regressions: `key_clip_player_reconciles_the_sounding_key_when_a_pending_launch_is_cancelled` and the `midi_channel_stop` cases in `core/tests/test_synth_engine.cpp`.

## Two notes on one key

`master.same_note` ([m-1201](../measurements/README.md#m-1201), `SynthEngine::noteOn`, `Voice::cutShort`). Test: `test_same_note.cpp`.

- Stack (default): both sound. The release of the key ends both.
- Steal: the older one ends, also when it is already released. Its release keeps the share it has run through; the rest runs as if the whole stage lasted the time since the note off plus 20 ms (never longer than its own time) (`Envelope::cutRelease`, [m-1202](../measurements/README.md#m-1202)).
- A note of the arpeggiator or of a clip ends only its own voice.

## Start phase

- Unison sides, one law for every oscillator type (`unison_voices.h`): the outermost left voice is the sharp one, inwards the sides alternate ([m-1256](../measurements/README.md#m-1256)). A comparison of the sum of both channels cannot see exchanged sides: compare left and right on their own.
- Unison modes bend the place x of a pair (0 centre .. 1 outermost): Super tan (x) / tan (1), Exp x squared, Inv sin (pi x / 2); Random draws every voice of every note on its own ([m-1257](../measurements/README.md#m-1257)). Mode and Stack count for all oscillator types with voices; the gain of a multisample voice does not fall with the count ([m-1258](../measurements/README.md#m-1258)).
- Unison Stack: each pair is one step of the pattern; with an even voice count the voice tuned down is one step ahead. Power Chord puts a fifth on every fourth step ([m-1255](../measurements/README.md#m-1255)).
- A point of a drawn LFO moves by `amount x source + offset` in time, level or curve (the curve on the scale of its knob, 0 to 1). Every source counts from 0 to 1, an LFO too. A route that swings around its middle has the offset `-amount / 2`; a stored value adds to it ([m-1281](../measurements/README.md#m-1281)).
- Envelope curves default to 60 for attack, decay and release ([m-1254](../measurements/README.md#m-1254)). One law gives the bend of every curved segment, `segmentBendOfKnob` in `env_curve.h` ([m-1269](../measurements/README.md#m-1269)); modulation moves an LFO point curve on that knob scale ([m-1270](../measurements/README.md#m-1270)).
- Random phase: the first draw of a note is shared by all oscillators, the other unison voices have draws of their own. The range is the square of the knob (`WtOsc::startRandomPhase`).
- Polyphony 1: the phase runs on from the previous note while that one still sounds, its release included. After silence the note starts with a new draw.

## Velocity and voice state of overlapping notes

Code: `SynthEngine::startNote`, `Voice::legatoTo`, `Voice::inheritNote`. Test: `voice_overlapping_notes_take_the_velocity_of_the_voice_mode`.

- One voice, no legato: each note has its own velocity. The held key that sounds again after a release has the velocity it was played with, not that of the released key.
- One voice with legato: the voice keeps its envelopes, random numbers and alternation. Without a portamento time it also keeps the velocity of its first note, with any portamento time it has the velocity of the sounding key.
- More voices with legato: every key keeps its own voice. A new note takes the envelopes, velocity, random numbers and alternation of the held voice.
- The note source always follows the new key. Alternate 1 is on for the first note.

## Random LFOs: clock and values

Sample and hold, Lorenz and Rossler (`Voice::startRandomLfo`, `SynthEngine::readRandomLfo`). Test: `voice_random_lfo_clocks_and_values_follow_trigger_and_mono`.

| Mode | Clock | Values |
|---|---|---|
| Retrigger | starts at each note | own ones of every voice |
| Retrigger, Mono | starts at a note on while no voice sounds | one LFO for all voices |
| Free-run | runs on from the start of the engine, all voices step together | own ones of every voice |
| Free-run, Mono | the same | one LFO for all voices |

- An attractor with Free-run starts at the shared position on the first note of a voice and then runs on over the notes and the silence of that voice.
- The numbers come from the generator of the engine, uniform from -1 to 1. A random sequence is not reproducible between two instruments, so a sound with such an LFO is compared over several seeds.

## Path LFOs, random LFOs 5 to 10, retrigger inputs

- A path LFO (`content.lfo_shapes[].path`) walks its corners in equal time per segment, a bent segment along a circular arc: x is the source `lfoN`, y the source `lfoN_y` (bottom value for any other shape). Corners and bends follow point modulation; a point reference with a second source (`aux`, `center`) moves the point by `offset + amount * aux * (source - center)`. `test: voice_path_lfo_outputs_x_and_y_and_moves_its_corners`
- The sources `rlfo5` .. `rlfo10` and every `_y` output cost nothing unless a slot or a shape point reads them; the random LFOs 5 .. 10 share one control group. `test: voice_random_lfo_beyond_the_fourth_moves_its_destination`
- A `retrig.*` destination restarts its source when the modulated value reaches 100 %, once per crossing: an envelope attacks from where it is (held again also after the key), an LFO of the voice restarts unless it is free running or mono, an oscillator and the noise start as at a note on. `test: voice_retrigger_input_starts_the_envelope_again`

## Per-period derivations

- **Oscillator fields.** Each epoch derives `Voice::OscPart`. Between epochs `oscFieldMasks` refreshes groups touched by the matrix in either the current or previous period so released keys return to base values. Groups cover route, wavetable, pitch, frame, level/pan, unison, warp, morph and library keys. Unclassified oscillator keys refresh all groups, unread keys none. `kSavingVoiceControl` selects whole-part reference reads.
- **File oscillator pitch.** `Voice` includes the Semitones, Harmonics or Ratio conversion of Coarse in `LibParams::transposeTune`. It changes playback pitch independently of the MIDI key used for slice and SFZ selection. Only a declared wavetable uses Key Fold. File oscillators keep the key range active even during missing-file fallback.
- **Scan timing.** Lock scales speed by BPM / 120. To BPM independently multiplies speed by region duration divided by the duration of the specified beats. Only To BPM reads Beats.
- **Grain timing.** Grains divides the requested grain count by the free or synchronized duration. With Percent it uses the free duration for this calculation, then sets the sounding length to the selected percentage of one spawn interval. The rate is limited to 0.01–1000 Hz and the length to 1 ms–10 s (64 s with Percent). Each unison cloud receives the integer share of Max Grains, clamped to 1–48.
- **Morph.** Frame Map controls wavetable morphing. A spectral file uses the analyzed sample directly and does not read the three morph parameters.
- **Random start of a file.** Random phase moves the start of a Sample, Spectral or Granular note forward by a uniform draw of 0 .. 0.183 s of the file, times the cube of the amount (measured at 60, 75 and 100 %, files of 1, 4 and 12 s, 24 and 48 kHz, host rates 44.1 and 48 kHz: the same seconds). `LibOsc::beginType`.
- **Multisample starts.** `LibOsc` scales one note-seeded fraction by Random phase for all attack layers and unison voices. `SampleVoice::seekFraction` applies it within the selected region. Zero preserves the SFZ offset. Release triggers keep their own SFZ start.
- **Filter settings.** Per filter, `FilterSetupMemo` caches key track, cutoff and both pan shifts. `lvlKey` and `lvlGain` cache level. Keys compare argument bits and ±0 gives unity. Even a bypassed filter scales its copied signal by level. `referenceControl` recalculates each period. See `filter_setup_memo_gives_the_settings_the_calls_give_for_every_kind_of_argument` for repeats, signed zeros, denormals, NaNs and infinities.
- **Render tail.** `Voice::render` uses cached `pidx`. Unity gain at both period endpoints skips the ramp and multiplications. `simd::addTo` replaces unity-scaled adds. Under flush-to-zero, downstream readers also treat subnormal inputs as zero. Result-only flushing on x86 is outside this contract. `SynthEngine::addGhosts` computes gain once per sample across four buses.
- **Unchanged snapshot.** If loaded parameter bits and content match, `SynthEngine::process` accepts the generation without moving `statSnapshots`, `snapEpoch` or `baseEpoch` or marking `blockDirty`. FX budget, idle racks, master volume, routing, bus gain and latency then avoid redundant derivation. `setParam` suppresses identical writes but preserves side effects. `kSavingParamDiff` selects the reference. See `param_snapshot_a_write_of_the_held_value_derives_nothing_again` and `param_snapshot_whole_preset_and_unchanged_values`.
- **Voice count gain.** `updateVcg` caches `pow(n_eff, −alpha)`, `log10(n_eff)` and `pow(10, dB / 20)` by argument bits. `kSavingVcgCache` selects the reference.
- **LFOs nothing reads: the newest voice only.** An LFO that no slot reads (`TickGlobals::usedSources`) feeds only the display, and the display reads the newest voice (the largest serial of the active voices, `TickGlobals::newestSerial`, found by `SynthEngine::controlTick` before the voices tick). The other voices still advance the clock, the age and the display position of such an LFO on the schedule the economy mode gave it (every period, or every fourth at tier low) but skip the shape and the smoothing (`Voice::lfoValue (..., advanceOnly)`); a voice that starts evaluates all of them. Audio of a fixed patch is bit identical: an LFO that a slot reads is never skipped, and the clock, the age and the phase of the skipped ones are those of the reference. What differs: (1) the display value of an unused LFO in a voice that is not the newest is not made (stale `lfoOut`, `src` and the smoothing state); if the newest voice ends in the last control period of a block, the voice that becomes the newest shows the value of its own last evaluation until the next block. (2) After an edit that newly routes an LFO that a voice skipped, the first evaluation starts the smoothing at the value instead of at the state of an earlier period (`lfoSkipped` marks it); the audio then differs from the engine that evaluated all, to the smoothing, and agrees again within a few smoothing times (measured on the voice rig: LFO 1, 80 ms smoothing, the first period after the edit differs by 0.187, 600 periods later by less than 1e-6). `test: voice_opt_unused_lfo_display_skip_keeps_the_sound_and_the_clocks` (100 random patches, 88 318 periods with a skipped LFO: every state field, the sound and the sources that are read bit for bit), `voice_opt_engine_unused_lfo_display_skip_sounds_the_same` (the engines with and without, fixed patches, notes, steals, releases), `voice_opt_engine_unused_lfo_display_readout_of_the_newest_voice_is_the_same` (the whole readout, `liveSource` and the LFO positions of the newest eight voices, block by block), `voice_opt_unused_lfo_newly_routed_starts_its_smoothing_at_the_value`. The reference is `kSavingLfoDisplay`; the tests that edit a patch while voices sound run both engines with it set, since an edit that routes an LFO is not bit identical by design.
- **Readout demand.** [setReadoutTargets](../../core/engine/synth_engine_readout.cpp) sets a 256-block countdown. `voiceStats` and `copyReadout` refill it below half. `publishStats` and `writeReadout` run once per block while active. After expiry a poll wakes publication on the next block and meters restart without stale peaks. `writeReadout` finds the newest voice and top eight voices in one active-voice pass, uses a fast IEEE-754 `log2` meter conversion without `std::log10`, and only clears dropped voice/grain readout slots using a high-water mark. `publishMissing` still runs every block. `kSavingReadoutCadence` selects the always-write reference.
- **Lazy oscillator reset.** `WtOsc::clearState` tracks `oscTouched` (set in `update` and `renderSignal`) so note-on retriggers skip reconstructing disabled oscillators that have not run since the previous clear.
- **Log-law parameters.** `ModValueMemo` in `core/engine/matrix/mod_matrix.h` caches `log2Seconds`, `log2Hz` and `note` reads per voice in 16 direct-mapped 20-byte slots. Zero delta bypasses conversion. Matching base and delta bits reuse the result. A new delta reuses the base logarithm and evaluates one `exp2`. Global and FX reads bypass this memo. See `destBaseLog`, `destValueFromLog`, [host cost](../measurements/README.md#m-105) and [device A/B](../measurements/README.md#m-153) (overlapping ranges on XL).

- **Muted wavetable voice pitch.** `WtOsc::deferSilentVoice` keeps the same frequency increments as the full oscillator update. Odd unison counts reserve lane zero for the centre voice. The remaining pairs derive their lane indices from the pair number and end at the last active lane of the clamped count. Regression: `wt_osc_muted_voice_keeps_every_unison_lane_at_the_limit` checks both unison laws, the odd and even counts near the limit, and requests above the limit.

## Sparse modulation amount accumulators

`ModMatrix::evaluate` clears only compiled amount-route targets on sparse graphs, rather than clearing both complete slot arrays on each evaluation. The target mask guards every subsequent read; repeated targets are cleared before any accumulation, and destination order is unchanged. Dense graphs and the reference evaluator retain the full clear.

External modulation sums same-destination offsets in the shell, with one writer per destination across instances and acyclic local instance edges; its [control-rate contract](../usermanual/en/modulation.md#external-mpc-destinations) does not change the engine evaluator. Direct endpoint writes attempt both state locks without waiting; the source generation and target identity are guarded under those locks. The section profiler uses render-thread-local totals for the [developer diagnostics](../PERFORMANCE.md#developer-only-live-diagnostics).

The shell’s note-relative delay gate reads the newest sounding voice’s elapsed age from the existing live readout and uses the current tempo for beat-sync. An idle engine reports a negative age, so a positive delay contributes no modulation until a voice reaches it. This is control-rate, not sample-accurate; `synthyboy_test_displays` checks newest-voice reset and idle behavior.

## Bounded control work

The sequencer tracks the occupied prefix including holes for arp notes, extended clip notes and pending launches. Activation extends the bound. The scheduler trims only the inactive suffix. This preserves first-free allocation order, note deadlines and the sample clock even when transport input stops. See `SynthEngine::nextSequencerFrames` and `playSequencers` in `synth_engine_sequencers.cpp`.

`Voice::tick` clears the full source table on note start before the partial initial evaluation. The complete update assigns every source and clears the sentinel. Random LFO X and Y share a fade per side. The two sides read it separately because `clearMod()` runs between them.

## Voice count and block cost

The same number of voices can have very different costs ([Key 61](../measurements/README.md#m-1096), [XL](../measurements/README.md#m-1097)), and a larger requested chord raises the sweep p99 ([Key 61](../measurements/README.md#m-1098), [XL](../measurements/README.md#m-1099)). The concurrent count can differ from the chord size. Count held and released voices at block end and track the peak number rendered in any control span, including kill fades.

[SynthEngine](../../core/engine/synth_engine.cpp) finds the newest surviving modulation source after each voice ticks, since the tick can end a voice. Block-end reporting reuses the count returned by killExcess. [Voice](../../core/engine/voice/voice.cpp) reads the amplitude and velocity ramp once for both channels in the full-period NEON mix. A constant finite velocity stays in a register unless another target needs the general path. Auxiliary gates and declick keep their original arithmetic.


## Control invalidation by group

The block snapshot maps a changed base parameter through the same group table as modulation. Each envelope, LFO and random LFO has a generation shared by the voice pool. A cutoff sweep therefore leaves unrelated control settings valid. A full snapshot, content replacement, preset boundary or change of transfer law invalidates all groups. Standalone voices can still use the base generation. Per-voice modulation history, tempo, tuning, rate and voice factors remain part of the relevant reuse checks. The envelope keeps its curve denominators while the curves match. Key-synced LFOs derive their rate from the current pitch.

Compare the same active voices and filter models at playback speed ([Key](../measurements/README.md#m-1115), [XL](../measurements/README.md#m-1116)), under continuous load ([Key](../measurements/README.md#m-1117), [XL](../measurements/README.md#m-1118)) and in the release sweep ([Key](../measurements/README.md#m-1113), [XL](../measurements/README.md#m-1114)).

## Sparse parameter reads and stereo sources

A changed parameter publishes its value, then its bit in the engine's fixed write mask, then the parameter generation. At the block boundary the audio thread claims nonempty words before reading their values. A later write leaves its bit for the next snapshot. Recheck the float bits against the previous base so a write followed by a return to the original value can still leave the snapshot unchanged. Content changes and preset boundaries retain their own invalidation paths. The full reference path reads every parameter.

Both note previews use identical source lanes. During normal ticks the compiled matrix source mask includes auxiliary inputs. Only LFO, random LFO and Stereo inputs require the separate right source buffer. Other inputs share the left buffer while the matrix still computes independent channel state. See the [thread and memory comparison](measurement.md#thread-time-memory-and-scheduling).

## Scan of the sample oscillators

`sample.scan` × `sample.scan_range` is the speed of the play head against the recording ([m-1284](../measurements/README.md#m-1284)).

- With `sample.scan_to_bpm` the whole file lasts `sample.length_beats`, whatever part of it plays. The scan then only gives the direction.
- The importer takes the next larger range and half of the stored rate, because the source knob goes from -200 to 200 % and a modulation moves it over all of that.

## Velocity curve

The curve is a table of 128 whole velocities, one for each played velocity (`compileVelocityCurve`). Every segment takes round(length × 127) entries, the last one what is left; entry i of m lies at i / m of its segment, and velocity 127 reads the end point. The result is rounded to a whole velocity. So a point on a straight line moves the result by up to one velocity, which can choose another layer of a multisample ([m-1307](../measurements/README.md#m-1307)). Without a curve the table is the one of the straight line: round(velocity × 127 / 128).

## Start of a note: level, pan and table position

Measured ([m-1314](../measurements/README.md#m-1314)) by moving one knob with an envelope without an attack, or with a drawn LFO whose shape jumps at its first point, against the knob at the target.

- **Level, pan and Voice Amp** start from the value in front of the note (envelopes at 0, a drawn LFO on its first point) and close 5 % of the gap on each of two reads per sample, about 10 samples. Macros, velocity and note count at once. `Voice::setStartGlide`, `glideFromStart`.
- **Table position:** starts from the same value and cross-fades to the new one in 192 samples. Every later change of the position takes 192 samples too and starts when it happens (`WtOsc::kMorphRebuild`; tier low 512).
- **No glide:** warp amounts, coarse, fine, octave, and cutoff, resonance, drive, wet and level of the filters.
- A voice that goes on from a sounding note (mono, legato) keeps its values and does not glide.

Test: `voice_level_glides_from_the_value_in_front_of_the_note`.
