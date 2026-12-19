# Filters 1 and 2

The Filter tab shapes the sound with two filters and edits the selected filter. Its sub-pages are Filter 1, Filter 2 and the note and velocity curve editors; the tab opens on the sub-page you used last. For gestures and Q-Links, see [Controls](controls.md).

![The Filter page](../../screens/filter.jpg)

## Header

**Control reference** · [Filter 1, 2](../controls/filter.md) · [Formant](../controls/filter-formant.md) · [Comb](../controls/filter-comb.md) · [PZ SVF](../controls/filter-pz-svf.md) · [PZ curve editor](../controls/filter-pz-editor.md) · [F1+F2 view](../controls/filter-dual.md) · [Filter 2 off](../controls/filter-off.md) · [Note curve](../controls/note.md) · [Velocity curve](../controls/velo.md)

- **Power** (Filter N On): Filter 1 is on by default, Filter 2 is off.
- **Style** (one dropdown): the field shows the selected style, and a small caption in its upper left shows the model. The list has two levels: the 27 models are the groups (Analog, Dirty, Ladder, Digital, Diode, Formant, Comb, Phaser, Multi SVF, Slope, EQ 6 dB, Ring Mod, Sample Hold, Smear, French LP, Add Bass, Scream, New Wsp, DJ Mixer, Diffusor, EMS Ladder, PZ SVF, Normal, Multi Morph, Flanges, Misc, New) and a model opens its own styles. A model with one style is a final row of the first level. The chosen row sets the model and the style together.
- **CLEAN** (LED switch): hidden for Comb and Formant.
- **CHAIN.** Chooses Parallel, F1 to F2, or F2 to F1 for the pair.

## Display

The filter's response curve on a log frequency axis from 20 Hz to 20 kHz; the plot runs from +30 dB down to -48 dB, with gridlines at +24, 0, -24 and -48. It is drawn with the cutoff and resonance of the voice that sounded last and moves with the modulation. The thin vertical lines show the current cutoff of the newest sounding voices. Drag the handle on the curve to change cutoff and resonance together. The bubble shows the values. **F1+F2** adds both responses and the combined curve to the graph. Only an enabled filter has an editable handle. The Formant model shows an XY pad and hides F1+F2.

## Blocks

Each block is one group of four controls. A control that does not apply to the current model is hidden, not dimmed.

| Block | Control | Range and default |
| :--- | :--- | :--- |
| MAIN | CUTOFF | 20 .. 20000 Hz, default 12 kHz |
| | RESO | 0 .. 100, default 20 |
| | DRIVE | 0 .. 20 dB |
| | MIX | 0 .. 100 percent, default 100 |
| TRACK | KEYTRACK | -100 .. +100 percent |
| | ENV 1 | LED switch: Env 1 shapes the filter (default on) |
| | VAR | 0 .. 100, default 50. Not shown with Formant |
| | BLEND | 0 .. 100 percent. With the Comb model this slot shows COMB instead (0 .. 84 semitones, default 42) |
| OUT | BLEND | 0 .. 100 percent. Shown here only with the Comb model; with every other model BLEND is the last control of TRACK |
| | DEST, BUS 1, BUS 2, LEVEL, PAN | Output routing and levels. Edit them on the Mixer. |

With the **Formant** model the display is shared: the XY pad on the left (the editable point shows the X and Y settings; a second marker appears when modulation moves either axis) and the response of the four formant filters on the right (it follows the dials and takes no touch). The bottom band shows only the six controls this model reads, in two blocks: FORMANT with X and Y (0 .. 100), TRANSPOSE (-12 .. +12 semitones) and SPREAD (-100 .. +100), and MAIN with RESONANCE (30 .. 100, default 85) and MIX. CUTOFF, RESO, DRIVE, KEYTRACK, ENV 1, VAR and BLEND do not act on the Formant model and are hidden.

**DEST** shows Effects only, Direct Out or None. Use the [Mixer](mixer.md) to change the destination, sends, LEVEL (-60 .. +12 dB), and F-PAN (-100 .. +100 percent). F-PAN offsets the cutoff between the stereo channels.

## PZ curve editor

Choose **PZ SVF** on an enabled filter and tap the expand button in the upper-right of its graph. Tap to add or select a point, then drag to move it. **DELETE POINT** removes the selected point when enabled. **RESET** replaces the draft with a flat curve. **APPLY** saves the draft to the selected filter. **BACK** discards the draft.

## Note and Velo curves

Tap a number field to open its choice list at the current value. **POINT** lists the points in the current curve. **X** sets the note or velocity position within its neighbouring points. The end positions stay fixed. **Y** sets the output percentage and **CURVE** bends the segment after the selected point. **GRID X** and **GRID Y** set the number of grid divisions. Use the list’s arrows to page through values. **TARGETS** opens the routes fed by this curve.

See also: [Envelopes](envelopes.md) · [Modulation](modulation.md) · [FX](fx.md) (the FX Filter uses the same models) · [User manual](../README.md)
