# Live modulation display review

This review records the baseline behavior and the deterministic examples that exposed the discrepancies.

## Follow-up

- [MOD Matrix](fx-modulation.md) reports evaluated contributions and accepted external activity.
- [Filter display](../ui-components/filter-display.md) uses the engine's per-voice cutoff and the effective Formant coordinates.
- The [Play LFO preview](mpc-display.md#custom-lfo-preview) uses the matching live source scale.
- The [Macros screen](../ui-components/screens/macros.md) now uses two rows of native cards in place of its movement graph.

## Findings

### P2 · Play PAN and LEVEL deflection

[PlayView](../../shell-mpc/overlay/play_view.h) previously subscribed the Play graph to the oscillator display range and assigned both overlay live values from their editable base values. The overlay drawing suppresses a marker when base and live are equal. A valid route could therefore move the sound without producing the intended marker or arc. Play now subscribes to PAN and LEVEL for Osc A–D and Noise and converts both the base and effective values onto the same dial scale. The native knob remains the editable base value. Missing readout, selection changes, distinct base and effective positions, and neutral deflection are the important regression cases.

### P2 · Matrix SOURCE dot reports source magnitude instead of route activity

[ModUi::publishNativeLive](../../shell-mpc/overlay/mod_ui.h#L645) checks source and destination presence, row visibility, bypass and `abs(source * base amount) > 0.005`. [The manual](../usermanual/en/mod-matrix.md#L19) describes the dot as an indication of an enabled route applying modulation. [The evaluator](../../core/engine/matrix/mod_matrix.cpp#L559) also applies a delay gate, source slew and curves, the transfer law, auxiliary gain, stereo, and effective route depth, which can itself be modulated. The UI calculation bypasses all of these. For an external route, polling has its own [conditioned and gated value](../../shell-mpc/synthyboy_mpc.cpp#L1473), while the dot checks only whether the slot is armed.

A deterministic false positive is FIXED at +50% routed to Osc A PAN with Macro 1 at 0 as the non-inverted AUX and a note held. The dot computes `abs(1 * 0.5) = 0.5`. The evaluator multiplies by an AUX factor of zero. With Macro 1 as the primary source at 50%, BI enabled, and no other transformations, neutral also computes as a lit dot. Conversely, an idle FIXED route can be dark while the idle evaluator applies it. [The source readout](../../core/engine/synth_engine.cpp#L4523) leaves idle FIXED at zero and represents an unavailable ordinary LFO as -1 after remapping. The latter can light idle rows regardless of whether that source contributes.

The visual contract needs a defined route activity signal from the evaluation path. Per-route activity and the sum of all routes at the destination are different quantities. Cover bypass, center, AUX, delay, depth modulation, slew, stereo lanes, idle routes and external gating in route-to-LED tests.

### P2 · Filter voice cutoff lines ignore the notes being played

[FilterUi::updateDisplayData](../../shell-mpc/overlay/filter_ui.h#L1781) gets the live active voice count, then derives each displayed voice cutoff from base cutoff, base KEYTRACK and `v * 4 - 12`, where `v` is the index in the display array. [FilterDisplay::drawLive](../../shell-mpc/ui/filter_display.h#L228) paints those estimates as the voice cutoff lines. At 1 kHz cutoff and 100% key tracking, a single note always gives the same 500 Hz line regardless of its pitch. Equal-count chords likewise give the same set of lines. The voice's [actual filter setup](../../core/engine/voice/filter_setup.h#L148) derives its cutoff using note pitch, modulated cutoff and the remaining voice/filter factors. Keep the existing editable handle and newest-voice parameter readout, and supply actual per-voice filter telemetry for these separate lines or omit the estimated lines until that telemetry exists. A regression should compare equal-count notes or chords an octave apart on Filter 1 and Filter 2.

### P3 · Filter Formant live puck has no production input

[FilterDisplay](../../shell-mpc/ui/filter_display.h#L72) initializes the live coordinates to -1 and [draws the ghost puck](../../shell-mpc/ui/filter_display.h#L220) only when both values are present. The sole assignment in the tree is a [renderer test](../../shell-mpc/overlay/tests/views_host.cpp). [The page factory](../../shell-mpc/overlay/pages.h#L46) subscribes only cutoff and resonance. [FilterUi](../../shell-mpc/overlay/filter_ui.h#L1772) supplies base X/Y for the editable puck while [the actual filter](../../core/engine/voice/filter_setup.h#L190) uses modulated Formant X/Y. A Fixed or Macro route to Formant X can move the sound while the authored puck stays put and the intended live puck never appears. Exercise the production page with both filters, one or both axes moving, base and live positions displayed independently, and missing telemetry.

### P3 · The read-only LFO preview misdecodes Random LFO point sources

The [point-source loaders in Play](../../shell-mpc/overlay/play_view.h) and [the legacy LFO view](../../shell-mpc/overlay/views.h#L216) apply `0.5 + 0.5 * value` to both ordinary and Random LFO IDs. [The producer](../../core/engine/synth_engine.cpp#L4523) converts only ordinary LFOs to signed values. [The voice](../../core/engine/voice/voice.cpp#L1452) supplies Random LFOs 1–4 in the point evaluator's 0–1 domain already. Random LFO values of 0, 0.5 and 1 therefore reach the read-only shape preview as 0.5, 0.75 and 1. This changes plotted TIME, LEVEL or CURVE motion without changing what the voice evaluates. Keep the source encoding in one shared contract and test endpoint and midpoint inputs for both LFO types. [The standalone Random LFO trace](../../shell-mpc/overlay/lfo_ui.h#L1406) has the correct conversion to signed plotting coordinates. The [standalone custom-shape line](../../shell-mpc/overlay/lfo_ui.h#L1349) is computed without a live point-source array and has a separately updated newest-voice cursor. Its authored line is outside the read-only conversion defect.

### P3 · Macros movement graph omits effective macro movement

[MacrosUi history](../../shell-mpc/overlay/macro_ui.h#L669) samples `inst.param(macro.*)`. [Global modulation](../../core/engine/synth_engine.cpp) and the [MPE macro override](../../core/engine/synth_engine.cpp#L3493) can change the effective macro without changing that base parameter. The effective source is in [the engine snapshot](../../core/engine/synth_engine.cpp#L4527). A changing route to Macro 1 leaves the graph flat if its knob is untouched, even when Macro 1 is moving another assigned target. [The component contract](../ui-components/screens/macros.md#L7) calls this a live macro movement graph. If the intended graph is a gesture history, specify base-control history in its description. If it is the live macro output history, sample the effective source with a base fallback for a missing snapshot and keep the native knobs editable. Verify ordinary changes, routed changes, MPE overrides and snapshot loss.

### P3 · The modulation manual implies wider knob-marker coverage

The manual previously described a live value marker and selected-source arc in generic terms. The [updated manual](../usermanual/en/modulation.md#what-a-modulated-knob-shows) identifies the Play PAN/LEVEL indicators and the per-source depth editor.

## Traced paths and coverage

| Surface | Engine-to-UI path and result |
| --- | --- |
| Readout infrastructure | [Target registration and snapshot](../../core/engine/synth_engine_readout.cpp) retain table order and publish plain values. [The target write](../../core/engine/synth_engine.cpp#L4632) uses the newest voice or global/idle modulation as appropriate. [Readout slicing](../../shell-mpc/overlay/pages.h#L148) falls back when the complete range is unavailable. [Range deduplication](../../shell-mpc/kit/page_set.h#L85) requires an exact contiguous range. The [host fixture](../../shell-mpc/overlay/tests/views_host.cpp) checks the ordering of the Play, OSC and Filter readouts. [Startup coverage](../../shell-mpc/tests/startup_once_host.cpp) checks the engine target limit and the full plan. |
| Oscillator and Play waveform | [OscDisplay](../../shell-mpc/overlay/osc_display.h#L117) substitutes the delivered frame, warp and morph values. [OscPage](../../shell-mpc/overlay/osc_page.h#L95) and Play share this implementation. Sample positions, Noise position and grains have dedicated telemetry. [The host waveform cases](../../shell-mpc/overlay/tests/views_host.cpp#L480) exercise distinct live frame and base values. |
| Filter response and touch | [CurveSource](../../shell-mpc/overlay/curve_source.h#L65) substitutes the subscribed cutoff and resonance. The Filter handle edits their base values and the response reflects the matrix-adjusted pair. The [engine response test](../../core/tests/test_filter_response_review.cpp#L173) covers idle macro modulation of cutoff. The dedicated Formant and per-voice visual problems are above. |
| Envelope graphs and LFO time cursors | [Envelope](../../shell-mpc/overlay/env_ui.h#L878), [standalone LFO](../../shell-mpc/overlay/lfo_ui.h#L1381) and [Play](../../shell-mpc/overlay/play_view.h) read dedicated stage or phase telemetry. Parameters define the authored curve and telemetry positions the cursor. The [host case](../../shell-mpc/overlay/tests/views_host.cpp) changes the live dot and cursor input separately. |
| Mixer, FX, Voice and Master displays | [Mixer](../../shell-mpc/overlay/mixer_ui.h#L171) consumes all six stereo peak/hold/clip fields for each strip. [FX](../../shell-mpc/overlay/fx_ui.h#L1373) uses rack peaks. [Voice step](../../shell-mpc/overlay/voice_ui.h) and [Master](../../shell-mpc/overlay/master_ui.h) use their dedicated activity/level inputs. These paths do not substitute a base knob value for the activity display. |
| Modulator and target controls | These controls edit saved depth, base values, route assignments and switches. The control's edit value is expected to stay at its base position while the modulation signal changes. |

The baseline findings come from a static producer-to-renderer trace and recomputation of the deterministic examples. The linked follow-up documentation describes the current behavior.
