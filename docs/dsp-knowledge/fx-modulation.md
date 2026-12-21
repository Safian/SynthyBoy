# FX modulation eligibility

The Compressor BAND choice selects an editor band. Its [choice bank](../../shell-mpc/native_fx_cells.h) uses a sentinel in both indices. The [host writer](../../shell-mpc/synthyboy_mpc_param_write.inc) and list identify grouped FX Filter styles by the cell kind, so BAND never indexes the parameter table.

## Facts (source and host tests)

- Twelve fixed compressor parameters accept modulation: LOW / MID / HIGH, each with lower and upper threshold and ratio. They alter dynamics without switching the band topology or algorithm. Source: `core/src/param_table.cpp`, `SB_COMP`; `core/engine/fx/fx_modules.cpp`, `CompressorModule::configure`.
- The compressor reads those values through the existing control-domain `fxValue` / `pct` path once per control period. Thresholds clamp to -120..+12 dB, lower ratios to -100..+100%, upper ratios to 0..100%. The parameters feed the same detector without a per-sample parameter interpolator or audio-thread allocation. This is control-rate envelope/LFO modulation, not an audio-rate smoothing guarantee. Source: `fx_modules.cpp`, `fx_compressor.h`.
- Three-band peak mode smooths the summed stereo power, holds its peak with a constant dB release and uses that power for the downward and upward knees. Detection precedes DC removal. See `three_band_peak_compressor_detects_before_dc_removal`.
- `FxChain::configureSlot` applies the selected slot's normalized delta before converting to the compressor's plain source values. Source: `core/engine/fx/fx_chain.cpp`.
- [DestinationLists](../../core/src/modulation.cpp) assigns one-based choices in parameter-table order to entries marked `kParamModulatable`. Zero means NONE. `fx_compressor_band_thresholds_and_ratios_are_modulation_destinations` checks all twelve mappings in both directions.
- Tests compare all twelve modulated DSP values with their equivalent static settings, verify finite clamped extremes and zero deltas, render an actual Env 2 route, check zero-depth/OFF sample identity, isolate two pool slots and round-trip old/new destination values through state serialization. Test: `core/tests/test_fxopt_compressor_modulation.cpp`.

## Pool slot lifecycle

Pool destinations identify the slot and parameter index, rather than an effect type. Removing a pool effect resets every matrix row targeting that slot; allocation and duplication also clear stale routes before assigning the new type. Bypass and rack moves preserve routes. The FX editor reads the matrix fields when editing slots, not on every display tick. The rack functions return ordinary parameter writes and do not allocate on the audio thread.

## Editor targets

The FX graph converts physical values with the effect parameter descriptor for both fixed modules and pool slots. The selected rack item supplies the write address. Graph edits follow the live conditions in `fx_layout.h`. Sync leaves free delay times intact, Formant leaves cutoff and resonance intact, and cut nodes follow the response curve and edit only frequency. Native cell edits can focus a Q-Link row on the current panel. A row assigned to another panel never redirects the gesture.

## Decisions

- Keep structural choices excluded as fixed FX destinations: power, effect model/type, room/IR selection, rack/order, sync/division, band count, quality and latency switches. Chorus voices and Hyper unison remain excluded because they change discrete voice/lane counts.
- Reverb ER SIZE remains excluded. Its current early-reflection tap scaling reads a changed delay directly; no dedicated moving-tap interpolation has been established here. A separate audible-transition study would be needed before making that a supported continuous modulation destination. Source: `core/engine/fx/fx_reverb.h`, `prepareCore` / `coreSample`.
- Offline host correctness checks provide no device timing evidence. See [fx-budget.md](fx-budget.md).

## Bode Hilbert FIR and Equalizer Nyquist precision

- **Bode Hilbert transformer** (`core/fx-extra-b/bode.h`): a 129-tap odd anti-symmetric FIR (`kHilbertTaps = 129`, fixed `kHilbertLatency = 64` samples, checked by `test_fx_*.cpp` and `synthyboy_test_alias_dist_latency`). The Kaiser window (`beta = 4.5`, [m-060](../measurements/README.md#m-060)) instead of Blackman ([m-059](../measurements/README.md#m-059)) narrows the transition band below 800 Hz at no runtime cost and no latency change: opposite-sideband rejection of -45 dBc is reached from 600 Hz instead of 800 Hz, with more than 50 dBc image suppression above 600 Hz (`bode_hilbert_low_frequency_response`). Below about 500 Hz the finite impulse length still rolls off and leaks sideband.
- **Equalizer** (`core/engine/fx/fx_eq.h`): `designSvf` caches `R = 1 / Q` and `invDen` per control period. `law = 0` (SVF) is linear and clean up to `0.499 * sr` ([m-061](../measurements/README.md#m-061)). `law = 1` (RBJ DF2T biquad with float32 state) is clean up to `0.46 * sr` and has no harmonic aliasing up to `0.499 * sr`, but near `0.499 * sr` the float32 state rounding noise concentrates around `fc` ([m-062](../measurements/README.md#m-062)). Both laws stay finite under alternating block jumps and sweeps across Nyquist (`fx_t012_eq_nyquist_behavior`).
- Rules: the native Bode keeps 129 taps and the 64-sample latency (a longer FIR or IIR all-pass networks would break the latency or cost CPU per sample on the Key 61). The RBJ section evaluates the output and both feedback expressions in double precision before rounding the states and output to float32. Steady and interpolated coefficients use the same recurrence. This limits cancellation near Nyquist on targets without fused multiply-add instructions.

## Imported Hall startup

The imported Hall keeps its fitted starting size and glides toward the preset size while the stage is active. The smaller trial setting moved the dominant early peak of the fresh impulse response ahead of the settled peak in both channels. The retained setting produces a later peak, consistent with the direction of the recorded reference response. The dominant peak returns to its settled position on a later impulse after the glide has settled. See [m-676](../measurements/README.md#m-676) and `fx_imported_hall_delays_glide_from_the_default_size_while_the_stage_is_active`.

## Matrix route activity and filter readouts

The Matrix activity mask comes from each route's evaluated contribution, after effective depth, shaping, polarity, slew, AUX and delay. The newest voice supplies voice-route activity in either stereo lane. Global routes use the global evaluator. With no voice, the idle readout evaluates the voice routes reachable from idle controls and keeps note-relative routes gated. Audio-rate filter cutoff routes report the final sample of the rendered slice. The external bridge publishes per-route contributions after a successful dispatch or when its last accepted destination value is still current.

The filter voice lines use the configured cutoff of each newest voice, including the cutoff endpoint of an audio-rate modulation slice. See the [FilterDisplay state fields](../ui-components/filter-display.md#state-fields-filterdisplaystate) for the plotted lane and the Formant marker contract.

## Mixer solo routing and modulated sends

The shared routing closure evaluates each voice's positive bus-send values after the modulation matrix, using its current control slice. The engine ORs the resulting channel-path masks across the rendered voices, and the bus return gates use that union; a bus is not implicitly muted simply because its authored send is zero. Each voice supplies its routed filter inputs, including the modulated Filter blend endpoints and key zones. A muted solo keeps the selection isolated without opening a path for another source. A serial connection passes the first filter into the second only when the first is downstream of a solo or the second feeds a solo. Both filters retain their independent sends. If both buses select Other bus, Bus 1 feeds Bus 2 and Bus 2 returns to Main. Explicit mute still overrides the bus return. See `mixer_additive_solo_keeps_unrelated_filter_branches_closed`.

Idle slices retain the last evaluated closure for release tails while the base epoch and masks match, otherwise they use the base routing. The audio thread publishes the effective closure with its mask pair in a single lock-free 32-bit snapshot, and mixer presentation uses it only when the masks match current controls. No-solo rendering is unchanged. See `mixer_solo_uses_modulated_send_closure`.

Stereo taps are the sole source-meter path and sum voices before peak detection. Meter requests do not change voice state; the classic carrier's optional ungated tap is used exclusively for measurement. Engine mask writes always replace the mute and solo pair together; the host and DSP do not maintain a second per-bit mutation API. Source and filter taps precede their own Mute, bus taps follow the rack, level and Mute, and MAIN follows the engine safety stage, Mute and preset fade. The host shell applies its gain and limiter after this measurement. See `mixer_stereo_taps_follow_strip_mute_boundaries` and `renderAudioBlock` in `shell-mpc/synthyboy_mpc_entry.inc`. The allocation hook exercises mixer edits and taps at each tier in `process_does_not_allocate`.
