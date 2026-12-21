# Filters 1 and 2

Use a filter to soften a bright sound, emphasise a frequency or add vowel-like movement.

**Open Filter.** Tap again to cycle through Filter 1, Filter 2, Note and Velo. The tab remembers your last page. Check the [signal path](../signal-flow.md) if a filter seems to have no effect.

![The Filter page](../../screens/filter.jpg)

## Header

[Filter controls](../controls/filter.md) · [Note curve](../controls/note.md) · [Velocity curve](../controls/velo.md)

- **Power** enables filtering. F1 starts on and [F2 starts off](../controls/filter-off.md). A bypassed filter still passes sound.
- **Style** opens a list grouped by model. Choose a model, then a style if offered. The small caption shows the model.
- **CLEAN** selects the clean variant where available. Comb and Formant hide this switch.
- **CHAIN** selects how the two filters connect. Set the input on the source strip in [Mix](mixer.md).

Enable both filters before comparing these paths.

| CHAIN | To hear both filters on A |
| --- | --- |
| Parallel | Send A to **Filter 1+2** or use **Filter blend** near its midpoint. Both outputs can reach the main rack independently. |
| F1 to F2 | Send A to **Filter 1**. F1 feeds F2, which controls the final destination. |
| F2 to F1 | Send A to **Filter 2**. F2 feeds F1, which controls the final destination. |

**Tip** — In series, the first filter's B1 and B2 sends still work. Send from the second filter if you want both stages in the bus effect.

## Try a cutoff sweep

1. Start with a bright saw wave on A. In **Mix**, route A to Filter 1 and F1 to **Effects only**.
2. Set CHAIN to **Parallel**, turn F1 on and choose a low-pass style. Set MIX to 100% and RESO to 20%.
3. Hold a low note and lower CUTOFF from 8 kHz to 400 Hz. Raise RESO to 40% and repeat the sweep at a comfortable listening level.

**Listen** — The upper harmonics fade as the cutoff falls. With more resonance, a narrower band stands out and follows the sweep. If you hear no change, check A's destination and F1 power before increasing resonance.

## Display

The response graph shows frequency from 20 Hz to 20 kHz and gain from +30 to −48 dB. It is drawn with the cutoff and resonance of the voice that sounded last and moves with the modulation. The thin vertical lines show the current cutoff of the newest sounding voices. Drag the handle on the curve to change cutoff and resonance together. The bubble shows the values. [F1+F2](../controls/filter-dual.md) adds both responses and the combined curve to the graph. Only an enabled filter has an editable handle. The Formant model shows an XY pad and hides F1+F2.

## Blocks

Each Q-Link group holds up to four controls. Inapplicable controls hide. Switching a filter off dims its controls.

| Block | Control | Range and default |
| :--- | :--- | :--- |
| MAIN | CUTOFF | 20 Hz–20 kHz for most models, down to 8 Hz for MG Low 12. Default 12 kHz |
| | RESO | 0 .. 100, default 20 |
| | DRIVE | 0 .. 20 dB. Inactive for Comb and Digital Style F (shelf). Hidden for Formant |
| | MIX | 0 .. 100 percent, default 100 |
| TRACK | KEYTRACK | -100 .. +100 percent |
| | ENV 1 | Applies Env 1 to the filter path (default on) |
| | VAR | 0 .. 100, default 50. Available only when the chosen model and style use a variation parameter. N/A has no Q-Link target. Hidden for Formant |
| | BLEND | 0 .. 100 percent. With the [Comb model](../controls/filter-comb.md) this slot shows COMB instead (0 .. 84 semitones, default 42) |
| OUT | BLEND | 0 .. 100 percent. Shown here only for Comb. Formant has no BLEND control. |
| | DEST, BUS 1, BUS 2, LEVEL, PAN | Readouts for the selected filter. |

**Try [Formant](../controls/filter-formant.md).** Hold a rich, sustained note and drag the XY point between vowel letters. You should hear the tone change as if a singer were shaping a vowel. A second marker tracks modulation. The graph on the right shows the response of the four formants.

- **FORMANT** — X and Y (0–100), TRANSPOSE (−12 to +12 semitones) and SPREAD (−100 to +100).
- **MAIN** — F RESO (30–100, default 85) and MIX. The standard cutoff, drive and tracking controls disappear.

**DEST** shows Effects only, Direct Out or None. Use the [Mixer](mixer.md) to change the destination, sends, LEVEL (-60 .. +12 dB), and F-PAN (-100 .. +100 percent). F-PAN offsets the cutoff between the stereo channels.

## PZ curve editor

Choose [PZ SVF](../controls/filter-pz-svf.md) on an enabled filter and tap the expand button in the upper-right of its graph. In the [curve editor](../controls/filter-pz-editor.md), tap to add or select a point, then drag to move it. **DELETE POINT** removes the selected point when enabled. **RESET** replaces the draft with a flat curve. **APPLY** saves the draft to the selected filter. **BACK** discards the draft.

## Note and Velo curves

The Note tab opens NOTE CURVE for key position. The Velo tab opens VELOCITY CURVE for strike velocity.

Use **Note** to change how pitch drives a target or **Velo** to shape its response to playing strength. Tap a number field to open its choice list. **POINT** lists the points in the current curve. **X** sets the note or velocity position within its neighbouring points. The end positions stay fixed. **Y** sets the output percentage and **CURVE** bends the segment after the selected point. **GRID X** and **GRID Y** set the number of grid divisions. Use the list’s arrows to page through values. **TARGETS** opens the routes fed by this curve.

[Envelopes](envelopes.md) · [Modulation](modulation.md) · [FX Filter](../effects/fx-filter.md) · [Touch and Q-Links](controls.md) · [User manual](../README.md)
