# LFOs and the drawn-shape editor

Chapter 5.9 of the [user guide](../SynthyBoy-MPC-User-Guide.md). The ranges and choices are checked against `core/src/param_table.cpp` and `shell-mpc/ui/lfo_names.h`. The editor gestures, menus and file handling below are from the earlier draft and are **not yet checked**; see chapter 11.

The LFO page shows one LFO. The buttons at the top show the LFOs in use (**1 .. 10**) and the random LFOs (**R1 .. R4**), and the one you are editing. **+** offers the next free LFO or random LFO; choosing writes nothing. The Play page shows the same LFO, and a project remembers which one. The engine has 10 shape LFOs and 4 random LFOs: 14 LFO sources in all (see [Modulation](modulation.md)).

**Top bar:** the LFO buttons, **EDIT** (the DRAWN shape only; opens the shape editor) and **TARGETS** (the routes of this LFO, with their number).

**Display** (left): one cycle of the shape with the phase marker and a cursor that runs with the sounding voice. A strip above the graph shows delay and rise when set. With the sync list on KEY the display shows the shape at full height.

**Shape picker** (right, 13 cells): SINE, TRI, SAW UP, SAW DN, SQUARE, PULSE (25 percent), STEP UP, STEP DN, RANDOM (random steps), EXP UP, EXP DN, HALF (half sine), DRAWN (your own shape). Under it, the **HOST** LED switch: it matters only in Free-run mode (and not with the KEY sync). Then the LFO's phase follows the host's song position while the transport plays, so a song plays the same each time. With HOST off the LFO runs freely on its own clock.

**Blocks** (one Q group each):

| Block | Control | Range and default |
| :--- | :--- | :--- |
| RATE | RATE | 0.01 .. 200 Hz, default 2 |
| | RISE | fade-in 0 .. 8000 ms |
| | SMOOTH | the LED on the label switches the smoothing; the knob sets the smooth time 1 .. 1000 ms; the knob is dim while the LED is off |
| TIMING | SYNC (HZ / BPM / KEY) | Free (Hz), Tempo (BPM), Key follow; the tempo variants TRIP and DOT are LED switches in the RATE block |
| | MODE | Retrigger, Free-run, Envelope, Sustain envelope, Loop at point, Loop and hold |
| | PHASE | 0 .. 360 degrees |
| | DELAY | 0 .. 4000 ms |
| MOTION | DIRECTION | Forward, Reverse, Ping pong |
| | SWING | 0 .. 100 percent |
| | STEREO | -180 .. +180 degrees |
| | MONO | LED switch |

**BPM mode.** The RATE knob is replaced by the **DIVISION** stepper (13 choices from Freeze and 32 bars down to 1/64 note) with the LED switches **TRIP** and **DOT** under it.

**KEY mode.** The rate follows the note you play. The block is named "RATE - FOLLOWS THE KEY" and holds **TRANSPOSE** (-60 .. +36 semitones, default -12) and **TUNE** (-100 .. +100 cents).

**Random LFOs (R1 - R4).** Style: PERLIN, S & H (sample and hold), SINE INT, LORENZ, ROSSLER. The display is the trace of the output. The RANDOM block holds the RATE knob (0.01 .. 200 Hz, default 2), the HZ / BPM / KEY list, the STEREO LED switch and the trigger MODE (a list of two: Retrigger, Free-run). Random LFOs have no EDIT button.

## The drawn-shape editor

The **EDIT** button opens the editor over the current view; **BACK** returns. Pressing EDIT on a built-in shape converts it into editable points, and the LFO shape becomes DRAWN. You can switch back to any factory shape with the shape picker.

The canvas shows between 2 and 128 points; the top right shows the count (for example "9 / 128 POINTS"). The top left shows a status message for about three and a half seconds when a shape is saved, loaded or copied.

**Top bar:** BACK; the seven tools **POINT**, **FLAT**, **RAMP+**, **RAMP-**, **SELECT**, **SOFT** and **BEND**; **SHAPES**; **MORE**; **UNDO** (up to 32 steps) and **REDO**; **DELETE** (the selected inner points); **MOD** (point modulation, when a point is selected).

Each tool gives a different touch gesture. Every touch is one undo step. Summary:
- **POINT:** tap empty ground to add a point (snapped to the grid with SNAP on) and drag it; end points move only vertically; the round handle of a segment bends its curve (-20 to +20); a double tap on an inner point deletes it.
- **FLAT, RAMP+, RAMP-:** a touch on a grid cell draws a horizontal segment, a rising ramp or a falling ramp in that column; dragging across columns repeats it.
- **SELECT:** drag to select the points in a rectangle; a drag on a selected point moves the whole selection.
- **SOFT:** dragging a point moves the others with a falloff; with nothing selected, the points within 25 percent of the cycle follow.
- **BEND:** dragging a curve handle bends all bendable curves by the same amount.

**Right column.** SELECTED POINT (Q 1 - 4): with one point, POINT, X (time 0.00 .. 1.00, not on the end points), Y (level 0.00 .. 1.00) and CURVE (-20 .. +20); with several, the selection count, the centre X and Y, and SCALE. GRID (X and Y divisions, 2 .. 32, default 8; SNAP). TRIGGER (MODE, PHASE, BEND ALL). LOOP and SMOOTH are LED switches. The grid is saved with the shape.

**The START / LOOP marker.** A vertical line with a handle marks the phase position; it is bound to the PHASE parameter. Its label depends on the trigger mode: START in Retrigger and Envelope, LOOP in the Sustain envelope, Loop at point and Loop and hold modes, and a dimmed marker with the hint "FREE-RUN: PHASE SHIFTS THE CYCLE" in Free-run.

**Point modulation (MOD).** With points selected, MOD opens a page with BACK, MODULATE (TIME, LEVEL or CURVE), AMOUNT (-100 .. +100 percent), REMOVE, and the source board of the 57 sources.

**SHAPES and MORE.** SHAPES opens the factory shapes, your saved shapes, and the save, replace, rename and delete actions. MORE opens EDIT actions (select all, flip, shift, reset curves), GRID actions (quick grids, halve, double) and COPY actions (to another LFO, an oscillator cycle to the LFO, the shape to an oscillator as a single-frame WAV).

**To confirm on the device (chapter 11):** the editor gestures and menus described in this section, the Q-Link layout of the editor on the XL and Key 61, saved shape files (their location and format), and the point modulation.
