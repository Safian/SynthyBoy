# Controls: touch, Q-Links, mouse and values

Use the touchscreen to choose a control and the Q-Links to change it while playing. [Browse by screen](../controls/README.md) or [find a control by function](../controls/functions.md).

## Touch

The touchscreen follows one finger at a time. While one finger is down, a second touch is ignored.

| Gesture | Result |
| --- | --- |
| Tap a button or card | Activate it or select it. Tap anywhere in an LED switch cell to toggle it. In an LED list the lit dot marks the current choice. |
| Tap a list | Choose a group and then a value. Tap outside to cancel, or use the close button in a panel skin. |
| Drag a dial, value field or mixer fader vertically | Up increases the value. Down decreases it. |
| Drag a depth bar horizontally | Change how far a modulation route moves its target. |
| Double-tap a dial, value field, fader or depth bar | Restore its default. This can differ from the value in your preset. |
| Hold a modulatable dial or value field still for half a second | Open its [modulation routes](modulation.md#making-a-route). |

## Q-Link knobs

![Macros page with two rows of eight macro cards](../../screens/macros.jpg)

**MPC Key 61.** A bank controls up to four adjacent parameters. On Tuning, touching a control puts its group in the first bank. The remaining groups follow in order and wrap around. Check the physical bank LEDs separately. Touching a control can change the assignments while the same bank LED stays lit. For example, after tapping MPE to enable it, select bank 1 and turn the second knob for MPE BEND. Bank 3 now controls the scale settings. The **Q-Link** button steps through the four banks. The MPC remembers the selection for each page. If the screen flickers, [turn off the status pop-up](../INSTALL.md#key-61-switch-off-the-q-link-status-pop-up).

**MPC XL.** Pages with up to four groups use fixed positions across the 16 knobs. There is no bank outline or Q marker. The displays show the assigned parameter names and values. An unassigned knob shows “Q n”.

**Try it.** Load **Fat Reese**, open **Play → Macros** and select the first bank on Key 61. Hold C2 and turn Q-Link 1 slowly. Listen for the top end opening up as **Cutoff** rises. On XL, turn Q-Link 1 directly.

**Stepped controls.** A short turn moves a switch, list or stepped selector by one item. A fast turn advances up to four items at once. Fine adjustments, including semitone transposition, follow the normal dial response.

### Play Q-Link assignments

The table shows [Play](../controls/play.md) with Osc A highlighted and a standard LFO. On Key 61 the highlighted group comes first and the other groups wrap around. On XL the groups stay in place.

| Q-Links | First | Second | Third | Fourth |
|---|---|---|---|---|
| 1–4 | Level | Pan | Power | Source |
| 5–8 | Attack | Decay | Sustain | Release |
| 9–12 | Shape | Retrigger mode | Rate or division | Rise |
| 13–16 | Oscillator selection | Output routing | Envelope selection | LFO selection |

For **Noise**, Q-Link 2 keeps Pan. Filter moves to Q-Link 4 and replaces routing in the selector group when available. With oscillator power off, Level and Pan are unavailable. A random LFO uses style and mode and has no Rise. Key sync leaves Rate unassigned.

## USB mouse

- Left-click and drag like a finger. Clicking a dial's arc leaves the value where it is until you drag.
- Turn the wheel over a control to move one Q-Link step per notch. Buttons ignore the wheel. In the Mod Matrix list, the wheel scrolls rows even over Source, Destination and Amount. Release the current edit before scrolling.
- The MPC handles the other mouse buttons.

## Value displays

| Display | Meaning |
| --- | --- |
| C, L, R | Centre, left or right pan |
| dB, % | Decibels or percentage |
| ms, s | Milliseconds or seconds |
| st, ct | Semitones or cents. One semitone equals 100 cents. |

[Five-minute walkthrough](../quick-start.md) · [Play and macros](play-and-macros.md) · [User manual](../README.md)
