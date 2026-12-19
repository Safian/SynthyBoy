# Oscillators: Osc A to D, Sub and Noise

Four identical oscillators (Osc A to D; Osc 1 to Osc 4 in host automation lists) and a noise generator make the raw sound. Each oscillator is one of six types, and Sub is one of those types, not a separate tab. For gestures and Q-Links, see [Controls](controls.md).

![Oscillator, wavetable type](../../screens/osc.jpg)

## Osc A to D

The Osc B and C reference photos show a powered-off Wavetable oscillator. Enable the oscillator to edit its dimmed controls. Controls vary with the active type and mode.

**Control reference** · [Oscillator](../controls/osc.md)

The header has a single picker for the oscillator type and its sound. It opens near the current source. Use the back arrow to go up to the type list, then choose a type and a wavetable, file, instrument or built-in waveform.

| Header name | Type | Details |
| :--- | :--- | :--- |
| WAVE | Wavetable | [WAVE](#wave-wavetable) |
| MULTI | Multisample instrument | [MULTI](#multi-multisample-instrument) |
| SAMPLE | Sample | [SAMPLE](#sample-one-sample) |
| GRAIN | Granular | [GRAIN](#grain-granular) |
| SPEC | Spectral | [SPEC](#spec-spectral) |
| SUB | Built-in waveform | [Sub](#sub-the-sub-type) |

The header shows the oscillator name, power, source selector, SETUP and route. An oscillator that is off keeps showing a dimmed picture of its content.

- **Source selector.**
  - WAVE: a built-in wavetable (Sine, Saw, Square, Triangle, Pulse 25%, Saw to Square, Sine to Saw, Harmonic Series, Odd Harmonics, Formant Sweep, FM Sweep, PWM Sweep, Bell Partials, Preset table, Saw Down) or the title of a table from a file. Tap the field to open the **wavetable browser** (categories, their tables, the current one marked); a tap on a table loads it and closes the picker. The assigned Q-Link steps through the built-in tables, or through the tables of the category for a file table.
  - Other types: the loaded file or instrument. Tap the field to open the [content browser](#the-content-browser).
  - To add your own wavetables, copy WAV files into `SynthyBoy/Wavetables/<Category>/` on the SD card, a USB drive or the plugin's content folder (see [Factory content](../factory-content.md)).
- **Route.** Chooses where the oscillator goes: F1 (Filter 1, the default), F2 (Filter 2), F12 (Filter 1+2), M (Effects), DIR (Direct Out), BAL (Filter blend) or OFF (None). Tap to open the list.

**Left column.** The display shows one cycle of what the oscillator produces now, including warp and unison (unison voices are thin lines around the main curve). A multi-frame wavetable has a toggle in the bottom-right corner with a centre divider: a single wave on the left for **2D** (one cycle) and three waves on the right for **STACK** (the frames layered with a vertical offset). The highlighted side is active. Sample, grain and spectral oscillators draw their own picture: the sample with its region and loop, the grains as bars, the spectrum.

The waveform remains visible on the MPC touchscreen when the display dims, inside the same graph frame.

**Known issue in the MPC Remote Screen Viewer.** The oscillator waveform can be blank in the remote view. If your Key 61 has SSH access, the separate [local browser view](../../../tools/mpc-device/README.md#key-61-live-browser-view) also shows the waveform.

**Middle column.** LEVEL (0 .. 100 percent, default 50) and PAN (-100 .. +100 percent, default 0) are shown here but edited in the [Mixer](mixer.md). Each TUNE field shows its name and value together, separated by a vertical line:

| Control | Range |
| :--- | :--- |
| OCT | -4 .. +4 octaves |
| SEM | -11 .. +11 semitones (transpose = 12 x OCT + SEM, limited to +-48) |
| FIN | -100 .. +100 cents |
| CRS | -48 .. +48 semitones |

**Right column.** The position dial is FRAME for wavetables, TIMBRE for MULTI, SCAN for SAMPLE and GRAIN, and POSITION for SPEC. Under it: **MAP** (wavetable only), **TRACK** (LED switch, default on; off means the oscillator does not follow the keyboard) and the page buttons of the type (ENV, REGION, SLICE, FILTER, SCAN, GRAIN, WINDOW).

**Bottom row.**

| Block | Controls |
| :--- | :--- |
| UNISON | VOICES (tap the field in the upper-right corner to choose a whole number from 1 to 16), DETUNE (0 .. 100 percent, default 25), BLEND (0 .. 100 percent, default 80). More voices give a wider, thicker sound; the number you really get depends on the device (see [Quality and devices](../quality-and-devices.md)). |
| PHASE | PHASE and RAND (wavetable), PHASE (sample, spectral) or RAND (multisample). |
| WARP 1, WARP 2 | An amount (0 .. 100 percent, default 50), a type (99 types; "None" is off and the block is drawn dim; tap the name to open the list) and a PHASE knob (0 .. 360 degrees, default 180). Two warps in a row give far more shapes than one. |

## The types

### WAVE (wavetable)

**Control reference** · [Wavetable Frame Map](../controls/osc-map.md)

The right column has FRAME and MAP. MAP opens the FRAME MAP page. The waveform display stays where it is on the oscillator page, the remap curve window stands to its right and the controls below it:

- **Curve window:** the frame position that comes in (horizontal) against the frame that plays (vertical). The diagonal is the unchanged position; the selected curve is drawn over it while REMAP is on.

- **FRAME REMAP:** REMAP switch, four CURVE choices, and RISE and FALL in ms. The lit LED marks the selected curve. Frame remapping changes how the frame position runs through the table.
- **SPECTRAL MORPH:** TYPE (None, Vocode, Formant Scale, Harmonic Stretch, Inharmonic Stretch, Smear, Random Amplitudes, Low Pass, High Pass, Phase Disperse, Shepard Tone, Time Skew), AMOUNT and SPREAD. It reshapes the harmonics of every frame.

### MULTI (multisample instrument)

**Control reference** · [Multisample Envelope](../controls/osc-multi-env.md) · [Multisample root](../controls/osc-multi-root.md)

The source is an instrument file (SFZ, or a WAV that becomes one zone). SynthyBoy copies the instrument and its referenced samples to its user content library when you load it, so the project can still reopen after you remove the source drive. The library must travel with the project when you move it to another device. With no file loaded the display shows NO SAMPLE and a **LOAD INSTRUMENT** button. The right column has:

- TIMBRE (-100 .. +100 percent) and TRACK;
- **ENV**: the multisample envelope page (DELAY, ATTACK, HOLD, DECAY, SUSTAIN, RELEASE and the OVERRIDE switch, which lets this envelope replace the instrument's own);
- **OVERRIDE** and **VEL TRACK** (0 .. 100).

### SAMPLE (one sample)

**Control reference** · [Sample Region](../controls/osc-sample-region.md) · [Sample Slices and Scan](../controls/osc-sample-slice.md) · [Sample root](../controls/osc-sample-root.md)

The display shows the sample with the START and END marks of the region. The right column has SCAN, TRACK, **REGION** and **SLICE**. With no file loaded a **LOAD SAMPLE** button opens the content browser.

- **SAMPLE REGION:** REGION (START, END, ROOT note, KEY TRACK); LOOP (MODE: One-shot, Forward loop, Reverse loop, Forward/reverse loop, Tailed; loop START, END and XFADE while a loop mode is on); LOOP OPTIONS (RELATIVE, EXIT); EDIT (FADE edges None to 128 ms, NORMALIZE, REVERSE).
- **SAMPLE SLICES AND SCAN:** header MODE buttons (Off, Auto, Manual); THRESHOLD in Auto, SLICE SELECT in Manual; PLAYBACK (buttons To End and One Slice; the slice ROOT); SCAN (RANGE LED radio choices ±100%, ±200%, ±400%, ±800%, and REVERSE); TEMPO (LOCK to tempo, TO BPM, BEATS).

### GRAIN (granular)

**Control reference** · [Grain Engine](../controls/osc-grain-engine.md) · [Grain Window](../controls/osc-grain-window.md) · [Granular root](../controls/osc-grain-root.md)

The source is a sample played as a cloud of short grains; a frame on the display marks where the grains read. The right column has SCAN, TRACK, **GRAIN**, WINDOW, VOICES, LOOP and the spread dials LEN RAND, PAN RAND and LVL RAND. The bottom row holds GRAIN (DENS, LENGTH), RANDOM (OFFSET, DIR), the WARP type and PITCH (0 .. 24 semitones). With no file loaded a **LOAD SAMPLE** button opens the content browser.

- **GRAIN WINDOW:** SHAPE selects the amplitude window that each grain follows. AMOUNT controls the selected shape and SKEW moves the shape toward one end. The RAND values vary amount and skew from grain to grain.
- **GRAIN ENGINE page:** DENSITY (MODE buttons Free, BPM, Grains); LENGTH (MODE buttons Free, BPM, Percent; choose DIVISION in BPM mode); SPAWN (PATTERN buttons Together, Even, Exp, Random; MAX grains; JUMP; REVERSE); RANDOM WARP (WARP 1 and WARP 2 random amount per grain); POSITION (MANUAL, KEY TRACK, XFADE); Y AXIS.

### SPEC (spectral)

**Control reference** · [Spectral Filter](../controls/osc-spec-filter.md) · [Spectral Scan](../controls/osc-spec-scan.md) · [Spectral root](../controls/osc-spectral-root.md)

The oscillator plays the spectrum of a sample or table and lets you filter and scan it. The display is the spectrum. The right column has POSITION, TRACK, **FILTER** and **SCAN**. With no file loaded a **LOAD SAMPLE** button opens the content browser.

- **SPECTRAL FILTER:** BAND (LOW and HIGH edge in Hz, SMOOTH edges, AFTER WARP); FILTER (CUT, MIX, SHIFT in Hz); FILTER FROM WAVETABLE (the WAVETABLE switch, TABLE and FRAME).
- **SPECTRAL SCAN:** SCAN (MANUAL position, KEY TRACK, PHASE LOCK, TRANSIENTS); SPECTRAL MORPH (TYPE, AMOUNT, SPREAD); Y AXIS (None, Level, Warp, Warp 2, Spec Flt Cutoff, Spec Flt Wet/Dry, Freq Lo, Freq Hi).

### The content browser

The source of MULTI, SAMPLE, GRAIN and SPEC is a file. The browser opens as a popup drawer: the back arrow goes one folder up; folders come first, then files, sorted by name. The roots are SD CARD, USB drives and PLUGIN CONTENT, and it opens in the folder of the file loaded last. Only WAV and SFZ files are offered; an SFZ instrument must lie in its own folder with its samples below it. A tap on a supported file loads it and closes the picker. If loading fails, "LOAD FAILED" stays for four seconds.

## Sub (the SUB type)

**Control reference** · [Sub oscillator type](../controls/sub.md)

![Osc with the SUB type](../../screens/sub.jpg)

Choose **SUB** in the source browser of any oscillator. It plays one of six built-in waveforms: Sine, Rounded Rect, Triangle, Saw, Square and Pulse.

- **Header** includes power, the source selector for the six waveforms, SETUP and route.
- **Display:** one cycle of the selected waveform.
- **Middle column:** LEVEL and PAN (read only); OCT, SEM, FIN and CRS under TUNE are active.
- **Right column:** no position dial.
- **Bottom row:** **MONO** (the oscillator plays only the lowest held note) takes the place of UNISON, next to PHASE. RAND and the WARP blocks are not available, and Key Zone and Velocity Zone do not apply.

## Noise

**Control reference** · [Noise](../controls/noise.md) · [Noise sample](../controls/noise-sample.md)

![The Noise page](../../screens/noise.jpg)

**Header:** power button, the **Noise** and **Sample** buttons (KIND), the **SOUND** selector and the route button. The display draws the colour of the noise, faint while the noise is off.

- **KIND** chooses whether the sound is the generated noise picked with SOUND, or a sample file from the plugin's content. In Sample mode the selector opens the content browser and shows the selected sample name (or `NO SAMPLE` until a sample is loaded), while KIND = Noise keeps the chosen generator sound. With no sample file loaded, the generated noise plays. SOUND offers White Noise, Pink Noise, Brown Noise, Geiger, Tape Hiss, Vinyl Clicks, Digital Hash, Velvet Noise and Atmosphere.
- **ENVELOPE:** the card in the right column chooses which envelope shapes the Noise volume: **OFF** (no envelope shapes the Noise; the voice still ends with ENV 1), **ENV 1**, **ENV 2**, **ENV 3** or **ENV 4**. A voice stays alive until the chosen envelope has finished its release. The choice acts when the Noise goes to Effects or Direct Out; when it goes through a filter, that filter's own ENV 1 switch decides. In Sample mode three LED buttons stand under the radio, **RANDOM** (a random start position for every note), **LOOP** (play the sample in a forward loop) and **BOUNCE** (loop back and forth; it takes over from LOOP). They are independent on/off switches, not a one-of-three selector.
- **OUTPUT:** LEVEL (0 .. 100 percent, default 25) and PAN.
- **TUNE:** **SEM** (-48 .. +48 semitones) and **FIN** (-100 .. +100 cents), and **KEY TRACK** under FIN (the pitch follows the played note; it matters for samples).
- **Bottom row, KIND = Noise:** **FILTER** (-100 .. +100 percent), **STEREO** (0 .. 100 percent) and **BLEND** (the Filter 1 / Filter 2 balance of the BAL route).
- **Bottom row, KIND = Sample:** **START** (0 .. 100 percent) and **BLEND**. A sample has no FILTER and no STEREO.

![The Noise page in Sample mode](../../screens/noise_sample.jpg)

## Setup

**Control reference** · [Oscillator Setup](../controls/osc-setup.md)

Open **SETUP** from the oscillator header for pitch, phase, zones, Transpose Snap and unison settings. Setup shows the controls that apply to the selected oscillator and its current settings. Tap **BACK** to return to the waveform.

- **Pitch** selects how Coarse is interpreted with the Semitones, Harmonics and Ratio buttons. Ratio mode can use the base note or another oscillator as its reference. **Bend** enables pitch bend. **Fixed Pitch** appears when the wavetable oscillator runs at a fixed note.
- **Phase** controls how a wavetable voice starts. **Memory** uses the All, Contig. and Per Voice buttons. **Legato** allows overlapping notes to inherit phase in All Voices mode. **Phase Leg** on the [Master page](master-and-voice.md) enables phase inheritance globally.
- **Oscillator** includes **Envelope** (a column of five options, Off and Env 1 to Env 4: the envelope that shapes the oscillator volume) and **Smooth** for interpolation between wavetable frames. The Sub type shows only **Envelope**.
- **Key & Velocity Zones** sets the low and high limits for incoming notes and velocities. The four limits are in one row, followed by the Fold and Warp switches. **Fold** brings out-of-range notes into the zone by octaves. **Warp** allows an out-of-range oscillator to keep acting as a warp source.
- **Transpose Snap** selects a scale or a custom set of notes. **Snap Note** applies the scale to the played note. Choose a **Root** in this mode for a preset scale. With Snap Note off, the scale applies to the transpose interval. The piano at the lower right shows which notes are in the scale. Tap a key to edit the set directly. Turn on **From hardware** to toggle notes with the MPC pads or keys routed to the SynthyBoy track. Every octave toggles the same note on the piano. The notes still play, and the mode turns off when you leave Setup or load a preset. Editing a preset scale changes it to **Custom**. Clearing all twelve keys turns snapping off.
- **Unison** groups detune mode, range and curve, interval stack and repeat count, width, blend shape and the LAW buttons Equal Power and Fixed Gain. The **Voice Spread** card appears when a spread control applies. Frame spread requires a multi-frame wavetable and at least two unison voices. Warp spread requires an active warp and at least three voices. Sample, Granular and Spectral show Start for playback randomization and add Span from two voices.

See also: [Mixer](mixer.md) · [Filters](filters.md) · [Modulation](modulation.md) · [User manual](../README.md)
