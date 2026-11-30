# Filters 1 and 2

Chapter 5.7 of the [user guide](../SynthyBoy-MPC-User-Guide.md). Checked against `core/src/param_table.cpp` and `shell-mpc/overlay/filter_ui.h`.

The Filter tab shows **one filter at a time**. Its sub-pages are Filter 1, Filter 2 and the note and velocity curve editors; the first page the tab opens depends on the sub-page you chose last.

**Header:**
- **Power** (Filter N On): Filter 1 is on by default, Filter 2 is off.
- **Model**: 27 models: Analog, Dirty, Ladder, Digital, Diode, Formant, Comb, Phaser, Multi SVF, Slope, EQ 6 dB, Ring Mod, Sample Hold, Smear, French LP, Add Bass, Scream, New Wsp, DJ Mixer, Diffusor, EMS Ladder, PZ SVF, Normal, Multi Morph, Flanges, Misc, New.
- **Style**: 12 styles, "Style A (12 dB)", "Style B (24 dB)" and so on up to "Style L".
- **CLEAN** (LED switch): hidden for Comb and Formant.
- **OUTPUT** (route button): Filter N Destination: Effects only (the default, shown as M), Direct Out, or None. The popup also offers BUS 1 and BUS 2.

**Display.** The response curve the filter has: log frequency 20 Hz .. 20 kHz; the plot runs from +30 dB down to -48 dB, with gridlines at +24, 0, -24 and -48. It is drawn with the cutoff and resonance of the voice that sounded last, and it moves with the modulation. Drag the handle on the curve to change cutoff and resonance together; a bubble shows the values.

**Blocks.** Each block is one Q group.

| Block | Control | Range and default |
| :--- | :--- | :--- |
| MAIN | CUTOFF | 20 .. 20000 Hz, default 12 kHz |
| | RESO | 0 .. 100, default 20 |
| | DRIVE | 0 .. 20 dB |
| | MIX | 0 .. 100 percent, default 100 |
| TRACK | KEYTRACK | -100 .. +100 percent |
| | ENV 1 | LED switch: Env 1 shapes the filter (default on) |
| | VAR | 0 .. 100, default 50. With Formant this slot shows RESONANCE instead (30 .. 100, default 85); VAR is hidden there |
| | COMB | 0 .. 84 semitones, default 42. Shown only when the model is Comb; hidden otherwise |
| OUT | BLEND | 0 .. 100 percent |
| | ROUTING | Parallel, Series 1 to 2, Series 2 to 1 (one setting for both filters) |
| | MODEL, STYLE | the model and style choices (above) |

LEVEL (-60 .. +12 dB) and PAN (-100 .. +100 percent) of the filter are not edited on this page: they are on the Mixer. A control that does not apply to the current model is hidden, not dimmed.

With the model **Formant** a FORMANT group appears with X and Y (0 .. 100), TRANSPOSE (-12 .. +12 semitones) and SPREAD (-100 .. +100). The formant pad has no picture yet (chapter 11).

A long press on a knob opens its modulation page (chapter 6).

To confirm on the device (chapter 11): what the combined F1+F2 curve shows on the display, and the exact labels of the note and velocity editors.
