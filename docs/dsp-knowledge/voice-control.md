# Voice Control execution

## Facts

[Voice::evaluateVoiceControl](../../core/engine/voice/voice.cpp) reads the [parameter table](../../core/src/param_table.cpp).

- Each note start or recall advances the 1–8 step sequence. A voice keeps its assigned number. Legato advances the step but retains random draws. The sequence resets on engine reset and at a preset boundary (see [applyPresetBoundary](../../core/engine/synth_engine_params.cpp)).
- Disabling `voicectl.on` (default on) neutralizes held voices, timing offsets and routes using Voice Index, Mod 1 or Mod 2 as primary or auxiliary sources. It preserves settings, routes and the counter.
- PAN / DETUNE TARGETS masks only pan and tuning on A–D and Noise. `voicectl.osc.sub` maps to Osc D (`vc.mask[3]`). Cutoff, envelope variation, MOD1/MOD2 and global scaling remain independent. See `voice_voice_control_targets_are_pan_detune_only` and `voice_vc_osc_d_and_cross_mod_z`.
- Random PAN depth is 0–100%, step PAN is −100…100%. Random DETUNE is 0–100 cents. The 10× switch scales random depth only. Generated and sample Noise take the same selected offset regardless of key tracking. See `voice_voice_control_noise_detune_and_random_tenfold`.
- Envelope duration scales by `4^(step/100 + random*depth/100)` times the global percentage. This affects delay, attack, hold, decay and release. Sustain and curve values stay fixed. See `voice_voice_control_envelope_scaling_random_and_sources` and `voice_legato_note_takes_the_envelope_scaling_of_its_step_without_modulation`.
- LFO Percent scales duration, Rate scales frequency. `SynthEngine::controlTick` scales shared Free-run/mono and global RND clocks. Voice scales local/poly and HOST/KEY clocks. Each clock scales once. See `voice_voice_control_scales_shared_and_local_lfo_clocks`.

## MIDI note and clip lifecycle

- MIDI All Sound Off (CC 120) stops the addressed channel's voices with the engine's short kill ramp. All Notes Off (CC 123) releases them through the envelopes. Both clear the channel's held sequencer keys and pending clip launches or steps. Arpeggiated notes follow the channel of the key that supplies their pitch. Other channels keep their held keys and sounding voices.
- Simple key clips follow the last held key at their launch grid. If a pending launch is cancelled, the current clip continues when its trigger is still the last held key. Otherwise the next grid point releases the current clip and plays the last remaining trigger, if any.
- The host MIDI inbox reserves slots for note releases, pedal up, and CC 120/123. A host stop or a full inbox that rejects one of these events fences the old queue, then the audio callback emits a global All Sound Off before any newer events. The stop has its own slot in a full render block, and newer events retain their frame order.
- Regressions: `key_clip_player_reconciles_the_sounding_key_when_a_pending_launch_is_cancelled` and the `midi_channel_stop` cases in `core/tests/test_synth_engine.cpp`.

## Per-period derivations (CPU review follow-up)

- **Oscillator fields.** Each epoch derives `Voice::OscPart`. Between epochs `oscFieldMasks` refreshes groups touched by the matrix in either the current or previous period so released keys return to base values. Groups cover route, wavetable, pitch, frame, level/pan, unison, warp, morph and library keys. Unclassified oscillator keys refresh all groups, unread keys none. `kSavingVoiceControl` selects whole-part reference reads. See `voice_opt_osc_part_refresh_by_group_touches_every_key_alone` and `voice_opt_voice_state_is_bit_identical`.
- **File oscillator pitch.** `Voice` includes the Semitones, Harmonics or Ratio conversion of Coarse in `LibParams::transposeTune`. It changes playback pitch independently of the MIDI key used for slice and SFZ selection. Only a declared wavetable uses Key Fold. File oscillators keep the key range active even during missing-file fallback.
- **Scan timing.** Lock scales speed by BPM / 120. To BPM independently multiplies speed by region duration divided by the duration of the specified beats. Only To BPM reads Beats.
- **Grain timing.** Grains divides the requested grain count by the free or synchronized duration. With Percent it uses the free duration for this calculation, then sets the sounding length to the selected percentage of one spawn interval. The rate is limited to 0.1–1000 Hz and the final length to 1 ms–8 s. Each unison cloud receives the integer share of Max Grains, clamped to 1–48.
- **Morph.** Frame Map controls wavetable morphing. A spectral file uses the analyzed sample directly and does not read the three morph parameters.
- **Multisample starts.** `LibOsc` scales one note-seeded fraction by Random phase for all attack layers and unison voices. `SampleVoice::seekFraction` applies it within the selected region. Zero preserves the SFZ offset. Release triggers keep their own SFZ start.
- **Filter settings.** Per filter, `FilterSetupMemo` caches key track, cutoff and both pan shifts. `lvlKey` and `lvlGain` cache level. Keys compare argument bits and ±0 gives unity. Even a bypassed filter scales its copied signal by level. `referenceControl` recalculates each period. See `filter_setup_memo_gives_the_settings_the_calls_give_for_every_kind_of_argument` for repeats, signed zeros, denormals, NaNs and infinities.
- **Render tail.** `Voice::render` uses cached `pidx`. Unity gain at both period endpoints skips the ramp and multiplications. `simd::addTo` replaces unity-scaled adds. Under flush-to-zero, downstream readers also treat subnormal inputs as zero. Result-only flushing on x86 is outside this contract. `SynthEngine::addGhosts` computes gain once per sample across four buses. See `voice_opt_voice_state_is_bit_identical` and `voice_opt_engine_with_flush_to_zero_is_bit_identical`.
- **Unchanged snapshot.** If loaded parameter bits and content match, `SynthEngine::process` accepts the generation without moving `statSnapshots`, `snapEpoch` or `baseEpoch` or marking `blockDirty`. FX budget, idle racks, master volume, routing, bus gain and latency then avoid redundant derivation. `setParam` suppresses identical writes but preserves side effects. `kSavingParamDiff` selects the reference. See `param_snapshot_a_write_of_the_held_value_derives_nothing_again` and `param_snapshot_whole_preset_and_unchanged_values`.
- **Voice count gain.** `updateVcg` caches `pow(n_eff, −alpha)`, `log10(n_eff)` and `pow(10, dB / 20)` by argument bits. `kSavingVcgCache` selects the reference. See `voice_opt_voice_count_gain_cache_is_bit_identical`.
- **LFOs nothing reads: the newest voice only.** An LFO that no slot reads (`TickGlobals::usedSources`) feeds only the display, and the display reads the newest voice (the largest serial of the active voices, `TickGlobals::newestSerial`, found by `SynthEngine::controlTick` before the voices tick). The other voices still advance the clock, the age and the display position of such an LFO on the schedule the economy mode gave it (every period, or every fourth at tier low) but skip the shape and the smoothing (`Voice::lfoValue (..., advanceOnly)`); a voice that starts evaluates all of them. Audio of a fixed patch is bit identical: an LFO that a slot reads is never skipped, and the clock, the age and the phase of the skipped ones are those of the reference. What differs: (1) the display value of an unused LFO in a voice that is not the newest is not made (stale `lfoOut`, `src` and the smoothing state); if the newest voice ends in the last control period of a block, the voice that becomes the newest shows the value of its own last evaluation until the next block. (2) After an edit that newly routes an LFO that a voice skipped, the first evaluation starts the smoothing at the value instead of at the state of an earlier period (`lfoSkipped` marks it); the audio then differs from the engine that evaluated all, to the smoothing, and agrees again within a few smoothing times (measured on the voice rig: LFO 1, 80 ms smoothing, the first period after the edit differs by 0.187, 600 periods later by less than 1e-6). `test: voice_opt_unused_lfo_display_skip_keeps_the_sound_and_the_clocks` (100 random patches, 88 318 periods with a skipped LFO: every state field, the sound and the sources that are read bit for bit), `voice_opt_engine_unused_lfo_display_skip_sounds_the_same` (the engines with and without, fixed patches, notes, steals, releases), `voice_opt_engine_unused_lfo_display_readout_of_the_newest_voice_is_the_same` (the whole readout, `liveSource` and the LFO positions of the newest eight voices, block by block), `voice_opt_unused_lfo_newly_routed_starts_its_smoothing_at_the_value`. The reference is `kSavingLfoDisplay`; the tests that edit a patch while voices sound run both engines with it set, since an edit that routes an LFO is not bit identical by design.
- **Readout demand.** [setReadoutTargets](../../core/engine/synth_engine_readout.cpp) sets a 256-block countdown. `voiceStats` and `copyReadout` refill it below half. `publishStats` and `writeReadout` run once per block while active. After expiry a poll wakes publication on the next block and meters restart without stale peaks. `writeReadout` finds the newest voice and top eight voices in one active-voice pass, uses a fast IEEE-754 `log2` meter conversion without `std::log10`, and only clears dropped voice/grain readout slots using a high-water mark. `publishMissing` still runs every block. `kSavingReadoutCadence` selects the always-write reference. See `voice_opt_engine_readout_on_demand_is_the_same_while_it_is_polled_and_waits_when_it_is_not`.
- **Lazy oscillator reset.** `WtOsc::clearState` tracks `oscTouched` (set in `update` and `renderSignal`) so note-on retriggers skip reconstructing disabled oscillators that have not run since the previous clear.
- **Log-law parameters.** `ModValueMemo` in `core/engine/matrix/mod_matrix.h` caches `log2Seconds`, `log2Hz` and `note` reads per voice in 16 direct-mapped 20-byte slots. Zero delta bypasses conversion. Matching base and delta bits reuse the result. A new delta reuses the base logarithm and evaluates one `exp2`. Global and FX reads bypass this memo. See `destBaseLog`, `destValueFromLog`, `mod_value_memo_gives_the_bits_of_modulated_value`, [host cost](../measurements/README.md#m-105) and [device A/B](../measurements/README.md#m-153) (overlapping ranges on XL).

- **Muted wavetable voice pitch.** `WtOsc::deferSilentVoice` keeps the same frequency increments as the full oscillator update. Odd unison counts reserve lane zero for the centre voice. The remaining pairs derive their lane indices from the pair number and end at the last active lane of the clamped count. Regression: `wt_osc_muted_voice_keeps_every_unison_lane_at_the_limit` checks both unison laws, the odd and even counts near the limit, and requests above the limit.

### Instruction counts of these items (x86-64 Linux VM, callgrind; not the Cortex-A17 or A76)

`measured:` `synthyboy_tier_bench --config low --notes 8 --load NAME --seconds 2 --block 128` (689 blocks of 128 frames at 44.1 kHz, tier low), `valgrind --tool=callgrind --toggle-collect='synthyboy::synth::SynthEngine::process*'`, instructions (Ir) inside `SynthEngine::process` only, the tree before these items (`391febd`) against the tree after them. Instruction counts are deterministic; they are not times, and the device runs the same code with other costs for libm, divides and branches.

| Load | Ir before | Ir after | change |
|---|---|---|---|
| Stretched Glass Choir | 1 724.0 M | 1 658.9 M | -3.8 % |
| Acid Saw Reso | 761.0 M | 728.5 M | -4.3 % |
| Lorenz Garden | 2 448.7 M | 2 377.7 M | -2.9 % |
| Diode Saturated Bass | 1 126.9 M | 1 094.5 M | -2.9 % |

Where the change is (Ir over the 689 blocks; before -> after):

| Function | Glass Choir | Acid Saw Reso | Lorenz Garden |
|---|---|---|---|
| `Voice::fillOscPart` (whole part, then by group) | 45.3 M -> 9.8 M | not called alike | 51.5 M -> 10.9 M |
| `Voice::lfoValue` with its smoothing lambda | 41.7 M -> 30.9 M | 41.7 M -> 30.9 M | 24.1 M -> 14.1 M |
| `Voice::render` filter lambda (`runFilter`) | 16.0 M -> 8.5 M | 16.0 M -> 8.5 M | 21.4 M -> 10.2 M |
| `__exp2f_fma` | 3.7 M -> 0 | 3.6 M -> 0 | 6.0 M -> 0 |
| `__powf_fma` | 2.9 M -> 1.4 M | 1.8 M -> 0 | 2.9 M -> 1.6 M |
| `paramIndex ()` | 1.4 M -> 0 | 1.4 M -> 0 | 1.2 M -> 0 |
| `SynthEngine::writeReadout` (nobody polls in the bench) | 7.4 M -> 1.8 M | 7.4 M -> 1.8 M | 6.3 M -> 1.6 M |
| `Voice::tick` plus `fillFilterSettings` (now a function of its own, 8.7 M to 13.1 M) | 93.0 M -> 89.1 M plus 8.7 M | 82.8 M -> 76.5 M plus 8.7 M | 81.5 M -> 74.5 M plus 13.1 M |

Notes: the LFO saving is 10 to 11 M of a 42 M `lfoValue`: what stays is the settings, the clock and the age of every LFO in every voice. `fillFilterSettings` moved out of line (the compiler's choice with the memo in it), so read the sum: on Acid Saw Reso `tick` (-6.2 M) plus the settings function (+8.7 M) plus the exp2f and powf calls (-5.4 M) is -2.9 M, the filter setup memo together with whatever else changed inside `tick` (the unused LFO decision, the oscillator part lookups). The `writeReadout` saving appears only because the bench never polls; a polled engine writes every block. `__cosf_fma` (1.2 M on Acid Saw Reso) also fell to 0: HYPOTHESIS, the master route is no longer derived in blocks whose generation moved without a change; not checked in the bench. The oscillator part saving needs a modulated oscillator key (Glass Choir, Lorenz Garden have them; Acid Saw Reso has none).

Bit identity of the whole change: `synthyboy_preset_render --tier all --wav DIR --chord-wav DIR --float32 --hash` of the tree before and after, a comparison of the `.hash` files of the two render folders: identical, 552 renders (every factory preset at tiers low, medium and high, the single note and the chord; the 32 bit float WAV and its hash). x86-64 Linux, `-ffp-contract` as the build sets it; the engine pairs in `core/tests/test_voice_opt.cpp` compare the same code in one binary.

Wall time on the same VM (not a device, a shared Xeon at 2.1 GHz; across processes, the two binaries alternating before / after x 3, `synthyboy_tier_bench --config low --notes 8 --seconds 6`, the lowest block of a run in percent of the 2.902 ms block): Stretched Glass Choir 5.42, 5.35, 5.42 before and 5.23, 5.27, 5.14 after (every run after below every run before, -3.9 % on the medians of the three); Lorenz Garden 7.35, 7.33, 7.34 before and 7.04, 7.06, 7.00 after (-4.3 %). The medians and the 99th percentiles of those runs spread by more than the difference (one run of each variant had a median of 8.2 to 8.7 %), so only the lowest block is read here; it agrees with the instruction counts above (-3.8 % and -2.9 %).

## Evidence limits

- Tests are Mac offline source/audio checks, not MPC performance/device measurement.
- Dedicated all-envelope release/beats, random-lane independence and voice-steal audio regressions remain outside the focused fixes above; existing sequence/ENV-cache behavior is preserved.

## Sparse modulation amount accumulators

`ModMatrix::evaluate` clears only compiled amount-route targets on sparse graphs, rather than clearing both complete slot arrays on each evaluation. The target mask guards every subsequent read; repeated targets are cleared before any accumulation, and destination order is unchanged. Dense graphs and the reference evaluator retain the full clear. The matrix reference delta comparisons in `test_voice_opt.cpp` cover the amount-route path. The device timing benefit is unmeasured.

External modulation sums same-destination offsets in the shell, with one writer per destination across instances and acyclic local instance edges; its [control-rate contract](../usermanual/en/modulation.md#external-mpc-destinations) does not change the engine evaluator. Direct endpoint writes attempt both state locks without waiting; the source generation and target identity are guarded under those locks. The section profiler uses render-thread-local totals for the [developer diagnostics](../PERFORMANCE.md#developer-only-live-diagnostics).

The shell’s note-relative delay gate reads the newest sounding voice’s elapsed age from the existing live readout and uses the current tempo for beat-sync. An idle engine reports a negative age, so a positive delay contributes no modulation until a voice reaches it. This is control-rate, not sample-accurate; `synthyboy_test_displays` checks newest-voice reset and idle behavior.

## Bounded control work

The sequencer tracks the occupied prefix including holes for arp notes, extended clip notes and pending launches. Activation extends the bound. The scheduler trims only the inactive suffix. This preserves first-free allocation order, note deadlines and the sample clock even when transport input stops. See `SynthEngine::nextSequencerFrames` and `advanceSequencers` in `synth_engine_sequencers.cpp`.

`Voice::tick` clears the full source table on note start before the partial initial evaluation. The complete update assigns every source and clears the sentinel. Random LFO X and Y share a fade per side. The two sides read it separately because `clearMod()` runs between them.

## Voice count and block cost

A larger requested chord raised sweep p99 on both [Key 61](../measurements/README.md#m-1098) and [XL](../measurements/README.md#m-1099). The concurrent count can differ from the chord size. Count held and released voices at block end and track the peak number rendered in any control span, including kill fades.

The slowest [Key 61 blocks](../measurements/README.md#m-1096) clustered during a filter-heavy interval without extra releases. On [XL](../measurements/README.md#m-1097) retriggers also overlapped releases. Even with equal held and rendered counts the interval cost more. The correlation alone cannot identify the responsible filter or resource transition.

[SynthEngine](../../core/engine/synth_engine.cpp) finds the newest surviving modulation source after each voice ticks, since the tick can end a voice. Block-end reporting reuses the count returned by killExcess. [Voice](../../core/engine/voice/voice.cpp) reads the amplitude and velocity ramp once for both channels in the full-period NEON mix. A constant finite velocity stays in a register unless another target needs the general path. Auxiliary gates and declick keep their original arithmetic.

The stereo loop saved time in isolation on [Key 61](../measurements/README.md#m-1100) and [XL](../measurements/README.md#m-1101). The [Key 61](../measurements/README.md#m-1102) and [XL](../measurements/README.md#m-1103) release runs preserved PCM in the tested scenarios. Their timing ranges overlap, so a whole-plugin gain is unproven.

## Control invalidation by group

The block snapshot maps a changed base parameter through the same group table as modulation. Each envelope, LFO and random LFO has a generation shared by the voice pool. A cutoff sweep therefore leaves unrelated control settings valid. A full snapshot, content replacement, preset boundary or change of transfer law invalidates all groups. Standalone voices can still use the base generation. Per-voice modulation history, tempo, tuning, rate and voice factors remain part of the relevant reuse checks. The envelope keeps its curve denominators while the curves match. Key-synced LFOs derive their rate from the current pitch.

Compare the same active voices and filter models at playback speed ([Key](../measurements/README.md#m-1115), [XL](../measurements/README.md#m-1116)) and under continuous load ([Key](../measurements/README.md#m-1117), [XL](../measurements/README.md#m-1118)). Continuous control work took less time on both. Paced Key times varied widely and the candidate median rose. Elapsed time alone cannot separate scheduling from computation. The release sweep ([Key](../measurements/README.md#m-1113), [XL](../measurements/README.md#m-1114)) produced identical PCM per device with overlapping p99 ranges.

## Sparse parameter reads and stereo sources

A changed parameter publishes its value, then its bit in the engine's fixed write mask, then the parameter generation. At the block boundary the audio thread claims nonempty words before reading their values. A later write leaves its bit for the next snapshot. Recheck the float bits against the previous base so a write followed by a return to the original value can still leave the snapshot unchanged. Content changes and preset boundaries retain their own invalidation paths. The full reference path reads every parameter.

Both note previews use identical source lanes. During normal ticks the compiled matrix source mask includes auxiliary inputs. Only LFO, random LFO and Stereo inputs require the separate right source buffer. Other inputs share the left buffer while the matrix still computes independent channel state. See the [thread and memory comparison](measurement.md#thread-time-memory-and-scheduling).
