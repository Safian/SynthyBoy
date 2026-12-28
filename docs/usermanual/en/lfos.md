# LFOs and the drawn-shape editor

A low-frequency oscillator (LFO) repeats a movement. Route it to level for a pulse, pitch for vibrato or filter cutoff for a sweep. Each of the four random LFOs also provides a [Y source](modulation.md#sources-69).

Open **LFO** for LFO 1–8 or **LFO 9** for LFO 9–10 and RND 1–4. The compact [Play](play-and-macros.md) panel has a separate selector.

![The LFO page](../../screens/lfo.jpg)

## Try a tempo-synced pulse

1. Load **Init**, open **LFO 1** and select **SINE** with **MODE → Retrigger**.
2. Select **TIMING → BPM** and **RATE → 1/8**. Open **TARGETS → ADD TARGET** and choose **Osc A → Osc A Level**.
3. Set the route to **−30% UNI**, then hold a note. Turn RATE to **1/16**.

**What you should hear** — On a quarter-note beat the volume dips twice per beat, then four times. Choose **SQUARE** to hear sharper steps. Turn on **SMOOTH** and raise the time to soften the transitions.

**Tip** — Retrigger starts the shape again on each note. Choose Free-run to keep the pulse moving between notes. Sync sets its speed.

## Waveform and timing

**Top bar:** the instance title, **WAVEFORM** dropdown (or **STYLE** for random LFOs) and **TARGETS** (the routes of this LFO). The **EDIT** button next to it swaps the controls around the curve for the editor controls; the curve itself is always directly editable.

**Display** (full width above the controls): one cycle of the shape with the phase marker and a cursor that runs with the sounding voice. A strip above the graph shows the delay and fade-in when set. With sync on KEY the display shows the shape at full height.

**WAVEFORM** (13 choices): SINE, TRI, SAW UP, SAW DN, SQUARE, PULSE (25 percent), STEP UP, STEP DN, RANDOM (random steps), EXP UP, EXP DN, HALF (half sine), DRAWN (your own shape).

**SONG SYNC** in MOTION works in Free-run mode with Hz or tempo timing. With it on, the phase follows the song position while the song plays, so the song sounds the same each time. With it off the LFO runs on its own clock.

## Blocks

**Control reference** · [LFO](../controls/lfo.md) · [Random LFO](../controls/rnd.md)

| Block | Control | Range and default |
| :--- | :--- | :--- |
| RATE | RATE | 0.01 .. 200 Hz, default 2 |
| | FADE IN (rise time) | 0 .. 8000 ms to reach full modulation depth |
| | SMOOTH | the SMOOTH label beside the knob is the smoothing switch (green while on); the knob sets the smooth time 1 .. 1000 ms and is dim while the switch is off. Look for SMOOTH at the bottom right. |
| TIMING | SYNC (HZ / BPM / DOTTED / TRIPLET / KEY) | Free (Hz), Tempo (BPM), dotted tempo, triplet tempo, Key follow |
| | MODE | radio column beside TIMING: Retrigger, Free-run, Envelope, Sustain envelope, Loop at point, Loop + hold |
| | PHASE | 0 .. 360 degrees |
| | DELAY | 0 .. 4000 ms |
| MOTION | DIRECTION | radio column: Forward, Reverse, Ping pong; SWING and STEREO stand to its right |
| | SWING | 0 .. 100 percent; dimmed for Square, Pulse 25%, Steps Up and Steps Down, whose equal steps it does not move |
| | STEREO | -180 .. +180 degrees |
| | SONG SYNC | LED switch; ties the phase to the song position, available in Free-run mode except with KEY timing |
| | MONO | LED switch; shares envelope/loop motion between voices, available in Envelope, Sustain envelope, Loop at point and Loop + hold modes |

- **BPM mode:** **RATE** steps through 13 note values, from Freeze and 32 bars down to 1/64. The BPM, DOTTED and TRIPLET rows of the TIMING radio pick the straight, dotted and triplet variants. The value marks dotted lengths with D and triplets with T; Freeze has no suffix. The RATE dial on [Play](play-and-macros.md) sets the same value.
- **KEY mode:** the rate follows the note you play. The block is named "RATE - FOLLOWS THE KEY" and holds **TRANSPOSE** (-60 .. +36 semitones, default -12) and **TUNE** (-100 .. +100 cents).

## Random LFOs

Choose **STYLE** from PERLIN, S & H (sample and hold), SINE INT, LORENZ and ROSSLER. For stepped variation, try **S & H** on Filter 1 Cutoff at a small depth. Switch to **PERLIN** to hear a smoother drift. The display is the trace of the output. Beside it stand TIMING (HZ, BPM, DOTTED, TRIPLET, KEY), the trigger MODE (Retrigger or Free-run), VOICES (PER VOICE: every voice moves on its own; STEREO: the right channel moves on its own too; MONO: one movement for all voices), RATE (0.01 .. 200 Hz, default 2) and SMOOTH. Random LFOs have no EDIT button.

![The random LFO page](../../screens/rnd.jpg)

## The drawn-shape editor

**Control reference** · [LFO Shape Editor](../controls/lfo-shape-editor.md) · [LFO Point Modulation](../controls/lfo-point-modulation.md)

![The shape editor](../../screens/lfo_shape_editor.jpg)

Touch the curve to edit it with POINT. Tap **EDIT** to show the tools and **PLAY** to return to the LFO controls. Leaving the tab also closes the editor. **SMOOTH** smooths the drawn curve. Editing a built-in waveform converts it to DRAWN points. Pick a factory waveform to switch back.

The canvas holds 2 to 128 points; its bottom right corner shows the count (for example "9 / 128 POINTS"). The bottom left corner shows a status message when a shape is saved, loaded or copied.

**Top bar:** PLAY; the seven tools **POINT**, **FLAT**, **RAMP+**, **RAMP-**, **SELECT**, **SOFT** and **BEND**; **SHAPES**; **MORE**; **UNDO** (up to 32 steps) and **REDO**; the **trash** (deletes the selected inner points).

Each tool gives a different touch gesture, and every touch is one undo step:

- **POINT:** tap empty ground to add a point (snapped to the grid with SNAP on) and drag it. End points move only vertically; the round handle of a segment bends its curve (-20 to +20); a double tap on an inner point deletes it.
- **FLAT, RAMP+, RAMP-:** a touch on a grid cell draws a horizontal segment, a rising ramp or a falling ramp in that column; dragging across columns repeats it.
- **SELECT:** drag to select the points in a rectangle; a drag on a selected point moves the whole selection.
- **SOFT:** dragging a point moves the others with a falloff; with nothing selected, the points within 25 percent of the cycle follow.
- **BEND:** dragging a curve handle bends all bendable curves by the same amount.

### Editor controls

- SELECTED POINT, under the curve: with one point, POINT, TIME (0.00 .. 1.00, not on the end points), LEVEL (0.00 .. 1.00) and CURVE (-20 .. +20); with several, the selection count, the centre TIME and LEVEL, and SCALE.
- To the right of the curve: MODE, the trigger mode as a radio column (Retrigger, Free-run, Envelope, Sustain env, Loop at point, Loop + hold) with PHASE and BEND under it.
- Outer column: GRID (X and Y divisions, 2 .. 32, default 8, and SNAP) and CURVE (SMOOTH, and LOOP HERE, which puts the loop point on the selected point). The grid is an editor view setting; the GRID FOLLOWS THE POINTS action infers a suitable grid from the shape.
- KEEP LEVELS EQUAL: ENDS connects the start and end levels; LOOP connects the loop-boundary levels.

**START / LOOP marker.** A vertical line with a handle marks the phase position and is bound to PHASE. Its label depends on the trigger mode: START in Retrigger and Envelope, LOOP in Sustain envelope, Loop at point and Loop + hold, and a dimmed marker with the hint "FREE-RUN: PHASE SHIFTS THE CYCLE" in Free-run.

**Point modulation.** Select one or more points. The column to the right of the curve changes from MODE to MODULATE. Clear the selection to return to MODE.

1. Choose TIME, LEVEL or CURVE under MODULATE.
2. Choose a SOURCE. This enables AMOUNT and the trash beside it.
3. Open AMOUNT, drag the fader to set the depth (−100% to +100%), then close the fader to apply the change. Check the value on the panel.
4. Set OFFSET (−150% to +150%) for a fixed shift on top of the source. To let a source move the point to both sides, set it to minus half of AMOUNT.

Choose NONE or tap the trash to clear only the selected modulation type. The other two assignments stay in place.

![Point 2 selected with LEVEL as the modulation target in the panel beside the curve](../../screens/lfo_point_modulation.jpg)

### Shapes and copy tools

- SHAPES opens the factory shapes, your saved shapes, and the save, replace, rename and delete actions in the list popup. A long list has pages. Saving under a name that exists asks on the keyboard: press OK again to replace the shape.
- MORE opens EDIT actions (select all, flip, shift, reset curves), GRID actions (quick grids, halve, double) and COPY actions (to another LFO, an oscillator A–D cycle to the LFO, the shape to oscillator A–D as a single-frame WAV).

### Exchange notes with MPC clips

These commands need the optional [Clip Bridge](https://github.com/stampman3000-jpg/mpc-clip-bridge) running on supported firmware. SynthyBoy does not install it. Keep the track order and clip selection fixed until the operation finishes. A last-second track reorder can redirect a write.

**Turn a clip into an LFO**

1. Select the MPC clip and choose **MORE → COPY → SELECTED MPC CLIP TO SHAPE**. This command requires bridge protocol 2.
2. Set RATE in BPM mode to the clip length. One LFO cycle covers the clip.
3. Compare the new shape with the rhythm of the clip. **UNDO** restores the previous shape. The original notes stay intact.

The shape follows note starts, durations and velocities. Overlapping notes use the highest active velocity. Pitch and intermediate probabilities are ignored, and notes with zero probability are skipped. A missing bridge, a changed selection, preset or editor, or an incomplete or overly dense clip leaves the shape unchanged.

**Append a preset pattern to a clip**

1. Choose an existing clip. **MORE → COPY → PRESET NOTES TO MPC CLIP** appears only for a preset with stored notes. It copies their original pitches, timing and velocities. The live arpeggiator and LFO shape do not affect the copy.
2. Check the preview's track, row and note count. Notes must fit the current loop. Confirm **APPEND** to add the pattern in one MPC Undo step. The clip keeps its earlier notes and length.
3. If confirmation fails, inspect the clip before trying again. SynthyBoy checks for the new notes and never retries automatically.

Cancelling a preview invalidates its confirmation. Changing the clip, selection, project or source, or closing the instance, can stop a pending write before it is sent. Once sent, check the destination before using MPC Undo.

## Related

[LFO targets](modulation.md#making-a-route) · [Envelopes](envelopes.md) · [Modulation](modulation.md) · [User manual](../README.md)
