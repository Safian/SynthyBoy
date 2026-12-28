# FX modulation eligibility

The Compressor BAND choice selects an editor band. Its [choice bank](../../shell-mpc/native_fx_cells.h) uses a sentinel in both indices. The [host writer](../../shell-mpc/synthyboy_mpc_param_write.inc) and list identify grouped FX Filter styles by the cell kind, so BAND never indexes the parameter table.

## Facts (source and host tests)

- Every value of the compressor accepts modulation except the On, Multiband and Align Dry switches: the knobs of all bands and, per band, gain, threshold, deadband, ratio and upward. Source: `core/src/fx_schema.cpp`; `core/engine/fx/fx_modules.cpp`, `CompressorModule::configure`.
- The compressor reads those values through the existing control-domain `fxValue` / `pct` path once per control period. Their laws are in `core/include/synthyboy/compressor_law.h`. The parameters feed the same detector without a per-sample parameter interpolator or audio-thread allocation. This is control-rate envelope/LFO modulation, not an audio-rate smoothing guarantee. Source: `fx_modules.cpp`, `fx_compressor.h`.
- Three-band peak mode smooths the summed stereo power, holds its peak with a constant dB release and uses that power for the downward and upward knees. Detection precedes DC removal. See `three_band_peak_compressor_detects_before_dc_removal`.
- `FxChain::configureSlot` applies the selected slot's normalized delta before converting to the compressor's plain source values. Source: `core/engine/fx/fx_chain.cpp`.
- [DestinationLists](../../core/src/modulation.cpp) assigns one-based choices in parameter-table order to entries marked `kParamModulatable`. Zero means NONE. `fx_compressor_band_values_are_modulation_destinations` checks the mappings of all band values in both directions.
- There are fifteen band values: gain, threshold, deadband, ratio and upward of three bands. The test compares modulated values with their equivalent static settings, verifies finite clamped extremes and zero deltas, renders an actual Env 2 route, checks zero-depth/OFF sample identity, isolates two pool slots. Test: `core/tests/test_fxopt_compressor_modulation.cpp`.

## Envelopes as a source

`Voice::tick` squares the SUSTAIN knob once, in the settings of the envelope. The matrix and the amplitude both take the envelope value as it is: the middle of the knob is a quarter of the depth on a route and a quarter of the amplitude. Test: `modulation_envelope_output_is_linear_with_squared_sustain`.

START and END are plain levels (not squared): a new note rises from START, the release runs to END, and envelopes 2 to 6 stay there until the voice ends. Envelope 1 ends the voice when its release is over, whatever END is. A note that takes over the running level (legato) does not use START ([m-1280](../measurements/README.md#m-1280)).

## Pool slot lifecycle

Pool destinations identify the slot and parameter index, rather than an effect type. Removing a pool effect resets every matrix row targeting that slot; allocation and duplication also clear stale routes before assigning the new type. Bypass and rack moves preserve routes. The FX editor reads the matrix fields when editing slots, not on every display tick. The rack functions return ordinary parameter writes and do not allocate on the audio thread.

## Editor targets

The FX graph converts physical values with the schema of the effect type. The selected rack item supplies the write address. Graph edits follow the live conditions in `fx_layout.h`. Sync leaves free delay times intact, Formant leaves cutoff and resonance intact, and cut nodes follow the response curve and edit only frequency. Native cell edits can focus a Q-Link row on the current panel. A row assigned to another panel never redirects the gesture.

The graphs take their curves from `core/include/synthyboy/fx_picture.h`, which calls the static laws of the effect classes. A new law of an effect goes there as a shared function, never as a formula in the display.

## Decisions

- Keep structural choices excluded as fixed FX destinations: power, effect model/type, IR selection, rack/order, sync/division, the Multiband switch, quality and latency switches. Hyper unison and the distortion stages remain excluded because they change discrete counts.
- Device cost: [fx-budget.md](fx-budget.md).

## Equalizer Nyquist precision

- The biquad section (`core/engine/fx/fx_eq.h`) is designed, interpolated and run in double precision; only its input and output are float32.
- An edit keeps the state of the section and interpolates its coefficients linearly over the control period. The stability region of `(a1, a2)` is a triangle, so every blend of two stable sections is stable at a standstill. MID 2 Off is a 0 dB peak at the same frequency and resonance: the poles stay and the tail rings out, where skipping the band at once stepped the signal.
- The kept state is only valid for a similar section. When the mode changes or the frequency moves by more than a third of an octave in one control period, a fresh section fades in over that period while the old one fades out. The standalone EQ uses the same rule.

## Hall startup

The Hall starts at its default size and glides toward the preset size while the stage is active. The dominant peak returns to its settled position on a later impulse after the glide has settled. See [m-676](../measurements/README.md#m-676) and `fx_imported_hall_delays_glide_from_the_default_size_while_the_stage_is_active`.

## Matrix route activity and filter readouts

The Matrix activity mask comes from each route's evaluated contribution, after effective depth, shaping, polarity, slew, AUX and delay. The newest voice supplies voice-route activity in either stereo lane. Global routes use the global evaluator. With no voice, the idle readout evaluates the voice routes reachable from idle controls and keeps note-relative routes gated. Audio-rate filter cutoff routes report the final sample of the rendered slice. The external bridge publishes per-route contributions after a successful dispatch or when its last accepted destination value is still current.

The filter voice lines use the configured cutoff of each newest voice, including the cutoff endpoint of an audio-rate modulation slice. See the [FilterDisplay state fields](../ui-components/filter-display.md#state-fields-filterdisplaystate) for the plotted lane and the Formant marker contract.

## Mixer solo routing and modulated sends

The shared routing closure evaluates each voice's positive bus-send values after the modulation matrix, using its current control slice. The engine ORs the resulting channel-path masks across the rendered voices, and the bus return gates use that union; a bus is not implicitly muted simply because its authored send is zero. Each voice supplies its routed filter inputs, including the modulated Filter blend endpoints and key zones. A muted solo keeps the selection isolated without opening a path for another source. A serial connection passes the first filter into the second only when the first is downstream of a solo or the second feeds a solo. Both filters retain their independent sends. If both buses select Other bus, Bus 1 feeds Bus 2 and Bus 2 returns to Main. Explicit mute still overrides the bus return. See `mixer_additive_solo_keeps_unrelated_filter_branches_closed`.

Idle slices retain the last evaluated closure for release tails while the base epoch and masks match, otherwise they use the base routing. The audio thread publishes the effective closure with its mask pair in a single lock-free 32-bit snapshot, and mixer presentation uses it only when the masks match current controls. No-solo rendering is unchanged. See `mixer_solo_uses_modulated_send_closure`.

Stereo taps are the sole source-meter path and sum voices before peak detection. Meter requests do not change voice state; the classic carrier's optional ungated tap is used exclusively for measurement. Engine mask writes always replace the mute and solo pair together; the host and DSP do not maintain a second per-bit mutation API. Source and filter taps precede their own Mute, bus taps follow the rack, level and Mute, and MAIN follows the engine safety stage, Mute and preset fade. The host shell applies its gain and limiter after this measurement. See `mixer_stereo_taps_follow_strip_mute_boundaries` and `renderAudioBlock` in `shell-mpc/synthyboy_mpc_entry.inc`. The allocation hook exercises mixer edits and taps at each tier in `process_does_not_allocate`.

## Chorus and Phaser

- The input filter of the Chorus is a low pass or, with `chorus.filter_mode`, a high pass with the same poles.
- The sweep of the Phaser starts with the first sound and rests on silence, as the one of the Chorus. Synced to the song it always runs.
- The gain of a Phaser stage at the centre F is `1.2155 (F / 600)^-0.01727 / (1 + 0.03852 (F / 8000)^2)` times `pi F / rate`, at most pi / 4. The sweep multiplies it after that limit ([m-1287](../measurements/README.md#m-1287)).
