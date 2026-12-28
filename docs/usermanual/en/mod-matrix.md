# Mod matrix

Use the matrix to find what moves a parameter, change the depth of a route or delay its start. Each row represents one [modulation route](modulation.md).

Open **Mod**. An empty matrix shows the [source board](#the-source-board). Choose a source, tap **ADD TARGET** in its target list and select a destination. Once you have a route, the matrix shows the rows below.

![The Mod page](../../screens/mod.jpg)

The counter on the page reads, for example, "5 / 64 SLOTS". Each route uses one slot. When all 64 slots are occupied, ADD and ADD TARGET are unavailable; remove an existing route to free capacity.

**Filter tabs:** **ALL**, **BY SOURCE** and **BY DEST**. BY SOURCE and BY DEST show a selector to choose the source group or the destination module, including EXTERNAL MPC.

**+ ADD** opens the first free slot and returns the filter to **ALL**. A new slot starts with Env 1, the first destination and +50% depth. Double-tapping AMOUNT resets it to 0%.

## Each row

**Control reference** · [Mod Matrix](../controls/mod.md)

- the stable slot number (tap to select the row); the selected route has an accent outline around its number;
- **SOURCE**: opens the list of sources; its first row, **TARGETS OF** and the name of the row's source, opens that source's [Modulation Targets](../controls/mod-targets.md) page with all of its routes;
- the **live dot** beside SOURCE lights up when the route contributes after depth, polarity, AUX and delay. It turns off when the contribution is zero or the route is bypassed. For external routes, it follows the accepted bridge value.
- **TARGET**: opens the grouped list of destinations (groups first, then parameters); supported sources can also choose [EXTERNAL MPC](modulation.md#external-mpc-destinations);
- the **AMOUNT** bar, -100 .. +100 percent, default 0: drag horizontally to change it, double tap to set the default;
- **POLARITY** (LED: UNI or BI);
- **STATE** (ON or OFF); bypassed routes remain editable and their source, target, amount and polarity are dimmed;
- **EDIT**: opens the slot page.

On four-knob devices the selected row is a Q group: Q 1 steps through the rows, Q 2 is SOURCE, Q 3 is TARGET and Q 4 is AMOUNT. External route source, target and AUX source are chosen from the touch lists to preserve bridge compatibility. On MPC XL the additional Q-Link groups address the selected route's polarity, state and AUX controls and the following two rows.

## The slot page (EDIT)

**Control reference** · [Mod Matrix Slot](../controls/mod-slot.md)

The title shows the slot and route, for example “01 LFO 1 > Filter 1 Cutoff”. On long routes the title gives priority to the destination. The source remains visible in the selector below. External assignments appear immediately. Their live dot lights only when the bridge accepts a contribution.

| Group | Control | Range and default |
| :--- | :--- | :--- |
| Top row | SOURCE, TARGET, AMOUNT | the two lists and the depth bar, -100 .. +100 percent |
| POLARITY | UNI / BI | LED choice |
| ROUTE | ON | the route acts while ON is lit |
| | STEREO | shown for an internal destination, not for an external one |
| SHAPE | CURVE | -10 .. +10; not shown while the slot has a drawn curve |
| TIME | DELAY | 0 .. 4000 ms |
| | RISE, FALL | 0 .. 5000 ms |
| SCALED BY | SOURCE | a second (auxiliary) source that multiplies the first |
| | INVERT, CURVE (-10 .. +10) | shown once a source is chosen; CURVE is not shown for a drawn auxiliary curve |

The window shows two graphs. **SHAPE** is the output of the route over the value of its source, with the CURVE, POLARITY and AMOUNT of the slot; the dashed line is the straight response. **TIME** shows what DELAY, RISE and FALL make of a source that steps up at note-on (dashed). The rise starts at note-on; DELAY holds the output at zero until it has passed.

On Q-Links the page has four groups: ROUTE (AMOUNT, POLARITY, ON, STEREO), SHAPE (CURVE), TIME (DELAY, RISE, FALL) and SCALED BY (SOURCE, INVERT, CURVE).

### Example: control the strength of an LFO with a macro

Start with a sustained saw wave through Filter 1, a low-pass cutoff around 500 Hz and LFO 1 set to a 2 Hz sine. Use an unassigned Macro 1 so you can hear only this route.

1. Set SOURCE to LFO 1 and TARGET to Filter 1 Cutoff, then set AMOUNT to +50% UNI.
2. Tap EDIT and choose Macro 1 as the SOURCE under SCALED BY. Leave INVERT off and both curves at 0.
3. With Macro 1 at zero the LFO contributes nothing; at 50% the route contributes half its normal depth; at 100% the full route depth is available. The cutoff's base setting still applies.
4. Raise DELAY to 500 ms if you want the route to start half a second after note-on. Set it back to zero for immediate modulation.

**What you should hear** — The note stays steady at zero. Turning up the macro makes the filter sweep deeper while the speed stays at two cycles per second.

**Tip** — Use AUX when the macro should control the strength of the movement. To move several parameters with the LFO instead, [route it through a macro](play-and-macros.md#modulating-a-macro-with-an-lfo).

For an external target the same auxiliary controls operate at control rate; STEREO is not available. See [External MPC destinations](modulation.md#external-mpc-destinations).

### Removing a route

Tap **DELETE** twice in the slot editor. **BACK** cancels confirmation. Choosing NONE for the source or destination also frees the slot. Use **OFF** to keep the route and its slot for later. Deleting the route also clears its settings, imported curves and saved external destination.

On **TARGETS** or **Control Modulations**, tap **×** on the route you want to remove. For example, if LFO 1 and Env 1 both drive Osc A LEVEL, removing the LFO row leaves Env 1 assigned. After removing the last source, use **ADD SOURCE** (top right) to choose another or **BACK** to return.

## The source board

**Control reference** · [Mod Source Board](../controls/mod-source-board.md)

When the matrix is empty, the **source board** shows centred rows of shortcuts. Tap a source to open its targets, then tap **ADD TARGET** and choose a destination. For a source outside the shortcuts, tap **ALL SOURCES** and choose a group. The list covers all 69 sources across ENVELOPES, LFOS, MACROS, PLAYER and SOUND.

The first route replaces the board with the matrix. **+ ADD** creates a slot while space remains. To add modulation directly from a control, long-press it and tap **ADD SOURCE**.

## Related

[Modulation](modulation.md) · [Play and Macros](play-and-macros.md) · [LFOs](lfos.md) · [User manual](../README.md)
