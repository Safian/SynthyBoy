# Modulation

Modulation moves a parameter automatically or from your playing. A **route** connects a **source** to a **destination** (a parameter) with a **depth** (-100 .. +100 percent), a polarity (**UNI** or **BI**) and an on/off switch. SynthyBoy holds up to **64 routes** at once; the [Mod matrix](mod-matrix.md) page lists and edits them all.

## Sources (61)

| Group | Sources |
| :--- | :--- |
| Envelopes (6) | Env 1 .. Env 6 |
| LFOs (18) | LFO 1 .. LFO 10, the four random LFOs (RLFO 1 .. 4 on the board) and their Y outputs (RLFO 1 Y .. 4 Y: the second coordinate of the Lorenz attractor style, the bottom value for the other styles) |
| Macros (8) | Macro 1 .. Macro 8 (a macro is a source only; it does nothing until it has a target) |
| Player (17) | Velocity, Note, Aftertouch, Pitch Wheel, Mod Wheel, Random per Note, Lift, Slide, Oct Note, Poly Aftertouch, Note-On Alt 1, Note-On Alt 2, Note-On Rand 2, Note-On Rand (Discrete), Release Velocity, Expression X, Fixed |
| Sound (12) | Stereo, Voice Index, Voice Mod 1, Voice Mod 2, Oscillator A .. D, Noise, Filter 1, Filter 2, Active Voices |

## Destinations

Every modulatable parameter is a destination. The destination list is grouped: first the groups (modules), then the parameters of a group.

## Making a route

<!-- numbered-control-links -->

**Control reference** · [Modulation Targets](../controls/mod-targets.md) · [Control Modulations](../controls/control-modulations.md)

<!-- /numbered-control-links -->

1. **From a control.** Long-press a knob or number field (0.6 s). If nothing modulates it yet, its page is the source board: tap one of the 61 sources. If it already has routes, they are listed with depth bar, UNI/BI, ON/OFF and remove, plus a compact add row.
2. **From an envelope or an LFO.** Press **TARGETS** on its page, then **ADD TARGET**, and pick a group and a parameter. The target rows have depth, UNI/BI, ON/OFF and remove.
3. **From a macro.** Tap the targets area of the macro card on the Macros page, then ADD TARGET.
4. **From the Mod page.** Tap a source chip on the source board, or press **+ ADD**, and set SOURCE and TARGET on the row (see [Mod matrix](mod-matrix.md)).
5. **Depth by dragging.** A knob modulated by the source selected on the Play page has a coloured tab at its top left; drag the tab to change that depth.

## What a modulated knob shows

A marker shows the live value, and an arc runs from the value over the depth of the selected source. The tab at the top left takes the colour of a source that modulates the knob, and is grey when other sources do.

See also: [Mod matrix](mod-matrix.md) · [Play and Macros](play-and-macros.md) · [Envelopes](envelopes.md) · [LFOs](lfos.md) · [User manual](../README.md)
</Content>
