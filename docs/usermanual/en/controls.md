# Controls: touch, Q-Links, mouse and values

Chapter 4 of the [user guide](../SynthyBoy-MPC-User-Guide.md). The behaviour described here is from the plugin's code and the earlier draft; the sections on the host's Q-Link pop-up and the mouse are **not yet checked on the device** (chapter 11).

## Touch

The touch screen follows **one finger**: while a finger is down, a second one is ignored.

| Gesture | What it does |
| :--- | :--- |
| Tap | Presses buttons and switches, selects a card, row or cell, or opens a list popup. A list popup opens on the left over the dimmed screen: tap a row to apply it; tap beside the drawer to close it. |
| Tap a LED switch or a LED list | A LED switch flips when you tap its whole cell. In a LED list the lit dot is the current choice. |
| Drag up or down on a knob or number field | Changes the value (up is more). A knob covers its whole range over 200 pixels. |
| Horizontal drag on a bar (modulation depth) | Changes the value; the whole bar is the whole range. |
| Vertical drag on a fader (Mixer) | Changes the level. |
| Double tap (two taps within 0.4 s and 30 pixels) | Sets a knob, number field, fader or depth bar to its default. |
| Long press (0.6 s without moving) on a knob or number field | Opens its modulation page (chapter 6). |

## The Q frame and the numbered chips

Controls are grouped in **Q groups** of four. One group is **active**: it has a yellow frame, and its four members have yellow chips with the numbers 1 to 4. The chip number is the Q-Link knob that turns that control.

- Touch a control of another group to make that group active.
- The other groups carry quiet chips with the numbers of the knobs that would turn them. On a 16-knob device (the XL) these are 5 to 16 in reading order; on the Key 61 they are relative to the bank.
- A LED switch that is part of a group has its own chip. A button that only opens a page has none.

## The Q-Link knobs

**MPC XL (16 knobs).** All 16 knobs work at once: knobs 1 - 4 turn the active group, and knobs 5 - 16 the next groups in reading order.

**MPC Key 61 (4 knobs, four banks).** The four knobs turn four values. The **Q-Link** button steps through four banks: bank 1 = knobs 1 - 4 (the active group), bank 2 = 5 - 8, bank 3 = 9 - 12, bank 4 = 13 - 16. The host remembers the bank per tab.

**Stepped controls.** Switches, lists and whole-number steppers do not sweep from 0 to 100 percent with a Q-Link. One small turn (about 6 of the 128 clicks of the knob's travel) moves them one step. A very fast turn moves at most four steps at once. Fine values such as a transpose in semitones behave as normal knobs.

**Names.** The name and value a knob shows are those of the parameter it currently controls. A knob without a target shows "Q n".

**Key 61 pop-up.** On the Key 61 the host can show a "Q-Link Status" pop-up when a knob is touched. The setting to switch it off is in Preferences; see [Known limitations](../SynthyBoy-MPC-User-Guide.md#8-known-limitations) (to confirm on the device, chapter 11).

## USB mouse

A USB mouse works like a finger on the plugin's pages. The pointer you see is the MPC's own pointer.

- **Left button = touch.** A press and a drag turn a knob, as with a finger. A click on the arc of a knob does not make the value jump to the pointer.
- **Wheel = Q-Link step** for the control under the pointer: one notch is one step; a button takes no wheel step.
- Other mouse buttons belong to the MPC.

To confirm on the device (chapter 11): the mouse behaviour on the Key 61 and the XL.

## Value displays

Each control shows its value in the parameter's own unit: pan as C, L n or R n; levels in dB or percent; times in ms or s; tunings in semitones (st) or cents (ct).
