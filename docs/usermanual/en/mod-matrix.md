# Mod matrix

Chapter 5.10 of the [user guide](../SynthyBoy-MPC-User-Guide.md). Checked against `core/src/modulation.cpp`, `core/include/synthyboy/modulation.h` and `shell-mpc/overlay/mod_ui.h`.

The matrix connects **sources** (envelopes, LFOs, macros, keys, the wheel and pads) to the **destinations** (parameters) they move. The engine has **64 slots**; the counter on the page reads, for example, "5 / 64 SLOTS". There are **57 sources** and **1320 destination choices** (the destination list includes "None"; the modulatable parameters are the rest).

**Filter tabs:** **ALL**, **BY SOURCE** and **BY DEST**. BY SOURCE and BY DEST show a stepper to choose the source group or the destination module.

**+ ADD** makes a new slot in the first unused place: source Env 1, the first destination in the list, amount +50 percent. It opens the slot's row for editing.

**Each row:**
- the number (a tap selects the row);
- **SOURCE** (a button that opens the list of sources);
- **TARGET** (opens the grouped list of destinations: first the groups, then the parameters);
- the **AMOUNT** bar, -100 .. +100 percent, default 0: a horizontal drag changes it, a double tap sets the default; the dot is the live value;
- **POLARITY** (LED: UNI or BI);
- **STATE** (ON or OFF);
- **MORE** (opens the slot page).

**Q group:** the selected row. Q 1 steps through the rows; Q 2 is SOURCE, Q 3 is TARGET and Q 4 is AMOUNT.

**The slot page (MORE).** A title names the slot (for example "SLOT 01 LFO 1 -> Filter 1 Cutoff"); **DELETE** asks for confirmation. Blocks:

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

The auxiliary source is a second source that multiplies the first: the aux block's behaviour is to confirm on the device (chapter 11).

**The source board.** With no slot in use, the page shows the **source board**: every one of the 57 sources as a chip, in the groups ENVELOPES, LFOS, MACROS, PLAYER and SOUND, each with its count. Tap a chip, then pick the target. The board goes away when the first slot exists; **+ ADD** is always there.

**Modulating a control directly.** A long press (0.6 seconds) on a control that nothing modulates yet opens the same source board, for that control. One tap on a source makes the modulation. Once the control has modulations, its page lists them and keeps a compact add row.

**To confirm on the device (chapter 11):** the exact wording of the board titles, and the drag distance of the depth bar.
