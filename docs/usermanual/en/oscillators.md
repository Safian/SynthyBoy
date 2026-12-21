# Oscillators: Osc A to D, Sub and Noise

Mix up to four oscillators with a separate noise layer. Each oscillator can use any of six engines, including SUB. Host automation lists Osc A–D as Osc 1–4.

Open the **Osc** tab. Tap it again to step through **A → B → C → D → Noise**. Turn on the source you want to hear. For gestures and Q-Links, see [Controls](controls.md).

![Oscillator, wavetable type](../../screens/osc.jpg)

## Osc A to D

[Numbered oscillator controls](../controls/osc.md) · [Noise](#noise) · [Pitch, zones and unison](#setup)

Tap the sound name in the header. The picker opens at the current source when available. For a sample or instrument, it uses the original folder or, for a factory reference without an original path, the installed pack folder. The internal copy store and wavetable cache stay hidden. Use the back arrow to reach the type list, then choose the engine and sound.

| Engine | Choose it when you want to… |
| --- | --- |
| [WAVE](#wave-wavetable) | Sweep between the frames of a wavetable. |
| [MULTI](#multi-multisample-instrument) | Play an instrument with samples mapped across the keyboard. |
| [SAMPLE](#sample-one-sample) | Trim, loop or slice a recording. |
| [GRAIN](#grain-granular) | Turn short fragments of a recording into a texture. |
| [SPEC](#spec-spectral) | Scan and filter the frequencies in a sound. |
| [SUB](#sub-the-sub-type) | Add a simple waveform, such as a sine an octave below the lead. |

### Try a wider sound

1. Load **Init**, select **Osc A → WAVE → Saw** and play a sustained note with **UNISON → VOICES** at **1**.
2. Select **3** voices. Raise **DETUNE** from **0%** to **15%** with **BLEND** at **80%**.
3. Return to one voice to compare at a similar volume. Use [Mixer](mixer.md) to match levels.

**What you should hear** — Slight pitch differences produce a slow beating sound. More detune speeds up the beating. If a bass loses focus, reduce the detune or blend in more of the centre voice.

### Controls and routing

The header shows the oscillator name, power, [SETUP](#setup) and route.

- **Source selector.**
  - WAVE: a built-in wavetable (Sine, Saw, Square, Triangle, Pulse 25%, Saw to Square, Sine to Saw, Harmonic Series, Odd Harmonics, Formant Sweep, FM Sweep, PWM Sweep, Bell Partials, Preset table, Saw Down) or the title of a table from a file. See [choosing and stepping through tables](../factory-content.md#wavetables).
  - MULTI, SAMPLE, GRAIN and SPEC open the [content browser](#the-content-browser). SUB offers [built-in waveforms](#sub-the-sub-type).
  - See [adding your own tables](../factory-content.md#your-own-wavetables) for supported folders and formats.
- **Route.** Tap the destination to select F1 (Filter 1, the default), F2 (Filter 2), F12 (Filter 1+2), M (Effects), DIR (Direct Out), BAL (Filter blend) or OFF (None). The choice applies to the source that opened the list, including Noise in Sample mode. Switching sources or loading a preset cancels the pending choice. See [Signal flow](../signal-flow.md).

**Display.** The waveform shows one cycle, including warp. Thin lines around the main curve show unison voices. For a multi-frame table, tap the single wave at the bottom right for **2D** or the three waves for **STACK** to see several frames together. The highlighted side is active. Other engines show the sample region and loop, grain bars or the spectrum.

The waveform remains visible on the MPC touchscreen when the display dims, inside the same graph frame.

**Known issue in the MPC Remote Screen Viewer.** The oscillator waveform can be blank in the remote view. If your Key 61 has SSH access, the separate [local browser view](../../../tools/mpc-device/README.md#key-61-live-browser-view) also shows the waveform.

**Level, pan and tuning.** Adjust LEVEL (0 .. 100 percent, default 50) and PAN (−100 .. +100 percent, default 0) in the [Mixer](mixer.md) or on [Play](../controls/play.md#oscillator). Each TUNE field shows its name and value together, separated by a vertical line:

| Control | Range |
| :--- | :--- |
| OCT | -4 .. +4 octaves |
| SEM | -11 .. +11 semitones (transpose = 12 x OCT + SEM, limited to +-48) |
| FIN | -100 .. +100 cents |
| CRS | -48 .. +48 semitones |

**Position and tracking.** The position control is FRAME for wavetables, TIMBRE for MULTI, SCAN for SAMPLE and GRAIN, and POSITION for SPEC. Under it: **MAP** (wavetable only), **TRACK** (LED switch, default on; off means the oscillator does not follow the keyboard) and the page buttons of the type (ENV, REGION, SLICE, FILTER, SCAN, GRAIN, WINDOW).

**Unison, phase and warp**

| Block | Controls |
| :--- | :--- |
| UNISON | VOICES (tap the field in the upper-right corner to choose a whole number from 1 to 16), DETUNE (0 .. 100 percent, default 25), BLEND (0 .. 100 percent, default 80). More voices give a wider, thicker sound; the number you really get depends on the device (see [Quality and devices](../quality-and-devices.md)). |
| PHASE | PHASE and RAND (wavetable), PHASE (sample, spectral) or RAND (multisample). |
| WARP 1, WARP 2 | An amount (0 .. 100 percent, default 50), a type (99 types; "None" is off and the block is drawn dim; tap the name to open the list) and a PHASE knob (0 .. 360 degrees, default 180). WARP 2 processes the result of WARP 1. Set one to None to hear what the other contributes. |

## The types

### WAVE (wavetable)

**Control reference** · [Wavetable Frame Map](../controls/osc-map.md)

Select **Sine to Saw**, hold a note and turn **FRAME** from minimum to maximum. Listen for the smooth sine gaining brighter, buzzier harmonics while the note stays at the same pitch. A single-frame table has no other frames to sweep through.

Tap **MAP** to see how frame positions change. The waveform stays on the left.

- **Curve window:** the frame position that comes in (horizontal) against the frame that plays (vertical). The diagonal is the unchanged position. The selected curve appears while REMAP is on.
- **FRAME REMAP:** REMAP switch, four CURVE choices, and RISE and FALL in ms. The lit LED marks the selected curve. RISE smooths motion towards higher frame numbers and FALL smooths the return.
- **SPECTRAL MORPH:** TYPE (None, Vocode, Formant Scale, Harmonic Stretch, Inharmonic Stretch, Smear, Random Amplitudes, Low Pass, High Pass, Phase Disperse, Shepard Tone, Time Skew), AMOUNT and SPREAD. It reshapes the harmonics of every frame.

### MULTI (multisample instrument)

**Control reference** · [Multisample Envelope](../controls/osc-multi-env.md) · [Multisample root](../controls/osc-multi-root.md)

The source is an instrument file (SFZ, or a WAV that becomes one zone). SynthyBoy copies the instrument and its referenced samples to its user content library when you load it, so the project can still reopen after you remove the source drive. The library must travel with the project when you move it to another device. With no file loaded the display shows NO SAMPLE and a **LOAD INSTRUMENT** button. The right column has:

- TIMBRE (-100 .. +100 percent) and TRACK;
- **ENV**: the multisample envelope page (DELAY, ATTACK, HOLD, DECAY, SUSTAIN, RELEASE and the OVERRIDE switch, which lets this envelope replace the instrument's own);
- **OVERRIDE** and **VEL TRACK** (0 .. 100).

**Try it** — Load a sustained instrument, open **ENV** and enable **OVERRIDE**. Lengthen **ATTACK** to soften the start of each note. Switch OVERRIDE off to compare the original articulation.

### SAMPLE (one sample)

**Control reference** · [Sample Region](../controls/osc-sample-region.md) · [Sample Slices and Scan](../controls/osc-sample-slice.md) · [Sample root](../controls/osc-sample-root.md)

The display shows the sample with the START and END marks of the region. The right column has SCAN, TRACK, **REGION** and **SLICE**. With no file loaded a **LOAD SAMPLE** button opens the content browser.

- **SAMPLE REGION:** REGION (START, END, ROOT note, KEY TRACK); LOOP (MODE: One-shot, Forward loop, Reverse loop, Forward/reverse loop, Tailed; loop START, END and XFADE while a loop mode is on); LOOP OPTIONS (RELATIVE, EXIT); EDIT (FADE edges None to 128 ms, NORMALIZE, REVERSE).
- **SAMPLE SLICES AND SCAN:** header MODE buttons (Off, Auto, Manual); THRESHOLD in Auto, SLICE SELECT in Manual; PLAYBACK (buttons To End and One Slice; the slice ROOT); SCAN (RANGE LED radio choices ±100%, ±200%, ±400%, ±800%, and REVERSE); TEMPO (LOCK to tempo, TO BPM, BEATS). With both switches off, SCAN sets the base speed. LOCK multiplies it by the current tempo divided by 120. TO BPM multiplies it by the selected region duration divided by the duration of BEATS at the current tempo. With both switches on, both multipliers apply. BEATS is active only with TO BPM.

**Try it** — To play a pitched recording across the keyboard, enable **TRACK** on the oscillator and **KEY TRACK** in **REGION**. Set **ROOT** to the recorded note, keep oscillator tuning neutral and switch slicing off. Play the root, then the octave above it. The first key should match the file and the next should sound an octave higher.

**Tip** — REGION → ROOT sets the original pitch. SLICE → ROOT sets the first key for slice mapping. To stop each slice at its own boundary choose **One Slice**.

### GRAIN (granular)

**Control reference** · [Grain Engine](../controls/osc-grain-engine.md) · [Grain Window](../controls/osc-grain-window.md) · [Granular root](../controls/osc-grain-root.md)

The source is a sample played as a cloud of short grains; a frame on the display marks where the grains read. The right column has SCAN, TRACK, **GRAIN**, WINDOW, VOICES and LOOP. The lower VARIATION group contains the spread dials LEN RAND, PAN RAND and LVL RAND. The bottom row holds GRAIN (DENS, LENGTH), RANDOM (OFFSET, DIR), the WARP type and PITCH (0 .. 24 semitones). With no file loaded a **LOAD SAMPLE** button opens the content browser.

- **GRAIN WINDOW:** SHAPE selects the amplitude window that each grain follows. AMOUNT controls the selected shape and SKEW moves the shape toward one end. The RAND values vary amount and skew from grain to grain.
- **GRAIN ENGINE page:** DENSITY (MODE buttons Free, BPM, Grains); LENGTH (MODE buttons Free, BPM, Percent; choose DIVISION in BPM mode); SPAWN (PATTERN buttons Together, Even, Exp, Random; MAX grains; JUMP; REVERSE); RANDOM WARP (WARP 1 and WARP 2 random amount per grain); POSITION (MANUAL, KEY TRACK, XFADE); Y AXIS.

**Try it** — Load a vocal and use **Free** for density and length. Hold a note with short grains and gradually increase density. Listen for individual fragments merging into a continuous texture. Move **SCAN** to change the vowel you hear.

### SPEC (spectral)

**Control reference** · [Spectral Filter](../controls/osc-spec-filter.md) · [Spectral Scan](../controls/osc-spec-scan.md) · [Spectral root](../controls/osc-spectral-root.md)

The oscillator plays the spectrum of a sample or table and lets you filter and scan it. The display is the spectrum. The right column has POSITION, TRACK, **FILTER** and **SCAN**. With no file loaded a **LOAD SAMPLE** button opens the content browser.

- **SPECTRAL FILTER:** BAND (LOW and HIGH edge in Hz, SMOOTH edges, AFTER WARP); FILTER (CUT, MIX, SHIFT in Hz); FILTER FROM WAVETABLE (the WAVETABLE switch, TABLE and FRAME).
- **SPECTRAL SCAN:** SCAN (MANUAL position, KEY TRACK, PHASE LOCK, TRANSIENTS); SPECTRAL MORPH (TYPE, AMOUNT and SPREAD are inactive in SPEC), Y AXIS (None, Level, Warp, Warp 2, Spec Flt Cutoff, Spec Flt Wet/Dry, Freq Lo, Freq Hi).

**Try it** — Load a bright recording and turn the spectral filter **MIX** fully wet. Lower **HIGH** with **LOW** near its minimum. The top end should fade as the band narrows. Return MIX to dry to compare.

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

**Try it** — Keep Osc A playing the main sound, then enable **Osc B → SUB → Sine**. Set B's **OCT** to **−1** and bring up its level gradually in the Mixer. Toggle B off and on to hear the low octave separately from any widening on A.

## Noise

**Control reference** · [Noise](../controls/noise.md) · [Noise sample](../controls/noise-sample.md)

![The Noise page](../../screens/noise.jpg)

**Header:** power button, the **Noise** and **Sample** buttons (KIND), the **SOUND** selector and the route button. The display draws the colour of the noise, faint while the noise is off.

- **KIND** chooses whether the sound is the generated noise picked with SOUND, or a sample file from the plugin's content. In Sample mode the selector opens the content browser and shows the selected sample name (or `NO SAMPLE` until a sample is loaded), while KIND = Noise keeps the chosen generator sound. With no sample file loaded, the generated noise plays. SOUND offers White Noise, Pink Noise, Brown Noise, Geiger, Tape Hiss, Vinyl Clicks, Digital Hash, Velvet Noise and Atmosphere.
- **ENVELOPE:** the card in the right column chooses which envelope shapes the Noise volume: **OFF** (no envelope shapes the Noise; the voice still ends with ENV 1), **ENV 1**, **ENV 2**, **ENV 3** or **ENV 4**. A voice stays alive until the chosen envelope has finished its release. The choice acts when the Noise goes to Effects or Direct Out; when it goes through a filter, that filter's own ENV 1 switch decides. In Sample mode three LED buttons stand under the radio, **RANDOM** (a random start position for every note), **LOOP** (play the sample in a forward loop) and **BOUNCE** (loop back and forth; it takes over from LOOP). They are independent on/off switches, not a one-of-three selector.
- **OUTPUT:** LEVEL (0 .. 100 percent, default 25) and PAN are readouts. Adjust both on the [Mixer](mixer.md).
- **TUNE:** **SEM** (-48 .. +48 semitones) and **FIN** (-100 .. +100 cents), and **KEY TRACK** under FIN (the pitch follows the played note; it matters for samples).
- **Bottom row, KIND = Noise:** **FILTER** (-100 .. +100 percent), **STEREO** (0 .. 100 percent) and **BLEND** (the Filter 1 / Filter 2 balance of the BAL route).
- **Bottom row, KIND = Sample:** **START** (0 .. 100 percent) and **BLEND**. A sample has no FILTER and no STEREO.

![The Noise page in Sample mode](../../screens/noise_sample.jpg)

**Try it** — Choose **Noise → White Noise** and lower its level in the Mixer before blending it with a pitched source. Move **FILTER** to colour the hiss. If FILTER is missing, check **KIND**. Sample mode shows **START** instead.

## Setup

**Control reference** · [Oscillator Setup](../controls/osc-setup.md)

Open **SETUP** from the oscillator header for pitch, phase, zones, Transpose Snap and unison settings. Setup shows the controls that apply to the selected oscillator and its current settings. Tap **BACK** to return to the waveform.

- **Pitch** selects how Coarse is interpreted with the Semitones, Harmonics and Ratio buttons. Ratio mode can use the base note or another oscillator as its reference. **Bend** enables pitch bend. **Fixed Pitch** appears when the wavetable oscillator runs at a fixed note.
- **Phase** controls how a wavetable voice starts. **Memory** uses the All, Contig. and Per Voice buttons. **Legato** allows overlapping notes to inherit phase in All Voices mode. **Phase Leg** on the [Master page](master-and-voice.md) enables phase inheritance globally.
- **Oscillator** includes **Envelope** (a column of five options, Off and Env 1 to Env 4: the envelope that shapes the oscillator volume) and **Smooth** for interpolation between wavetable frames. The Sub type shows only **Envelope**.
- **Key & Velocity Zones** sets the low and high limits for incoming notes and velocities. The four limits are in one row, followed by the Fold and Warp switches. **Fold** brings out-of-range notes into the zone by octaves. **Warp** allows an out-of-range oscillator to keep acting as a warp source.
- **Transpose Snap** selects a scale or a custom set of notes. **Snap Note** applies the scale to the played note. Choose a **Root** in this mode for a preset scale. With Snap Note off, the scale applies to the transpose interval. The piano at the lower right shows which notes are in the scale. Tap a key to edit the set directly. Turn on **From hardware** to toggle notes with the MPC pads or keys routed to the SynthyBoy track. Every octave toggles the same note on the piano. The notes still play, and the mode turns off when you leave Setup or load a preset. Editing a preset scale changes it to **Custom**. Clearing all twelve keys turns snapping off.
- **Unison** groups detune mode, range and curve, interval stack and repeat count, width, blend shape and the LAW buttons Equal Power and Fixed Gain. The effective voice count respects the device limit. **Range** needs at least two voices. **Curve** needs at least four, or two with wavetable Random mode. **Width** needs at least two except on Equal Power wavetables, where one voice changes level without widening the sound. The **Voice Spread** card appears when a spread control applies. Frame spread requires a multi-frame wavetable and at least two unison voices. Warp spread requires an active warp and at least three voices. Sample, Granular and Spectral show Start for playback randomization and add Span from two voices.

## Related

[Mixer](mixer.md) · [Filters](filters.md) · [Modulation](modulation.md) · [User manual](../README.md)
