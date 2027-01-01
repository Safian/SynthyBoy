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

## Cursor buttons and data dial

The cursor buttons move a frame from control to control. The data dial then works on the framed control.

| Control | Turn the dial | Press the dial |
| --- | --- | --- |
| Dial, value field or fader | Change the value | Open the number menu when there is one |
| List | Step to the previous or next entry without opening the list | Open the list |
| Switch | Turn it on or off | Toggle it |
| Row of choices | Step through the choices | |
| Action button | Nothing | Run the action |

Touching a control moves the frame to it. A dimmed control has no effect in the present mode and is skipped. The on-screen keyboard, the source board of Mod and the buttons above the Note and Velo curves need a touch.

## Q-Link knobs

![Macros page with two rows of eight macro cards](../../screens/macros.jpg)

**MPC Key 61.** A bank controls up to four adjacent parameters. A yellow frame shows the active bank. The **Q-Link** button moves the frame to the next bank. Touching a control moves it to the bank of that control. Each bank keeps its place on the page. In lists of modulation routes and on detail pages the knobs follow the row or group you touched last. The MPC remembers the selected bank for each page. If the screen flickers, [turn off the status pop-up](../INSTALL.md#key-61-switch-off-the-q-link-status-pop-up).

**MPC XL.** Pages with up to four groups use fixed positions across the 16 knobs. There is no bank outline or Q marker. The displays show the names and values of the assigned controls. The module stands before a name only where two knobs of the page would read the same, as on the Mixer. The display of an unassigned knob stays empty.

**Try it.** Load **Elephant Walk**, open **Play → Macros** and select the first bank on Key 61. Hold C2 and turn Q-Link 3 slowly. Listen for the top end opening up as **Open** rises. On XL, turn Q-Link 3 directly.

**Stepped controls.** A short turn moves a switch, list or stepped selector by one item. A fast turn advances up to four items at once. Fine adjustments, including semitone transposition, follow the normal dial response.

### Play Q-Link assignments

The table shows [Play](../controls/play.md) with Osc A and a standard LFO. On Key 61 each row of the table is one bank.

| Q-Links | First | Second | Third | Fourth |
|---|---|---|---|---|
| 1–4 | Level | Pan | Power | Source |
| 5–8 | Attack | Decay | Sustain | Release |
| 9–12 | Shape | Retrigger mode | Rate | Rise |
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
