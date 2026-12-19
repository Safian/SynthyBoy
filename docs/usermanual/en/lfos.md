# LFOs and the drawn-shape editor

An LFO is a repeating shape that moves a value up and down. There are 10 shape LFOs and 4 random LFOs, 14 generators in all (each random generator also offers an independent Y modulation source) (see [Modulation](modulation.md)).

![The LFO page](../../screens/lfo.jpg)

The page shows one LFO. Use the native LFO function tabs to select LFO 1–8, or the LFO 9 function to reach LFO 9–10 and RND 1–4. The compact Play-page selector and the standalone page have their own selection.

**Top bar:** the instance title, **WAVEFORM** dropdown (or **STYLE** for random LFOs) and **TARGETS** (the routes of this LFO). The **EDIT** button next to it swaps the controls around the curve for the editor controls; the curve itself is always directly editable.

**Display** (full width above the controls): one cycle of the shape with the phase marker and a cursor that runs with the sounding voice. A strip above the graph shows delay and rise when set. With sync on KEY the display shows the shape at full height.

**WAVEFORM** (13 choices): SINE, TRI, SAW UP, SAW DN, SQUARE, PULSE (25 percent), STEP UP, STEP DN, RANDOM (random steps), EXP UP, EXP DN, HALF (half sine), DRAWN (your own shape).

The **HOST** LED switch in TIMING is available only in Free-run mode (and not with KEY sync). With HOST on, the LFO's phase follows the host's song position while the transport plays, so a song sounds the same each time. With HOST off the LFO runs freely on its own clock.

## Blocks

**Control reference** · [LFO](../controls/lfo.md) · [Random LFO](../controls/rnd.md)

| Block | Control | Range and default |
| :--- | :--- | :--- |
| RATE | RATE | 0.01 .. 200 Hz, default 2 |
| | RISE | fade-in 0 .. 8000 ms |
| | SMOOTH | the SMOOTH label beside the knob is the smoothing switch (green while on); the knob sets the smooth time 1 .. 1000 ms and is dim while the switch is off. It stands in the bottom row, centred in the right column |
| TIMING | SYNC (HZ / BPM / DOTTED / TRIPLET / KEY) | Free (Hz), Tempo (BPM), dotted tempo, triplet tempo, Key follow |
| | MODE | radio column beside TIMING: Retrigger, Free-run, Envelope, Sustain envelope, Loop at point, Loop and hold |
| | PHASE | 0 .. 360 degrees |
| | DELAY | 0 .. 4000 ms |
| MOTION | DIRECTION | radio column: Forward, Reverse, Ping pong; SWING and STEREO stand to its right |
| | SWING | 0 .. 100 percent |
| | STEREO | -180 .. +180 degrees |
| | MONO | LED switch; shares envelope/loop motion between voices, available in Envelope, Sustain envelope, Loop at point and Loop and hold modes |

- **BPM mode:** the RATE knob is replaced by the **DIVISION** selector (13 choices, from Freeze and 32 bars down to 1/64 note). The BPM, DOTTED and TRIPLET rows of the TIMING radio pick the straight, dotted and triplet variants. The division readout and its list mark dotted durations with D and triplets with T; Freeze has no suffix.
- **KEY mode:** the rate follows the note you play. The block is named "RATE - FOLLOWS THE KEY" and holds **TRANSPOSE** (-60 .. +36 semitones, default -12) and **TUNE** (-100 .. +100 cents).

**Random LFOs (R1 - R4).** STYLE: PERLIN, S & H (sample and hold), SINE INT, LORENZ, ROSSLER. The display is the trace of the output. The RANDOM block holds RATE (0.01 .. 200 Hz, default 2), the HZ / BPM / KEY list, the STEREO LED switch and the trigger MODE (Retrigger or Free-run). Random LFOs have no EDIT button.

![The random LFO page](../../screens/rnd.jpg)

## The drawn-shape editor

**Control reference** · [LFO Shape Editor](../controls/lfo-shape-editor.md) · [LFO Point Modulation](../controls/lfo-point-modulation.md)

![The shape editor](../../screens/lfo_shape_editor.jpg)

The curve of the LFO page is the editor canvas: touching it edits the shape with the POINT tool. **EDIT** in the top row shows the editor controls (the tools, SHAPES, MORE, UNDO, REDO, DELETE, GRID, TRIGGER, LOOP, SMOOTH, the CYCLE and LOOP links and the POINT, X, Y and CURVE fields); **PLAY** returns to the LFO controls. Leaving the tab shows the LFO controls again. In the editor the SMOOTH switch for the drawn curve is called **SHAPE SMOOTH**. Opening a built-in shape for editing converts it into editable points and the shape becomes DRAWN; you can switch back to any factory shape with the shape picker.

The canvas holds 2 to 128 points; the top right shows the count (for example "9 / 128 POINTS"). The top left shows a status message for about three and a half seconds when a shape is saved, loaded or copied.

**Top bar:** PLAY; the seven tools **POINT**, **FLAT**, **RAMP+**, **RAMP-**, **SELECT**, **SOFT** and **BEND**; **SHAPES**; **MORE**; **UNDO** (up to 32 steps) and **REDO**; **DELETE** (the selected inner points).

Each tool gives a different touch gesture, and every touch is one undo step:

- **POINT:** tap empty ground to add a point (snapped to the grid with SNAP on) and drag it. End points move only vertically; the round handle of a segment bends its curve (-20 to +20); a double tap on an inner point deletes it.
- **FLAT, RAMP+, RAMP-:** a touch on a grid cell draws a horizontal segment, a rising ramp or a falling ramp in that column; dragging across columns repeats it.
- **SELECT:** drag to select the points in a rectangle; a drag on a selected point moves the whole selection.
- **SOFT:** dragging a point moves the others with a falloff; with nothing selected, the points within 25 percent of the cycle follow.
- **BEND:** dragging a curve handle bends all bendable curves by the same amount.

**Right column.**

- SELECTED POINT: with one point, POINT, X (time 0.00 .. 1.00, not on the end points), Y (level 0.00 .. 1.00) and CURVE (-20 .. +20); with several, the selection count, the centre X and Y, and SCALE.
- The column has two columns. Right: GRID (X and Y divisions, 2 .. 32, default 8, stacked, then SNAP), under it the LOOP, SHAPE SMOOTH, CYCLE LINK and LOOP LINK switches. The grid is an editor view setting; the GRID FOLLOWS THE POINTS action infers a suitable grid from the shape.
- Left: TRIGGER, the trigger MODE as a radio column (Retrigger, Free-run, Envelope, Sustain envelope, Loop at point, Loop and hold) with PHASE and BEND ALL under it. CYCLE LINK connects the start and end levels; LOOP LINK connects the loop-boundary levels.

**START / LOOP marker.** A vertical line with a handle marks the phase position and is bound to PHASE. Its label depends on the trigger mode: START in Retrigger and Envelope, LOOP in Sustain envelope, Loop at point and Loop and hold, and a dimmed marker with the hint "FREE-RUN: PHASE SHIFTS THE CYCLE" in Free-run.

**Point modulation.** With points selected, the left column of the editor switches by itself from TRIGGER to MODULATION: MODULATE (TIME, LEVEL or CURVE), SOURCE (NONE or any of the 69 modulation sources), AMOUNT (-100 .. +100 percent) and REMOVE. Selecting NONE removes the assignment, without changing the other modulation types. With no point selected the column is TRIGGER again; its title names the selected point (or the number of selected points).

![The editor with a selected point: MODULATION in the left column](../../screens/lfo_point_modulation.jpg)

**SHAPES and MORE.**

- SHAPES opens the factory shapes, your saved shapes, and the save, replace, rename and delete actions.
- MORE opens EDIT actions (select all, flip, shift, reset curves), GRID actions (quick grids, halve, double) and COPY actions (to another LFO, an oscillator A–D cycle to the LFO, the shape to oscillator A–D as a single-frame WAV).

- **MORE → COPY → SELECTED MPC CLIP TO SHAPE** reads the selected native clip from the optional [Clip Bridge](https://github.com/stampman3000-jpg/mpc-clip-bridge). It makes a drawn LFO shape from note starts, durations and velocities (the highest active velocity wins). The clip is not modified. Pitch and intermediate probability values are not encoded; notes with zero probability are skipped. One shape cycle covers one clip; choose the LFO's BPM division to match the clip's length. Dense or incomplete clips are rejected rather than truncated. The existing shape undo restores the previous curve. This operation requires an already running protocol-2 bridge on a supported firmware; absent bridge, selection changes or preset/editor changes leave the shape alone. No add-in is installed by SynthyBoy.
- **MORE → COPY → PRESET NOTES TO MPC CLIP** appears when the current preset contains a stored clip note pattern. It transfers the original stored pitch, timing and velocity into the selected existing native MPC clip, not the live arpeggiator or the LFO. A preview checks the clip length and selection; the confirmation names the target track and row and note count. Confirm APPEND for an additive native Undo step. Notes outside the current loop are rejected; nothing is cleared or resized. A changed epoch, revision, selection, clip length or count cancels the write before dispatch. The bridge epoch guard protects the project during mutation; the worker reads the destination back to confirm the requested notes, and no automatic retry follows an unconfirmed write. Cancelling a preview invalidates its ticket, even if the preview is still running. A source state change or instance close invalidates pending confirmation and cancels a confirmed write that has not yet been dispatched. A same-project track reorder between the final check and the bridge command is not guarded atomically by the upstream protocol.

See also: [Envelopes](envelopes.md) · [Modulation](modulation.md) · [User manual](../README.md)
