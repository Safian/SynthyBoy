# Live modulation display review

Use these cases to distinguish editable parameters from live telemetry.

## Follow-up

[Matrix activity](fx-modulation.md#matrix-route-activity-and-filter-readouts), [Filter state](../ui-components/filter-display.md#state-fields-filterdisplaystate), [LFO preview](mpc-display.md#custom-lfo-preview) and [Macro cards](../ui-components/screens/macros.md) define the current displays.

## Findings

| Surface | Discriminating case | Expected behavior |
|---|---|---|
| [Play](../../shell-mpc/overlay/play_view.h) | Change selection or remove live readout. | Show deflection only for distinct base and live values on the same dial scale. Use PAN and LEVEL for Osc A–D, FILTER and LEVEL for Noise. |
| [Matrix SOURCE dot](../../shell-mpc/overlay/mod_ui.h) | Route FIXED at +50% to Osc A PAN with Macro 1 at zero as a non-inverted AUX. Also try a bipolar Macro at midpoint. | Both contributions are zero. Use the [evaluated route](../../core/engine/matrix/mod_matrix.cpp), including idle gating, bypass, delay, slew, depth modulation and both lanes. Opposing routes can each be active even if their sum cancels. External activity requires an accepted value. |
| [Voice cutoff lines](../../shell-mpc/overlay/filter_ui.h) | Play equal-size chords an octave apart with full key tracking on Filter 1 and Filter 2. | Lines track the [voice cutoffs](../../core/engine/voice/filter_setup.h) independently of the editable handle. |
| [Formant](../../shell-mpc/ui/filter_display.h) | Move one or both axes with a Fixed or Macro route on each filter. | Draw a live puck when both coordinates are available and either differs. Keep the base puck editable. |
| [Play LFO points](../../shell-mpc/overlay/play_view.h) | Sweep TIME, LEVEL or CURVE from an ordinary LFO (−1, 0, 1) and Random LFO (0, 0.5, 1). | Both reach 0, 0.5, 1. Only the ordinary LFO needs signed-to-unit conversion. The [standalone view](../../shell-mpc/overlay/lfo_ui.h) draws the authored line with a separate cursor. |
| [Macros](../../shell-mpc/overlay/macro_ui.h) | Route modulation or MPE to a macro while its knob stays fixed. | Native cards edit the base value. The [engine snapshot](../../core/engine/synth_engine.cpp) supplies the effective source. |
| [Modulation manual](../usermanual/en/modulation.md#what-a-modulated-knob-shows) | Check indicator scope. | Distinguish Play deflection from the per-source depth editor. |

### Macro assignments

The [macro target picker](../../shell-mpc/overlay/macro_ui.h) omits destinations that would close a dependency loop. The [add action](../../shell-mpc/overlay/ui_bind.h) checks again against the current slot and active routes, including auxiliary sources and modulation of slot amounts. It applies the [compiler's graph rule](../../core/engine/matrix/mod_matrix.cpp) to the proposed route last so filling a hole preserves the higher slots. A destination tap dismisses the command list. The cards count assigned targets in one pass, including bypassed and external assignments.

Repeated UI writes may need host feedback even when the engine value is unchanged. The [dirty bits](../../shell-mpc/synthyboy_mpc_native_state.inc) collect one report per parameter per poll. The [wake signal](../../shell-mpc/kit/display_thread.h) coalesces pending requests and skips wakes inside a display tick.

## Traced paths and coverage

| Surface | Engine-to-UI path and result |
| --- | --- |
| Readout infrastructure | [Target registration and snapshot](../../core/engine/synth_engine_readout.cpp) retain table order and publish plain values. [The target write](../../core/engine/synth_engine.cpp) uses the newest voice or global/idle modulation as appropriate. [Readout slicing](../../shell-mpc/overlay/pages.h) falls back when the complete range is unavailable. [Range deduplication](../../shell-mpc/kit/page_set.h) requires an exact contiguous range. The [host fixture](../../shell-mpc/overlay/tests/views_host.cpp) checks the ordering of the Play, OSC and Filter readouts. [Startup coverage](../../shell-mpc/tests/startup_once_host.cpp) checks the engine target limit and the full plan. |
| Oscillator and Play waveform | [OscDisplay](../../shell-mpc/overlay/osc_display.h) substitutes the delivered frame, warp and morph values. [OscPage](../../shell-mpc/overlay/osc_page.h) and Play share this implementation. Sample positions, Noise position and grains have dedicated telemetry. [The host waveform cases](../../shell-mpc/overlay/tests/views_host.cpp) exercise distinct live frame and base values. |
| Filter response and touch | [CurveSource](../../shell-mpc/overlay/curve_source.h) substitutes the subscribed cutoff and resonance. The Filter handle edits their base values and the response reflects the matrix-adjusted pair. The [engine response test](../../core/tests/test_filter_response_review.cpp) covers idle macro modulation of cutoff. |
| Envelope graphs and LFO time cursors | [Envelope](../../shell-mpc/overlay/env_ui.h), [standalone LFO](../../shell-mpc/overlay/lfo_ui.h) and [Play](../../shell-mpc/overlay/play_view.h) read dedicated stage or phase telemetry. Parameters define the authored curve and telemetry positions the cursor. The [host case](../../shell-mpc/overlay/tests/views_host.cpp) changes the live dot and cursor input separately. |
| Mixer, FX, Voice and Master displays | [Mixer](../../shell-mpc/overlay/mixer_ui.h) consumes all six stereo peak/hold/clip fields for each strip. [FX](../../shell-mpc/overlay/fx_ui.h) uses rack peaks. [Voice step](../../shell-mpc/overlay/voice_ui.h) and [Master](../../shell-mpc/overlay/master_ui.h) use their dedicated activity/level inputs. These paths do not substitute a base knob value for the activity display. |
| Modulator and target controls | These controls edit saved depth, base values, route assignments and switches. The control's edit value is expected to stay at its base position while the modulation signal changes. |
