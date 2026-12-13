# Controls: touch, Q-Links, mouse and values

How to operate SynthyBoy's pages with a finger, the Q-Link knobs and a USB mouse. The other chapters refer to this page instead of repeating these gestures.

## Touch

The screen follows **one finger**: while a finger is down, a second one is ignored.

| Gesture | What it does |
| :--- | :--- |
| Tap | Presses buttons and switches, selects a card, row or cell, or opens a list. A list opens on the left over the dimmed screen: tap a row to apply it, or tap beside the drawer to close it. |
| Tap a LED switch or LED list | A LED switch flips when you tap its whole cell. In a LED list the lit dot is the current choice. |
| Drag up or down on a knob or number field | Changes the value (up is more). A knob covers its whole range over 200 pixels. |
| Horizontal drag on a bar (modulation depth) | Changes the value; the whole bar is the whole range. |
| Vertical drag on a fader (Mixer) | Changes the level. |
| Double tap (two taps within 0.4 s and 30 pixels) | Sets a knob, number field, fader or depth bar to its default. |
| Long press (0.6 s without moving) on a knob or number field | Opens its modulation page, see [Modulation](modulation.md). |

## Q-Link knobs

A group contains up to four adjacent parameters. On four-knob MPCs such as Key 61, touching a member selects its bank. The active bank has one yellow outline and an unnumbered Q. The **Q-Link** button steps through the four banks, and the MPC remembers the selected bank per page.

On MPC XL, pages with up to four groups use fixed slots across the 16 knobs. There is no overlay bank outline or Q marker. The [Q-Link implementation](../../dsp-knowledge/mpc-display.md#hardware-generation-q-link-frame-visual-policy-measured-source-and-test-facts) describes both policies.

**Stepped controls.** Switches, lists and whole-number steppers do not sweep from 0 to 100 percent with a Q-Link. One small turn (about 6 of the 128 clicks of the knob's travel) moves them one step, and a very fast turn moves at most four steps at once. Fine values such as a transpose in semitones behave as normal knobs.

**Names.** The name and value on a knob's display are those of the parameter it currently controls. A knob without a target shows "Q n".

**Key 61 pop-up.** The Key 61 can show a "Q-Link Status" pop-up when a knob is touched, which can make SynthyBoy's picture flicker. See [Installation](../INSTALL.md#key-61-switch-off-the-q-link-status-pop-up) for the switch.

## USB mouse

A USB mouse works like a finger on the plugin's pages. The pointer you see is the MPC's own pointer.

- **Left button = touch.** Press and drag to turn a knob, as with a finger. A click on the arc of a knob does not make the value jump to the pointer.
- **Wheel = Q-Link step** for the control under the pointer: one notch is one step. A button takes no wheel step.
- Other mouse buttons belong to the MPC.

## Value displays

Each control shows its value in the parameter's own unit: pan as C, L n or R n; levels in dB or percent; times in ms or s; tunings in semitones (st) or cents (ct).

Back to the [manual index](../README.md).
