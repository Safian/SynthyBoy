# Filters 1 and 2

Use a filter to soften a bright sound, emphasise a frequency or add vowel-like movement.

**Open Filter.** Tap again to cycle through Filter 1, Filter 2, Note and Velo. The tab remembers your last page. Check the [signal path](../signal-flow.md) if a filter seems to have no effect.

![The Filter page](../../screens/filter.jpg)

## Header

[Filter controls](../controls/filter.md) · [Note curve](../controls/note.md) · [Velocity curve](../controls/velo.md)

- **Power** enables filtering. Both [start off](../controls/filter-off.md). A bypassed filter still passes sound.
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

Each Q-Link group holds up to four controls. Inapplicable controls hide. Switching a filter off dims its controls. **ROUTING** is dimmed while it changes nothing, for example with one filter on and no source sent to the other.

| Block | Control | Range and default |
| :--- | :--- | :--- |
| MAIN | CUTOFF | 8 Hz–22 kHz, default 425 Hz |
| | RESO | 0 .. 100, default 10 |
| | MIX | 0 .. 100 percent, default 100 |
| | DRIVE | 0 .. 100 percent, default 0. Shown for the styles that use it |
| SHAPE | BLEND | 0 .. 100 percent. Formant has no BLEND control |
| | VAR | 0 .. 100, default 0. Shown for the styles that have a variation. The [Comb model](../controls/filter-comb.md) shows COMB here (0 .. 84 semitones, default 42) |
| TRACK | KEYTRACK | -100 .. +100 percent |
| | ENV 1 | Applies Env 1 to the filter path (default on). Dimmed on the first filter in series: its sound leaves through the second |
| OUT | DEST, BUS 1, BUS 2, LEVEL, PAN | Readouts for the selected filter. |

**Try [Formant](../controls/filter-formant.md).** Hold a rich, sustained note and drag the XY point between vowel letters. You should hear the tone change as if a singer were shaping a vowel. A second marker tracks modulation. The graph on the right shows the response of the four formants.

- **FORMANT** — X and Y (0–100), TRANSPOSE (−12 to +12 semitones) and SPREAD (−100 to +100).
- **MAIN** — F RESO (30–100, default 85) and MIX. The standard cutoff, drive and tracking controls disappear.

**DEST** shows Effects only, Direct Out or None. Use the [Mixer](mixer.md) to change the destination, sends, LEVEL (-120 .. +12 dB), and F-PAN (L 50 .. C .. R 50). F-PAN offsets the cutoff between the stereo channels.

## PZ curve editor

[PZ SVF](../controls/filter-pz-svf.md) is a filter you draw. It has four graphs, A to D, in the corners of the XY pad beside its response. Drag the point to move the sound between them. X and Y are modulation targets.

Tap the expand button in the upper-right of the graph to open the [editor](../controls/filter-pz-editor.md). The tabs A to D choose the graph. Each graph has up to eight points: left and right is the frequency around the cutoff, up and down the resonance. Tap an empty place to add a point and drag to move it. Tap the chosen point again for the next kind: HIGH PASS, LOW PASS, ALL PASS, BAND CUT, NOTCH, SOFT NOTCH or ZEROS. The ring of a ZEROS point is a dip you place freely. The grey point at the left edge sets the gain of the graph.

**DELETE POINT** removes the chosen point. **RESET** clears all four graphs of the draft. **APPLY** saves the draft to the selected filter and is lit while there is something to apply. **BACK** discards the draft.

## Note and Velo curves

The Note tab opens NOTE CURVE for key position. The Velo tab opens VELOCITY CURVE for strike velocity.

Use **Note** to change how pitch drives a target or **Velo** to shape its response to playing strength. Turn the data wheel on a number field, or tap it and drag the ring of the number menu. **POINT** selects a point of the curve and shows its number and how many there are. The arrows on its two sides step to the previous and the next point. **X** sets the note or velocity position within its neighbouring points. The end positions stay fixed. **Y** sets the output percentage and **CURVE** bends the segment after the selected point. **GRID X** and **GRID Y** set the number of grid divisions. **TARGETS** opens the routes fed by this curve.

[Envelopes](envelopes.md) · [Modulation](modulation.md) · [FX Filter](../effects/fx-filter.md) · [Touch and Q-Links](controls.md) · [User manual](../README.md)
