# LFOs and the drawn-shape editor

An LFO is a repeating shape that moves a value up and down. There are 10 shape LFOs and 4 random LFOs, 14 LFO sources in all (see [Modulation](modulation.md)).

![The LFO page](../../screens/lfo.jpg)

The page shows one LFO. The buttons at the top show the LFOs in use (**1 .. 10**), the random LFOs (**R1 .. R4**) and the one you are editing; **+** offers the next free one. The Play page shows the same LFO, and the project remembers which one.

**Top bar:** the LFO buttons, **EDIT** (DRAWN shape only; opens the shape editor) and **TARGETS** (the routes of this LFO, with their number).

**Display** (left): one cycle of the shape with the phase marker and a cursor that runs with the sounding voice. A strip above the graph shows delay and rise when set. With sync on KEY the display shows the shape at full height.

**Shape picker** (right, 13 cells): SINE, TRI, SAW UP, SAW DN, SQUARE, PULSE (25 percent), STEP UP, STEP DN, RANDOM (random steps), EXP UP, EXP DN, HALF (half sine), DRAWN (your own shape).

Under it, the **HOST** LED switch matters only in Free-run mode (and not with KEY sync). With HOST on, the LFO's phase follows the host's song position while the transport plays, so a song sounds the same each time. With HOST off the LFO runs freely on its own clock.

## Blocks

<!-- numbered-control-links -->

**Control reference** · [LFO](../controls/lfo.md) · [Random LFO](../controls/rnd.md)

<!-- /numbered-control-links -->

| Block | Control | Range and default |
| :--- | :--- | :--- |
| RATE | RATE | 0.01 .. 200 Hz, default 2 |
| | RISE | fade-in 0 .. 8000 ms |
| | SMOOTH | the LED on the label switches the smoothing; the knob sets the smooth time 1 .. 1000 ms and is dim while the LED is off |
| TIMING | SYNC (HZ / BPM / KEY) | Free (Hz), Tempo (BPM), Key follow |
| | MODE | Retrigger, Free-run, Envelope, Sustain envelope, Loop at point, Loop and hold |
| | PHASE | 0 .. 360 degrees |
| | DELAY | 0 .. 4000 ms |
| MOTION | DIRECTION | Forward, Reverse, Ping pong |
| | SWING | 0 .. 100 percent |
| | STEREO | -180 .. +180 degrees |
| | MONO | LED switch |

- **BPM mode:** the RATE knob is replaced by the **DIVISION** stepper (13 choices, from Freeze and 32 bars down to 1/64 note) with the LED switches **TRIP** and **DOT** under it.
- **KEY mode:** the rate follows the note you play. The block is named "RATE - FOLLOWS THE KEY" and holds **TRANSPOSE** (-60 .. +36 semitones, default -12) and **TUNE** (-100 .. +100 cents).

**Random LFOs (R1 - R4).** STYLE: PERLIN, S & H (sample and hold), SINE INT, LORENZ, ROSSLER. The display is the trace of the output. The RANDOM block holds RATE (0.01 .. 200 Hz, default 2), the HZ / BPM / KEY list, the STEREO LED switch and the trigger MODE (Retrigger or Free-run). Random LFOs have no EDIT button.

## The drawn-shape editor

<!-- numbered-control-links -->

**Control reference** · [LFO Shape Editor](../controls/lfo-shape-editor.md) · [LFO Point Modulation](../controls/lfo-point-modulation.md)

<!-- /numbered-control-links -->

![The random LFO page](../../screens/rnd.jpg)

The **EDIT** button opens the editor over the current view; **BACK** returns. Pressing EDIT on a built-in shape converts it into editable points and the shape becomes DRAWN; you can switch back to any factory shape with the shape picker.

The canvas holds 2 to 128 points; the top right shows the count (for example "9 / 128 POINTS"). The top left shows a status message for about three and a half seconds when a shape is saved, loaded or copied.

**Top bar:** BACK; the seven tools **POINT**, **FLAT**, **RAMP+**, **RAMP-**, **SELECT**, **SOFT** and **BEND**; **SHAPES**; **MORE**; **UNDO** (up to 32 steps) and **REDO**; **DELETE** (the selected inner points); **MOD** (point modulation, when a point is selected).

Each tool gives a different touch gesture, and every touch is one undo step:

- **POINT:** tap empty ground to add a point (snapped to the grid with SNAP on) and drag it. End points move only vertically; the round handle of a segment bends its curve (-20 to +20); a double tap on an inner point deletes it.
- **FLAT, RAMP+, RAMP-:** a touch on a grid cell draws a horizontal segment, a rising ramp or a falling ramp in that column; dragging across columns repeats it.
- **SELECT:** drag to select the points in a rectangle; a drag on a selected point moves the whole selection.
- **SOFT:** dragging a point moves the others with a falloff; with nothing selected, the points within 25 percent of the cycle follow.
- **BEND:** dragging a curve handle bends all bendable curves by the same amount.

**Right column.**

- SELECTED POINT: with one point, POINT, X (time 0.00 .. 1.00, not on the end points), Y (level 0.00 .. 1.00) and CURVE (-20 .. +20); with several, the selection count, the centre X and Y, and SCALE.
- GRID: X and Y divisions (2 .. 32, default 8) and SNAP. The grid is saved with the shape.
- TRIGGER (MODE, PHASE, BEND ALL); LOOP and SMOOTH are LED switches.

**START / LOOP marker.** A vertical line with a handle marks the phase position and is bound to PHASE. Its label depends on the trigger mode: START in Retrigger and Envelope, LOOP in Sustain envelope, Loop at point and Loop and hold, and a dimmed marker with the hint "FREE-RUN: PHASE SHIFTS THE CYCLE" in Free-run.

**Point modulation (MOD).** With points selected, MOD opens a page with BACK, MODULATE (TIME, LEVEL or CURVE), AMOUNT (-100 .. +100 percent), REMOVE and the source board of the 61 sources.

**SHAPES and MORE.**

- SHAPES opens the factory shapes, your saved shapes, and the save, replace, rename and delete actions.
- MORE opens EDIT actions (select all, flip, shift, reset curves), GRID actions (quick grids, halve, double) and COPY actions (to another LFO, an oscillator cycle to the LFO, the shape to an oscillator as a single-frame WAV).

See also: [Envelopes](envelopes.md) · [Modulation](modulation.md) · [User manual](../README.md)
</Content>
