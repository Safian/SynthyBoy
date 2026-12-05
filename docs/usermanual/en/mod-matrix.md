# Mod matrix

The Mod page lists every route in one place: which source moves which parameter, and by how much. For the concept (sources, destinations, other ways to make a route) see [Modulation](modulation.md).

![The Mod page](../../screens/mod.jpg)

The counter on the page reads, for example, "5 / 64 SLOTS". Each route uses one slot.

**Filter tabs:** **ALL**, **BY SOURCE** and **BY DEST**. BY SOURCE and BY DEST show a stepper to choose the source group or the destination module.

**+ ADD** makes a new slot in the first unused place (source Env 1, the first destination in the list, +50 percent) and opens its row for editing.

## Each row

<!-- numbered-control-links -->

**Control reference** · [Mod Matrix](../controls/mod.md)

<!-- /numbered-control-links -->

- the number (tap to select the row);
- **SOURCE**: opens the list of sources;
- **TARGET**: opens the grouped list of destinations (groups first, then parameters);
- the **AMOUNT** bar, -100 .. +100 percent, default 0: drag horizontally to change it, double tap to set the default; the dot is the live value;
- **POLARITY** (LED: UNI or BI);
- **STATE** (ON or OFF);
- **MORE**: opens the slot page.

The selected row is a Q group: Q 1 steps through the rows, Q 2 is SOURCE, Q 3 is TARGET and Q 4 is AMOUNT.

## The slot page (MORE)

<!-- numbered-control-links -->

**Control reference** · [Mod Matrix Slot](../controls/mod-slot.md)

<!-- /numbered-control-links -->

A title names the slot (for example "SLOT 01 LFO 1 -> Filter 1 Cutoff"); **DELETE** asks for confirmation.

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

## The source board

<!-- numbered-control-links -->

**Control reference** · [Mod Source Board](../controls/mod-source-board.md)

<!-- /numbered-control-links -->

While no slot is in use, the page shows the **source board**: all 57 sources as chips, in the groups ENVELOPES, LFOS, MACROS, PLAYER and SOUND, each with its count. Tap a chip, then pick the target. The board goes away when the first slot exists; **+ ADD** is always there. A long press on an unmodulated control opens the same board for that control.

See also: [Modulation](modulation.md) · [User manual](../README.md)
</Content>
