# Oscillators: Osc A to D, the types, Sub and Noise

Chapter 5.3, 5.4 and 5.5 of the [user guide](../SynthyBoy-MPC-User-Guide.md). The four oscillators are identical; Sub is one of their types, not a separate tab.

## Osc A to D

Osc A, Osc B, Osc C and Osc D are the parameter Osc 1 to Osc 4. Each page edits one oscillator. An oscillator is one of **six types**, chosen in the header TYPE selector:

| Header name | Type | Chapter |
| :--- | :--- | :--- |
| WAVE | Wavetable | below |
| MULTI | Multisample instrument | below |
| SAMPLE | Sample | below |
| GRAIN | Granular | below |
| SPEC | Spectral | below |
| SUB | Sub (a built-in waveform) | the Sub type below |

Every setting of an oscillator is on its page or on one of its detail pages, and the Q-Links reach the main ones.

**Header** (left to right): the name, the power button (Osc N On), the type selector, the source selector, OPTIONS, DETAIL (UNISON on GRAIN) and the route button.

**Power.** An oscillator that is off shows the picture of its current content dimmed, with a small **OFF** tag in the corner. The display is never empty.

**Source selector.**
- WAVE: the built-in wavetables (Sine, Saw, Square, Triangle, Pulse 25%, Saw to Square, Sine to Saw, Harmonic Series, Odd Harmonics, Formant Sweep, FM Sweep, PWM Sweep, Bell Partials, Preset table, Saw Down), or the title of a table from a file. Tapping the field opens the **wavetable browser**: categories, their tables, and the current one marked. A tap loads a table and you hear it at once while the popup stays open. Turning the assigned Q-Link steps the built-in tables; for a file table it steps through the tables of its category.
- The other types: the loaded file or instrument. Tapping the field opens the **content browser** (below).
- To add your own wavetables, copy WAV files into `SynthyBoy/Wavetables/<Category>/` on the SD card, a USB drive or the plugin's Content folder (see [factory-content.md](../factory-content.md)).

**PAN** (-100 .. 100 percent, default 0) and **LEVEL** (0 .. 100 percent, default 50) are read-only dials on this page; they are edited in the Mixer.

**Route.** The route button sets Osc N Destination: F1 (Filter 1), F2 (Filter 2), F12 (Filter 1+2), M (Effects), DIR (Direct Out), BAL (Filter blend) or OFF (None). Default F1. Tapping it opens the list.

**Display.** One cycle of what the oscillator produces now, including warp and unison. A multi-frame wavetable has a toggle in the bottom-right corner that switches between **2D** (one cycle) and **STACK** (the frames layered with a vertical offset). The unison voices are thin lines around the main curve. Sample, grain and spectral oscillators draw their own picture: the sample with its region and loop, the grains as bars, the spectrum.

**Left column: LEVEL, PAN and TUNE.** Under TUNE stand:
- OCT: whole octaves, -4 .. +4.
- SEM: semitones, -11 .. +11; the transpose is 12 x OCT + SEM, limited to +-48.
- FIN: fine tuning, -100 .. +100 cents.
- CRS: coarse, -48 .. +48 semitones.

**Right column.** At the top stands the position dial: FRAME for wavetables, TIMBRE for MULTI, SCAN for SAMPLE and GRAIN, POSITION for SPEC. Under it stand **MAP** (wavetable only) and **TRACK** (a LED switch, default on; off means the oscillator does not follow the keyboard). Below them stand the page buttons of the type (ENV, REGION, SLICE, FILTER, SCAN, GRAIN, WINDOW) and their controls. OPTIONS and DETAIL are in the header.

**Bottom row:** UNISON, PHASE, WARP 1, WARP 2.
- **UNISON** holds VOICES (1 .. 16, a list), DETUNE (0 .. 100 percent, default 25) and BLEND (0 .. 100 percent, default 80). More voices make a wider, thicker sound. **How many voices you really get depends on the device (chapter 7.3).**
- **PHASE** holds PHASE and RAND (wavetable), PHASE (sample, spectral) or RAND (multisample).
- **WARP 1** and **WARP 2** each hold an amount (0 .. 100 percent, default 50), a type (99 types; "None" is off and the block is drawn dim; a tap on the name opens the list) and a PHASE knob (0 .. 360 degrees, default 180) of that warp. Two warps in a row give far more shapes than one.

**Unison page** (DETAIL in the header). UNISON: MODE (Linear, Super, Exp, Inv, Random), STACK (Unison, Center Drop 12, Center Drop 24, Octaves, Two Octaves, Power Chord, Two Power Chords, Major Chord, Minor Chord, Harmonic Series, Odd Harmonics), WIDTH (0 .. 100 percent) and RANGE (0 .. 48 semitones, default 2). VOICE SPREAD: WT POS, WARP 1 and WARP 2, each -100 .. +100 percent (how much these differ from voice to voice). For SAMPLE, GRAIN and SPEC the page also has START and SPAN.

**Modulation of a control.** A long press (0.6 seconds) on a knob or number field opens its modulation page (chapter 6).

**Q groups of the page** (in reading order, up to four controls each): Basic (type, source, position), the bottom blocks (UNISON, WARP, PHASE; for multisample also Velocity; for granular GRAIN, PLAYBACK, Velocity, Random).

## The types

**WAVE (wavetable).** The right column has FRAME and MAP. MAP opens the FRAME MAP page: the FRAME REMAP block (REMAP switch, CURVE 1 .. 4, RISE and FALL in ms) and the SPECTRAL MORPH block (TYPE: None, Vocode, Formant Scale, Harmonic Stretch, Inharmonic Stretch, Smear, Random Amplitudes, Low Pass, High Pass, Phase Disperse, Shepard Tone, Time Skew; AMOUNT; SPREAD). The remap changes how the frame position runs through the table; the morph reshapes the harmonics of every frame.

**MULTI (multisample instrument).** The source is an instrument file (SFZ, or a WAV that becomes one zone). With no file loaded the display shows NO SAMPLE and a **LOAD INSTRUMENT** button. The right column has TIMBRE (-100 .. +100 percent), TRACK, **ENV** (the multisample envelope page: DELAY, ATTACK, HOLD, DECAY, SUSTAIN, RELEASE and the OVERRIDE switch, which lets this envelope replace the instrument's own), **OVERRIDE** and **VEL TRACK** (0 .. 100).

**SAMPLE (one sample).** The display shows the sample with the START and END marks of the region. The right column has SCAN, TRACK, **REGION** (SAMPLE REGION page) and **SLICE** (SAMPLE SLICES AND SCAN page). With no file loaded a **LOAD SAMPLE** button opens the content browser.
- *SAMPLE REGION*: REGION (START, END, ROOT note, KEY TRACK), LOOP (MODE: One-shot, Forward loop, Reverse loop, Forward/reverse loop, Tailed; loop START, END and XFADE while a loop mode is on), LOOP OPTIONS (RELATIVE, LINK, EXIT) and EDIT (FADE edges None to 128 ms, NORMALIZE, REVERSE).
- *SAMPLE SLICES AND SCAN*: SLICE (MODE Off, Auto, Manual; THRESHOLD in Auto; slice select in Manual), PLAYBACK (play the slice to the end or the single slice; the slice ROOT), SCAN (RANGE +-100, +-200, +-400, +-800 percent, and REVERSE) and TEMPO (LOCK to tempo, TO BPM, and BEATS).

**GRAIN (granular).** The source is a sample played as a cloud of short grains; a frame on the display marks where the grains read. The right column has SCAN, TRACK, **GRAIN** (GRAIN ENGINE page), WINDOW, VOICES, LOOP and the spread dials LEN RAND, PAN RAND and LVL RAND. The bottom row holds GRAIN (DENS, LENGTH), RANDOM (OFFSET, DIR), the WARP type and PITCH (0 .. 24 semitones). With no file loaded a **LOAD SAMPLE** button opens the content browser.
- *GRAIN ENGINE*: DENSITY (MODE Free, BPM Sync, Grains), LENGTH (MODE Free, BPM Sync, Percent), SPAWN (PATTERN Together, Even, Exp, Random; MAX grains; JUMP; REVERSE), RANDOM WARP (WARP 1 and WARP 2 random amount per grain), POSITION (MANUAL, KEY TRACK, XFADE) and Y AXIS.

**SPEC (spectral).** The oscillator plays the spectrum of a sample or table and lets you filter and scan it. The display is the spectrum. The right column has POSITION, TRACK, **FILTER** (SPECTRAL FILTER page) and **SCAN** (SPECTRAL SCAN page). With no file loaded a **LOAD SAMPLE** button opens the content browser.
- *SPECTRAL FILTER*: BAND (LOW and HIGH edge in Hz, SMOOTH edges, AFTER WARP), FILTER (CUT, MIX, SHIFT in Hz) and FILTER FROM WAVETABLE (the WAVETABLE switch, TABLE and FRAME).
- *SPECTRAL SCAN*: SCAN (MANUAL position, KEY TRACK, PHASE LOCK, TRANSIENTS), SPECTRAL MORPH (TYPE, AMOUNT, SPREAD) and Y AXIS (None, Level, Warp, Warp 2, Spec Flt Cutoff, Spec Flt Wet/Dry, Freq Lo, Freq Hi).

**The content browser.** The source of MULTI, SAMPLE, GRAIN and SPEC is a file. It opens as a popup drawer: the back arrow goes one folder up; folders, then files, sorted by name. The roots are SD CARD, USB drives and PLUGIN CONTENT. It opens in the folder of the file loaded last. Only WAV and SFZ files are offered. An SFZ instrument must lie in its own folder with its samples below it. A tap on a file loads it at once and keeps the popup open. "LOAD FAILED" stays for four seconds if loading fails.

## Sub (the SUB type)

Any of the four oscillators can be switched to **SUB** in its header TYPE selector. There is no separate Sub tab. The type plays one of six built-in waveforms: Sine, Rounded Rect, Triangle, Saw, Square and Pulse.

- **Header:** the power switch, TYPE (Sub), **SOURCE** (the six waveforms; the choice is stored in Osc N Frame at 0, 20 .. 100 percent), **OPTIONS** and the route button. There is no DETAIL.
- **Display:** one cycle of the selected waveform.
- **Left column:** read-only LEVEL and PAN. Under TUNE, OCT, SEM, FIN and CRS are active.
- **Right column:** the position dial is not shown for Sub. MAP and TRACK: to confirm on the device (chapter 11).
- **Bottom row:** **MONO** (Osc N Lowest Note Only: the oscillator plays only the lowest held note) in the place of UNISON, and PHASE. RAND and the WARP blocks are not available for Sub.
- Key Zone and Velocity Zone do not apply to Sub.
- The Q groups of the Sub page: to confirm on the device (chapter 11).

## Noise

The noise generator. Header: the power button (Noise On), the **SOUND** stepper (White Noise, Pink Noise, Brown Noise, Geiger, Tape Hiss, Vinyl Clicks, Digital Hash, Velvet Noise, Atmosphere), **FILTER** (-100 .. +100 percent), **PAN**, **LEVEL** (0 .. 100 percent, default 25) and the route button. The display draws the colour of the noise, faint while the noise is off.

- **TUNE:** PITCH (-48 .. +48 semitones) and FINE (-100 .. +100 cents), and **KEY TRACK** (LED switch).
- **Two different steppers.** The header **SOUND** stepper chooses which of the nine noise sources the generator plays. The **KIND** stepper in the bottom block (Noise / Sample) chooses whether the source is that generated noise or a sample file from the plugin's content. With KIND = Sample and no sample file loaded, the generated noise plays instead: to confirm on the device (chapter 11).
- **Layouts:**
  - With **KIND = Noise**, the display spans the full width; under it, **TUNE** (PITCH, FINE, KEY TRACK) and **NOISE** (KIND, STEREO 0 .. 100 percent, and the ENV 1 switch).
  - With **KIND = Sample**, the display is on the left with the TUNE column beside it; the bottom row holds **SOURCE** (KIND, START = Noise Phase 0 .. 100 percent, STEREO, ENV 1) and **PLAYBACK** (RANDOM, LOOP, BOUNCE).

## Options page (OPTIONS in the header)

The page has no display: six blocks, each a Q group of four.

- **OSCILLATOR:** ENV 1 (Env 1 shapes this oscillator) and SMOOTH (smooth interpolation).
- **PITCH:** MODE (Semitones, Harmonics, Ratio, Step), BEND (follows the pitch bend, LED switch) and, while TRACK is off, **FIXED PITCH** (the MIDI note the oscillator plays whatever key you press; 0 is C3).
- **TRANSPOSE SNAP:** twelve note cells (C to B). Tap a cell to allow or forbid that note; the nearest allowed note wins, a tie goes down, and with no cell lit the snap is off. SNAP NOTE snaps the whole played note instead of the transpose alone.
- **PHASE:** MEMORY (All Voices: PHASE and RAND for every note, the default; Contiguous: a note continues with the phases the previous note has now; Per Voice: each note starts with the phases captured from the previous note), LEGATO (a legato note takes the previous note's phases; the same switch as PHASE LEG on the Master page) and RATIO source (Base note, Osc 1, Osc 2, Osc 3, Osc 4).
- **KEY ZONE:** LOW and HIGH note, **FOLD** (a note outside the zone plays as the note an octave or more away that lies inside; a zone narrower than an octave stays silent) and **WARP** (outside its zone the oscillator still runs as the source of the other oscillators' warps, but is not heard).
- **VELOCITY ZONE:** LOW and HIGH velocity and OVERRIDE.
- **UNISON SHAPE:** CURVE (detune curve), SHAPE (blend shape), VOICE LAW (Equal power or Fixed gain) and STACK repeat (1x, 2x, 3x).

Controls that do not apply in the current state are hidden (FIXED PITCH while TRACK is on, for example).
