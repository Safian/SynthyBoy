# Play and Macros

The Play tab puts one oscillator, one envelope and one LFO on a single page; the Macros tab gives you eight knobs that move many things at once. For touch, Q-Links and the yellow frame, see [Controls](controls.md).

## Play

<!-- numbered-control-links -->

**Control reference** · [Play](../controls/play.md)

<!-- /numbered-control-links -->

![The Play page](../../screens/play.jpg)

The page has three thirds side by side: **oscillator** (left), **envelope** (middle) and **LFO** (right). Each third has a header dropdown, a live display and its dials below. The dials are the real controls of the module the third shows, so turning a Q-Link changes that module directly. The chips on screen show which knob turns which control (eight per third, 24 in all).

The dropdown at the top of each third chooses the module it shows. The choice is saved with the project.

| Third | Dropdown choices | What it shows |
| :--- | :--- | :--- |
| Oscillator | Osc A, Osc B, Osc C, Osc D, Noise | Power button (left of the header), ROUTE (F1, F2, F12, M, DIR, BAL, OFF; not shown for Sub), one cycle of the sound, WAVE / TYPE / SOURCE, PAN (-100 .. +100 percent) and LEVEL (0 .. 100 percent). A source that is off shows its picture dimmed. |
| Envelope | Env 1 to Env 6 | The envelope graph, always fitted to the third, with ATTACK, DECAY, SUSTAIN and RELEASE. |
| LFO | LFO 1 to LFO 10, RND 1 to RND 4 | The LFO curve, SHAPE, RATE (or DIVISION with tempo sync), the **HZ / BPM / KEY** buttons (the lit one is the mode), RISE and SMOOTH. The LED in front of SMOOTH switches the smoothing and the dial sets its time. Random LFOs have STYLE, SYNC and STEREO instead. |

Details: [Oscillators](oscillators.md) (Noise has its own choices there), [Envelopes](envelopes.md), [LFOs](lfos.md).

## Macros

<!-- numbered-control-links -->

**Control reference** · [Macros](../controls/macros.md)

<!-- /numbered-control-links -->

![The Macros page](../../screens/macros.jpg)

Eight macros, shown as cards in two rows of four. A macro is one knob that moves every target you give it, so a whole sound change sits on one Q-Link. A macro is a modulation source only: it does nothing until it has a target.

- **Knob.** MACRO n, 0 .. 100 percent, default 0.
- **Targets.** Tap the targets area of a card to open its targets page: the routes with depth, polarity (UNI / BI), ON / OFF and remove, and ADD TARGET (see [Modulation](modulation.md)).
- **Banks.** The header shows MACROS 1-4 (first row) or MACROS 5-8 (second row). The row in front has the yellow frame and is the one the first four Q-Links turn; on the Key 61 the Q-Link button steps between the rows.
- **Names.** Each macro has a name of up to 16 characters (default "Macro n"), saved in the preset. Tap the name to type a new one. The name appears on the Mod page, in the pickers and on the knob displays.

See also: [Modulation](modulation.md) · [User manual](../README.md)
