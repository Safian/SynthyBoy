# Modulation

Chapter 6 of the [user guide](../SynthyBoy-MPC-User-Guide.md). Source and destination counts are checked against `core/src/modulation.cpp` and `core/include/synthyboy/modulation.h`.

A **modulation** connects a **source** to a **destination** (a parameter) with a **depth** (-100 .. +100 percent), a polarity (UNI or BI) and an on/off switch. The engine has **64 slots** (see [Mod matrix](mod-matrix.md)).

**Sources (57):**
- Envelopes: Env 1 .. Env 6.
- LFOs (14): LFO 1 .. LFO 10 and the random LFOs, named "Random LFO 1 .. 4" in the engine (the board shows them as RLFO 1 .. 4).
- Macros: Macro 1 .. Macro 8.
- Player (17): Velocity, Note, Aftertouch, Pitch Wheel, Mod Wheel, Random per Note, Lift, Slide, Oct Note, Poly Aftertouch, Note-On Alt 1, Note-On Alt 2, Note-On Rand 2, Note-On Rand (Discrete), Release Velocity, Expression X, Fixed.
- Sound (12): Stereo, Voice Index, Voice Mod 1, Voice Mod 2, Oscillator A, Oscillator B, Oscillator C, Oscillator D, Noise, Filter 1, Filter 2, Active Voices.

**Destinations:** every modulatable parameter. The destination list has 1320 choices in total and shows groups first, then the parameters of a group.

**Making a route:**

1. **From the Mod page.** Tap a source chip on the **source board** (shown when no slot is in use) and pick the destination, or press **+ ADD** (a slot with Env 1 and +50 percent is made) and change SOURCE and TARGET on the row.
2. **From an envelope or an LFO.** On its page press **TARGETS**, then **ADD TARGET**, and pick a group and a parameter. The target rows then have depth, UNI/BI, ON/OFF and remove.
3. **From a macro.** On the Macros page tap the targets area of the macro card, then ADD TARGET.
4. **From a control.** A **long press** (0.6 s) on a knob or number field opens its modulation page. If nothing modulates the control yet, the page is the source board: tap one of the 57 sources. If the control already has routes, they are listed with the depth bar, UNI/BI, ON/OFF and remove, and a compact add row below them.
5. **Depth by dragging.** A knob that is modulated by the source selected on the Play page has a coloured tab at its top left; dragging on the tab changes that depth.

Knobs show the modulation: a marker at the live value, and an arc from the value over the depth of the selected source. The tab at the top left takes the colour of a source that modulates the knob, and is grey when other sources do.

**Macros.** A macro (0 .. 100 percent, default 0) is a source only: it does nothing until it has a target.

To confirm on the device (chapter 11): the wording of the empty-card hint on the Macros page, the long-press page's layout, and the tab colours.
