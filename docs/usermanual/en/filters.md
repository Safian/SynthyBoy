# Filters 1 and 2

The Filter tab shapes the sound with two filters and shows **one filter at a time**. Its sub-pages are Filter 1, Filter 2 and the note and velocity curve editors; the tab opens on the sub-page you used last. For gestures and Q-Links, see [Controls](controls.md).

![The Filter page](../../screens/filter.jpg)

## Header

<!-- numbered-control-links -->

**Control reference** · [Filter 1 and 2](../controls/filter.md) · [Note curve](../controls/note.md) · [Velocity curve](../controls/velo.md)

<!-- /numbered-control-links -->

- **Power** (Filter N On): Filter 1 is on by default, Filter 2 is off.
- **Model:** 27 models: Analog, Dirty, Ladder, Digital, Diode, Formant, Comb, Phaser, Multi SVF, Slope, EQ 6 dB, Ring Mod, Sample Hold, Smear, French LP, Add Bass, Scream, New Wsp, DJ Mixer, Diffusor, EMS Ladder, PZ SVF, Normal, Multi Morph, Flanges, Misc, New.
- **Style:** 12 styles, from "Style A (12 dB)" and "Style B (24 dB)" up to "Style L".
- **CLEAN** (LED switch): hidden for Comb and Formant.
- **OUTPUT** (route button): Effects only (the default, shown as M), Direct Out or None.

## Display

The filter's response curve on a log frequency axis from 20 Hz to 20 kHz; the plot runs from +30 dB down to -48 dB, with gridlines at +24, 0, -24 and -48. It is drawn with the cutoff and resonance of the voice that sounded last and moves with the modulation. Drag the handle on the curve to change cutoff and resonance together; a bubble shows the values.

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
| | VAR | 0 .. 100, default 50. With Formant this slot shows RESONANCE instead (30 .. 100, default 85) |
| | BLEND | 0 .. 100 percent. With the Comb model this slot shows COMB instead (0 .. 84 semitones, default 42) |
| OUT | BLEND | 0 .. 100 percent. Shown here only with the Comb model; with every other model BLEND is the last control of TRACK |
| | ROUTING | Parallel, Series 1 to 2, Series 2 to 1 (one setting for both filters) |
| | MODEL, STYLE | the model and style choices above |

With the **Formant** model a FORMANT block appears: X and Y (0 .. 100), TRANSPOSE (-12 .. +12 semitones) and SPREAD (-100 .. +100).

The filter's LEVEL (-60 .. +12 dB) and PAN (-100 .. +100 percent) are on the [Mixer](mixer.md).

See also: [Envelopes](envelopes.md) · [Modulation](modulation.md) · [FX](fx.md) (the FX Filter uses the same models) · [User manual](../README.md)
</Content>
