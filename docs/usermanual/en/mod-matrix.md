# Mod matrix

The Mod page lists every route in one place: which source moves which parameter, and by how much. For the concept (sources, destinations, other ways to make a route) see [Modulation](modulation.md).

![The Mod page](../../screens/mod.jpg)

The counter on the page reads, for example, "5 / 64 SLOTS". Each route uses one slot. When all 64 slots are occupied, ADD and ADD TARGET are unavailable; remove an existing route to free capacity.

**Filter tabs:** **ALL**, **BY SOURCE** and **BY DEST**. BY SOURCE and BY DEST show a selector to choose the source group or the destination module, including EXTERNAL MPC.

**+ ADD** makes a new slot in the first unused place (source Env 1, the first destination in the list, +50 percent) and opens its row for editing and returns the filter to ALL.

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

A title names the slot (for example "SLOT 01 LFO 1 -> Filter 1 Cutoff"); **DELETE** asks for confirmation and restores all route settings to defaults so the slot can be reused. Selecting NONE for the source or destination also frees the slot. Removing a route from the matrix, a source TARGETS page or a control MODULATIONS page clears its imported custom source and auxiliary curves as well as any saved external destination, so a reused slot starts with its default shape. The slot becomes available again once its content reset has been applied. External assignments appear immediately in the matrix; the live dot only indicates an accepted bridge contribution, not a pending assignment.

| Block | Control | Range and default |
| :--- | :--- | :--- |
| AUXILIARY SOURCE | SOURCE | a second source that multiplies the first |
| | SCALE (Output Scale) | 0 .. 200 percent, default 100 |
| | INVERT | LED switch |
| | CURVE (Aux Curve) | -10 .. +10 |
| SHAPE | CURVE | -10 .. +10 |
| | STEREO | LED switch |
| TIME | RISE | 0 .. 5000 ms |
| | FALL | 0 .. 5000 ms |
| | DELAY, or BEATS when tempo sync is on | 0 .. 4000 ms, or 0 .. 8 beats |
| | SYNC | LED switch (Delay Tempo Sync) |

### Example: control the strength of an LFO with a macro

1. Set SOURCE to LFO 1 and TARGET to Filter 1 Cutoff, then set AMOUNT to +50% UNI.
2. Tap EDIT and choose Macro 1 as AUX SOURCE. Leave SCALE at 100%, INVERT off and both curves at 0.
3. With Macro 1 at zero the LFO contributes nothing; at 50% the route contributes half its normal depth; at 100% the full route depth is available. The cutoff's base setting still applies.
4. Switch SYNC on and set BEATS to 1 if you want the route to start one beat after note-on. Set it back to zero for immediate modulation.

Signal flow: LFO 1 × Macro 1 → route amount → Filter 1 Cutoff.

For an external target the same auxiliary controls operate at control rate; STEREO is not available. See [External MPC destinations](modulation.md#external-mpc-destinations).

### Removing a route

Tap DELETE in the slot editor, then tap it again to confirm. BACK cancels the pending confirmation. You can also remove individual assignments directly from TARGETS and MODULATIONS. A disabled (OFF) route still occupies a slot until removed.

## The source board

**Control reference** · [Mod Source Board](../controls/mod-source-board.md)

While no slot is in use, the page shows the **source board**: quick-access source chips and the ALL SOURCES list (all 69 sources), in the groups ENVELOPES, LFOS, MACROS, PLAYER and SOUND, each with its count. Tap a chip, then pick the target. The board goes away when the first slot exists; **+ ADD** creates a slot while there is available capacity. A long press on an unmodulated control opens the same board for that control.

See also: [Modulation](modulation.md) · [User manual](../README.md)
