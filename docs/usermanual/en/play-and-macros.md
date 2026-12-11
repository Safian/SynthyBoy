# Play and Macros

The Play tab puts one oscillator, one envelope and one LFO on a single page; the Macros tab gives you eight knobs that move many things at once. For touch, Q-Links and the yellow frame, see [Controls](controls.md).

## Play

<!-- numbered-control-links -->

**Control reference** · [Play](../controls/play.md)

<!-- /numbered-control-links -->

![The Play page](../../screens/play.jpg)

Each panel has a module selector, a live graph and its controls. Turning an assigned [Q-Link](controls.md#q-link-knobs) changes the selected module directly.

The dropdown at the top of each third chooses the module it shows. The choice is saved with the project.

| Third | Dropdown choices | What it shows |
| :--- | :--- | :--- |
| Oscillator | Osc A, Osc B, Osc C, Osc D, Noise | Power, routing, waveform, a shared type and source picker, PAN and LEVEL. The picker shows the current type above the source. A source that is off shows its picture dimmed. |
| Envelope | Env 1 to Env 6 | The envelope graph, always fitted to the third, with ATTACK, DECAY, SUSTAIN and RELEASE. |
| LFO | LFO 1 to LFO 10, RND 1 to RND 4 | A standard LFO shows its curve, SHAPE, RETRIG, RATE or DIVISION, HZ / BPM / KEY, FADE IN and SMOOTH. The SMOOTH label switches smoothing and the dial sets its time. Random LFOs use STYLE, SYNC and STEREO. |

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
