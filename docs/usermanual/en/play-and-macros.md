# Play and Macros

Chapter 5.1 and 5.2 of the [user guide](../SynthyBoy-MPC-User-Guide.md).

## Play

![The Play page](../../screens/play.jpg)

The Play tab is one page with three thirds side by side: the **oscillator** (left), the **envelope** (middle) and the **LFO** (right). Each third has a header dropdown, a live display under it, and its dials and choices below. The displays share one height, and the plot sits below the header.

Each third has eight Q-Link proxies (24 in all). A proxy is the real parameter of the module the third shows, so turning a knob changes that module. The chips on the screen show which knob turns which control; on the Key 61 the four knobs follow the group you touch.

**Header dropdown.** Each third has one dropdown at the top. Tap it to choose the module the third shows:
- oscillator third: Osc A, Osc B, Osc C, Osc D and Noise;
- envelope third: Env 1 to Env 6;
- LFO third: LFO 1 to LFO 10 and RND 1 to RND 4.

The choice is saved with the project.

**Oscillator third.**

| Control | What it does |
| :--- | :--- |
| Header dropdown | Chooses the sound source the third shows and edits. |
| Power button | Switches the shown source on and off. It sits at the left of the header. A source that is off shows its picture dimmed (see [Oscillators](oscillators.md)). |
| ROUTE (F1, F2, F12, M, DIR, BAL, OFF) | The output target of that source. It sits in the header, at its right end. Not shown for Sub. |
| Display | One cycle of the oscillator. |
| WAVE / TYPE / SOURCE | The oscillator type and the table, file or waveform under the display. |
| PAN | -100 .. +100 percent (C, L n, R n). |
| LEVEL | 0 .. 100 percent. |

**Envelope third.** The header dropdown chooses Env 1 .. Env 6. The envelope graph is drawn below the header and always fits the third. Under it are the dials ATTACK, DECAY, SUSTAIN and RELEASE. Details in [Envelopes](envelopes.md).

**LFO third.** The header dropdown chooses LFO 1 .. LFO 10 or RND 1 .. RND 4. The LFO curve is drawn below the header. Under it are the SHAPE choice, the RATE dial (or the DIVISION choice with a tempo sync), the **HZ / BPM / KEY** buttons (the lit one is the mode), RISE and SMOOTH. The random LFOs have STYLE, SYNC and STEREO choices instead. SMOOTH has a LED in front of its name: the LED switches the smoothing, and the dial sets its time. Details in [LFOs](lfos.md).

Noise has its own choices (sound and filter): see [Oscillators](oscillators.md).

## Macros

Eight macros, shown as cards in two rows of four. A macro is one knob that moves every target you give it, which puts a whole sound change on one Q-Link.

- **Each card** has a knob (MACRO n, 0 .. 100 percent, default 0) and the targets the macro drives. A tap on the targets area opens the **targets page** of the macro: its routes with depth, polarity (UNI / BI), ON / OFF and remove, and ADD TARGET (see [Modulation](modulation.md)).
- **Bank.** The header shows the bank: MACROS 1-4 (the first row) or MACROS 5-8 (the second row). The bank in front is the active Q group (yellow frame).
- **Q-Links.** Bank 1 is macros 1 - 4 and bank 2 is macros 5 - 8. On the Key 61 the Q-Link button steps between the two rows. On the XL the other row is also on knobs 5 - 8 (see [Controls, section 4.3](controls.md)).
- **Names.** Each macro has a name of up to 16 characters, stored in the preset; the default is "Macro n". A tap on the name opens a keyboard page to type a new name; the name is used on the Mod page, in the pickers and on the knob displays.

To confirm on the device (chapter 11): the wording of the empty-card hint (no targets), the keyboard page's button labels, and whether a drag that starts on the name still turns the knob.
