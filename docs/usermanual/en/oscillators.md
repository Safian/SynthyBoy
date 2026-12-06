# Oscillators: Osc A to D, Sub and Noise

Four identical oscillators (Osc A to D; Osc 1 to Osc 4 in host automation lists) and a noise generator make the raw sound. Each oscillator is one of six types, and Sub is one of those types, not a separate tab. For gestures and Q-Links, see [Controls](controls.md).

![Osc A, wavetable type](../../screens/osc_a.jpg)

## Osc A to D

<!-- numbered-control-links -->

**Control reference** · [Osc A](../controls/osc-a.md) · [Osc B](../controls/osc-b.md) · [Osc C](../controls/osc-c.md) · [Osc D](../controls/osc-d.md) · [Oscillator Unison Detail](../controls/osc-detail.md)

<!-- /numbered-control-links -->

The TYPE selector in the header chooses what the oscillator is:

| Header name | Type | Details |
| :--- | :--- | :--- |
| WAVE | Wavetable | [WAVE](#wave-wavetable) |
| MULTI | Multisample instrument | [MULTI](#multi-multisample-instrument) |
| SAMPLE | Sample | [SAMPLE](#sample-one-sample) |
| GRAIN | Granular | [GRAIN](#grain-granular) |
| SPEC | Spectral | [SPEC](#spec-spectral) |
| SUB | Built-in waveform | [Sub](#sub-the-sub-type) |

**Header**, left to right: name, power button, TYPE, source selector, OPTIONS, DETAIL (UNISON on GRAIN) and the route button. An oscillator that is off keeps showing the picture of its content, dimmed, with a small **OFF** tag.

- **Source selector.**
  - WAVE: a built-in wavetable (Sine, Saw, Square, Triangle, Pulse 25%, Saw to Square, Sine to Saw, Harmonic Series, Odd Harmonics, Formant Sweep, FM Sweep, PWM Sweep, Bell Partials, Preset table, Saw Down) or the title of a table from a file. Tap the field to open the **wavetable browser** (categories, their tables, the current one marked); a tap loads a table and you hear it at once while the popup stays open. The assigned Q-Link steps through the built-in tables, or through the tables of the category for a file table.
  - Other types: the loaded file or instrument. Tap the field to open the [content browser](#the-content-browser).
  - To add your own wavetables, copy WAV files into `SynthyBoy/Wavetables/<Category>/` on the SD card, a USB drive or the plugin's content folder (see [Factory content](../factory-content.md)).
- **Route.** Chooses where the oscillator goes: F1 (Filter 1, the default), F2 (Filter 2), F12 (Filter 1+2), M (Effects), DIR (Direct Out), BAL (Filter blend) or OFF (None). Tap to open the list.

**Display.** One cycle of what the oscillator produces now, including warp and unison (unison voices are thin lines around the main curve). A multi-frame wavetable has a toggle in the bottom-right corner with a centre divider: a single wave on the left for **2D** (one cycle) and three waves on the right for **STACK** (the frames layered with a vertical offset). The highlighted side is active. Sample, grain and spectral oscillators draw their own picture: the sample with its region and loop, the grains as bars, the spectrum.

**Left column.** LEVEL (0 .. 100 percent, default 50) and PAN (-100 .. +100 percent, default 0) are shown here but edited in the [Mixer](mixer.md). Under TUNE:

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
| UNISON | VOICES (1 .. 16, a list), DETUNE (0 .. 100 percent, default 25), BLEND (0 .. 100 percent, default 80). More voices give a wider, thicker sound; the number you really get depends on the device (see [Quality and devices](../quality-and-devices.md)). |
| PHASE | PHASE and RAND (wavetable), PHASE (sample, spectral) or RAND (multisample). |
| WARP 1, WARP 2 | An amount (0 .. 100 percent, default 50), a type (99 types; "None" is off and the block is drawn dim; tap the name to open the list) and a PHASE knob (0 .. 360 degrees, default 180). Two warps in a row give far more shapes than one. |

**Unison page** (DETAIL in the header).

- UNISON: MODE (Linear, Super, Exp, Inv, Random), STACK (Unison, Center Drop 12, Center Drop 24, Octaves, Two Octaves, Power Chord, Two Power Chords, Major Chord, Minor Chord, Harmonic Series, Odd Harmonics), WIDTH (0 .. 100 percent) and RANGE (0 .. 48 semitones, default 2).
- VOICE SPREAD: WT POS, WARP 1 and WARP 2, each -100 .. +100 percent: how much these differ from voice to voice.
- SAMPLE, GRAIN and SPEC also have START and SPAN.

## The types

### WAVE (wavetable)

<!-- numbered-control-links -->

**Control reference** · [Wavetable Frame Map](../controls/osc-wave-map.md)

<!-- /numbered-control-links -->

The right column has FRAME and MAP. MAP opens the FRAME MAP page:

- **FRAME REMAP:** REMAP switch, CURVE 1 .. 4, RISE and FALL in ms. It changes how the frame position runs through the table.
- **SPECTRAL MORPH:** TYPE (None, Vocode, Formant Scale, Harmonic Stretch, Inharmonic Stretch, Smear, Random Amplitudes, Low Pass, High Pass, Phase Disperse, Shepard Tone, Time Skew), AMOUNT and SPREAD. It reshapes the harmonics of every frame.

### MULTI (multisample instrument)

<!-- numbered-control-links -->

**Control reference** · [Multisample Envelope](../controls/osc-multi-env.md) · [Multisample root](../controls/osc-multi-root.md)

<!-- /numbered-control-links -->

The source is an instrument file (SFZ, or a WAV that becomes one zone). With no file loaded the display shows NO SAMPLE and a **LOAD INSTRUMENT** button. The right column has:

- TIMBRE (-100 .. +100 percent) and TRACK;
- **ENV**: the multisample envelope page (DELAY, ATTACK, HOLD, DECAY, SUSTAIN, RELEASE and the OVERRIDE switch, which lets this envelope replace the instrument's own);
- **OVERRIDE** and **VEL TRACK** (0 .. 100).

### SAMPLE (one sample)

<!-- numbered-control-links -->

**Control reference** · [Sample Region](../controls/osc-sample-region.md) · [Sample Slices and Scan](../controls/osc-sample-slice.md) · [Sample root](../controls/osc-sample-root.md)

<!-- /numbered-control-links -->

The display shows the sample with the START and END marks of the region. The right column has SCAN, TRACK, **REGION** and **SLICE**. With no file loaded a **LOAD SAMPLE** button opens the content browser.

- **SAMPLE REGION:** REGION (START, END, ROOT note, KEY TRACK); LOOP (MODE: One-shot, Forward loop, Reverse loop, Forward/reverse loop, Tailed; loop START, END and XFADE while a loop mode is on); LOOP OPTIONS (RELATIVE, EXIT); EDIT (FADE edges None to 128 ms, NORMALIZE, REVERSE).
- **SAMPLE SLICES AND SCAN:** SLICE (MODE Off, Auto, Manual; THRESHOLD in Auto; slice select in Manual); PLAYBACK (play the slice to the end or the single slice; the slice ROOT); SCAN (RANGE +-100, +-200, +-400, +-800 percent, and REVERSE); TEMPO (LOCK to tempo, TO BPM, BEATS).

### GRAIN (granular)

<!-- numbered-control-links -->

**Control reference** · [Grain Engine](../controls/osc-grain-engine.md) · [Grain Window](../controls/osc-grain-window.md) · [Granular root](../controls/osc-grain-root.md)

<!-- /numbered-control-links -->

The source is a sample played as a cloud of short grains; a frame on the display marks where the grains read. The right column has SCAN, TRACK, **GRAIN**, WINDOW, VOICES, LOOP and the spread dials LEN RAND, PAN RAND and LVL RAND. The bottom row holds GRAIN (DENS, LENGTH), RANDOM (OFFSET, DIR), the WARP type and PITCH (0 .. 24 semitones). With no file loaded a **LOAD SAMPLE** button opens the content browser.

- **GRAIN ENGINE page:** DENSITY (MODE Free, BPM Sync, Grains); LENGTH (MODE Free, BPM Sync, Percent); SPAWN (PATTERN Together, Even, Exp, Random; MAX grains; JUMP; REVERSE); RANDOM WARP (WARP 1 and WARP 2 random amount per grain); POSITION (MANUAL, KEY TRACK, XFADE); Y AXIS.

### SPEC (spectral)

<!-- numbered-control-links -->

**Control reference** · [Spectral Filter](../controls/osc-spec-filter.md) · [Spectral Scan](../controls/osc-spec-scan.md) · [Spectral root](../controls/osc-spectral-root.md)

<!-- /numbered-control-links -->

The oscillator plays the spectrum of a sample or table and lets you filter and scan it. The display is the spectrum. The right column has POSITION, TRACK, **FILTER** and **SCAN**. With no file loaded a **LOAD SAMPLE** button opens the content browser.

- **SPECTRAL FILTER:** BAND (LOW and HIGH edge in Hz, SMOOTH edges, AFTER WARP); FILTER (CUT, MIX, SHIFT in Hz); FILTER FROM WAVETABLE (the WAVETABLE switch, TABLE and FRAME).
- **SPECTRAL SCAN:** SCAN (MANUAL position, KEY TRACK, PHASE LOCK, TRANSIENTS); SPECTRAL MORPH (TYPE, AMOUNT, SPREAD); Y AXIS (None, Level, Warp, Warp 2, Spec Flt Cutoff, Spec Flt Wet/Dry, Freq Lo, Freq Hi).

### The content browser

The source of MULTI, SAMPLE, GRAIN and SPEC is a file. The browser opens as a popup drawer: the back arrow goes one folder up; folders come first, then files, sorted by name. The roots are SD CARD, USB drives and PLUGIN CONTENT, and it opens in the folder of the file loaded last. Only WAV and SFZ files are offered; an SFZ instrument must lie in its own folder with its samples below it. A tap on a file loads it at once and keeps the popup open. If loading fails, "LOAD FAILED" stays for four seconds.

## Sub (the SUB type)

<!-- numbered-control-links -->

**Control reference** · [Sub oscillator type](../controls/sub.md)

<!-- /numbered-control-links -->

![Osc with the SUB type](../../screens/sub.jpg)

Switch any oscillator to **SUB** in its TYPE selector. It plays one of six built-in waveforms: Sine, Rounded Rect, Triangle, Saw, Square and Pulse.

- **Header:** power switch, TYPE, **SOURCE** (the six waveforms), OPTIONS and the route button. There is no DETAIL.
- **Display:** one cycle of the selected waveform.
- **Left column:** LEVEL and PAN (read only); OCT, SEM, FIN and CRS under TUNE are active.
- **Right column:** no position dial.
- **Bottom row:** **MONO** (the oscillator plays only the lowest held note) takes the place of UNISON, next to PHASE. RAND and the WARP blocks are not available, and Key Zone and Velocity Zone do not apply.

## Noise

<!-- numbered-control-links -->

**Control reference** · [Noise](../controls/noise.md)

<!-- /numbered-control-links -->

![The Noise page](../../screens/noise.jpg)

**Header:** power button, **SOUND** stepper (White Noise, Pink Noise, Brown Noise, Geiger, Tape Hiss, Vinyl Clicks, Digital Hash, Velvet Noise, Atmosphere), **FILTER** (-100 .. +100 percent), **PAN**, **LEVEL** (0 .. 100 percent, default 25) and the route button. The display draws the colour of the noise, faint while the noise is off.

- **TUNE:** PITCH (-48 .. +48 semitones), FINE (-100 .. +100 cents) and **KEY TRACK** (LED switch).
- **KIND** (Noise / Sample, in the bottom block): whether the sound is the generated noise chosen with SOUND, or a sample file from the plugin's content. With no sample file loaded, the generated noise plays.
- **KIND = Noise:** the display spans the full width; under it are TUNE and NOISE (KIND, STEREO 0 .. 100 percent, ENV 1 switch).
- **KIND = Sample:** the display is on the left with the TUNE column beside it. The bottom row holds **SOURCE** (KIND, START 0 .. 100 percent, STEREO, ENV 1) and **PLAYBACK** (RANDOM, LOOP, BOUNCE).

## Options page

<!-- numbered-control-links -->

**Control reference** · [Oscillator Options](../controls/osc-options.md)

<!-- /numbered-control-links -->

**OPTIONS** opens the oscillator setup page. It has seven blocks for a regular oscillator.

- **OSCILLATOR:** ENV 1 (Env 1 shapes this oscillator) and SMOOTH (smooth interpolation).
- **PITCH:** MODE selects Semitones, Harmonics, Ratio or Step. **BEND** enables pitch bend for the oscillator. With **TRACK** off, **FIXED** sets the pitch independently of the played note.
- **TRANSPOSE SNAP:** twelve note cells (C to B). Tap a cell to allow or forbid that note; the nearest allowed note wins, a tie goes down, and with no cell lit the snap is off. SNAP NOTE snaps the whole played note instead of the transpose alone.
- **PHASE:** MEMORY chooses whether each wavetable note uses PHASE and RAND (**All Voices**, the default), continues from the previous note's current phases (**Contiguous**) or recalls the phases saved for that voice (**Per Voice**). **LEGATO** enables phase inheritance for the oscillator in All Voices mode. **PHASE LEG** on the [Master page](master-and-voice.md) enables it globally. **RATIO** selects the base note or another oscillator as the pitch reference in Ratio mode.
- **KEY ZONE:** LOW and HIGH note; **FOLD** (a note outside the zone plays as the note an octave or more away that lies inside; a zone narrower than an octave stays silent); **WARP** (outside its zone the oscillator still runs as the source of the other oscillators' warps, but is not heard).
- **VELOCITY ZONE** sets the LOW and HIGH velocity limits.
- **UNISON SHAPE** has **CURVE** for the detune distribution. Wavetable unison also uses **SHAPE** for voice blend, **LAW** for the Classic or Modern gain and pan rules, and **STACK** for repeat count. The **STACK** selector in Detail chooses the intervals.

Controls that do not apply in the current state are hidden (FIXED PITCH while TRACK is on, for example).

See also: [Mixer](mixer.md) · [Filters](filters.md) · [Modulation](modulation.md) · [User manual](../README.md)
</Content>
