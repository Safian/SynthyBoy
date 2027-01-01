# Oscillators: Osc A to D, Sub and Noise

Mix up to four oscillators with a separate noise layer. Each oscillator can use any of six engines, including SUB.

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
2. Select **3** voices. Raise **DETUNE** from **0%** to **15%** with **BLEND** at **75%**.
3. Return to one voice to compare at a similar volume. Use [Mixer](mixer.md) to match levels.

**What you should hear** — Slight pitch differences produce a slow beating sound. More detune speeds up the beating. If a bass loses focus, reduce the detune or blend in more of the centre voice.

### Controls and routing

The header shows the oscillator name, power, [SETUP](#setup) and route.

- **Source selector.**
  - WAVE: a built-in wavetable (Sine, Saw, Square, Triangle, Pulse 25%, Saw to Square, Sine to Saw, Harmonic Series, Odd Harmonics, Formant Sweep, FM Sweep, PWM Sweep, Bell Partials, Preset table, Saw Down) or the title of a table from a file. See [choosing and stepping through tables](../factory-content.md#wavetables).
  - MULTI, SAMPLE, GRAIN and SPEC open the [content browser](#the-content-browser). SUB offers [built-in waveforms](#sub-the-sub-type).
  - See [adding your own tables](../factory-content.md#your-own-wavetables) for supported folders and formats.
- **Route.** Tap the destination to select F1 (Filter 1, the default), F2 (Filter 2), F12 (Filter 1+2), M (Effects), DIR (Direct Out), BAL (Filter blend) or OFF (None). The choice applies to the source that opened the list, including Noise in Sample mode. Switching sources or loading a preset cancels the pending choice. See [Signal flow](../signal-flow.md).

**Display.** The waveform shows one cycle, including warp. In **2D**, thin lines around the main curve show unison voices. For a multi-frame table, tap the single wave at the bottom right for **2D** or the three waves for **STACK** to see the table as a row of faint waves, first frame in front. The bright wave is the current one and moves through the row with the frame position. The highlighted side is active. Other engines show the sample region and loop, grain bars or the spectrum.

The waveform remains visible on the MPC touchscreen when the display dims, inside the same graph frame.

**Known issue in the MPC Remote Screen Viewer.** The oscillator waveform can be blank in the remote view. If your Key 61 has SSH access, the separate [local browser view](../../../tools/mpc-device/README.md#key-61-live-browser-view) also shows the waveform.

**Level, pan and tuning.** Adjust LEVEL (0 .. 100 percent, default 75) and PAN (L 50 .. C .. R 50, default C) in the [Mixer](mixer.md) or on [Play](../controls/play.md#oscillator). Each TUNE field shows its name and value together, separated by a vertical line:

| Control | Range |
| :--- | :--- |
| OCT | -4 .. +4 octaves |
| SEM | -11 .. +11 semitones (transpose = 12 x OCT + SEM, limited to +-48) |
| FIN | -100 .. +100 cents |
| CRS | -64 .. +64 semitones |

**Position and tracking.** The position control is FRAME for wavetables, TIMBRE for MULTI, SCAN for SAMPLE and GRAIN, and POSITION for SPEC. Under it: **MAP** (wavetable only), **TRACK** (LED switch, default on; off means the oscillator does not follow the keyboard) and the page buttons of the type (ENV, REGION, SLICE, SPECTRAL, GRAIN, WINDOW).

**Unison, phase and warp**

| Group | Controls |
| :--- | :--- |
| UNISON | VOICES (the number field beside the group name, 1 to 16), DETUNE (0 .. 100 percent, default 25), BLEND (0 .. 100 percent, default 75). More voices give a wider, thicker sound; the number you really get depends on the device (see [Quality and devices](../quality-and-devices.md)). |
| | PHASE and RAND (wavetable), PHASE (sample, spectral) or RAND (multisample) stand in the same row. |
| VELOCITY | VEL TRACK (multisample). |
| WARP 1, WARP 2 | An amount (0 .. 100 percent, default 50), a type (96 types; "None" is off and its dials are drawn dim; tap the name to open the list) and a VAR knob (0 .. 100 percent, default 0). VAR is a second value of the warp: with Sync Var, for example, it moves the start of the synced cycle. WARP 2 processes the result of WARP 1. Set one to None to hear what the other contributes. |

## The types

### WAVE (wavetable)

**Control reference** · [Wavetable Frame Map](../controls/osc-map.md)

Select **Sine to Saw**, hold a note and turn **FRAME** from minimum to maximum. Listen for the smooth sine gaining brighter, buzzier harmonics while the note stays at the same pitch. A single-frame table has no other frames to sweep through.

Tap **MAP** to see how frame positions change. The frame that plays stands on the left, the curve on the right.

- **Curve window:** the frame position that comes in (horizontal) against the frame that plays (vertical). The diagonal is the unchanged position. The selected curve appears while REMAP is on.
- **REMAP** turns the curve on; **CURVE** picks one of four. **FRAME GLIDE** has RISE and FALL in ms. CURVE, RISE and FALL are dimmed while REMAP is off or the table has one frame. RISE smooths motion towards higher frame numbers and FALL smooths the return.
- **SPECTRAL MORPH:** a list (None, Vocode, Formant Scale, Harmonic Stretch, Inharmonic Stretch, Smear, Random Amplitudes, Low Pass, High Pass, Phase Disperse, Shepard Tone, Time Skew), AMOUNT and, from two unison voices, SPREAD. It reshapes the harmonics of every frame. Time Skew needs a table with several frames. With a morph on, the unison voices share one frame and the FRAME spread is dimmed.

### MULTI (multisample instrument)

**Control reference** · [Multisample Envelope](../controls/osc-multi-env.md) · [Multisample root](../controls/osc-multi-root.md)

The source is an instrument file (SFZ, or a WAV that becomes one zone). SynthyBoy copies the instrument and its referenced samples to its user content library when you load it, so the project can still reopen after you remove the source drive. The library must travel with the project when you move it to another device. With no file loaded the display shows NO SAMPLE and a **LOAD INSTRUMENT** button. The right column has:

- TIMBRE (-64 .. +64 semitones: plays samples recorded lower or higher, at the same pitch) and TRACK;
- **ENV**: the multisample envelope page (DELAY, ATTACK, HOLD, DECAY, SUSTAIN, RELEASE and the **USE THIS ENVELOPE** switch, which lets this envelope replace the instrument's own);
- **VEL OVR**: replaces the velocity response of the instrument with **VEL TRACK** (0 .. 100) in the bottom row. While it is off, VEL TRACK is dimmed.

**Try it** — Load a sustained instrument, open **ENV** and turn **USE THIS ENVELOPE** on. Lengthen **ATTACK** to soften the start of each note. Switch it off to compare the original articulation.

### SAMPLE (one sample)

**Control reference** · [Sample Region](../controls/osc-sample-region.md) · [Sample Slices and Scan](../controls/osc-sample-slice.md) · [Sample root](../controls/osc-sample-root.md)

The display shows the sample with the START and END marks of the region. The right column has SCAN, TRACK, **REGION** and **SLICE**. With no file loaded a **LOAD SAMPLE** button opens the content browser.

- **REGION:** the window shows the file with the region, the loop and its crossfade; drag an edge to move it. REGION (START, END and FADE, a fade at both edges up to 128 ms); LOOP (ONE-SHOT, FORWARD, REVERSE, FWD / REV, TAILED; START, END, XFADE, EXIT ON RELEASE); PITCH (ROOT note); SAMPLE (REVERSE, NORMALIZE). While the sample is sliced the slices set the region: START and END are dimmed (END works with a loop and PLAY TO END).
- **SLICES:** the window shows every cut and the key that plays each slice. SLICES (OFF, AUTO, MANUAL); PLAY (TO END, ONE SLICE); THRESHOLD in Auto; FIRST KEY; SLICE picks the slice with ONE SLICE on; SCAN RANGE (±100%, ±200%, ±400%, ±800%); TEMPO (FIT TO BPM, BEATS). SCAN sets the speed; a negative value scans backwards. With FIT TO BPM on, the selected region lasts BEATS at the current tempo and SCAN only sets the direction. BEATS works only with FIT TO BPM, SCAN RANGE only without it.

**Try it** — To play a pitched recording across the keyboard, enable **TRACK** on the oscillator. Set **ROOT** to the recorded note, keep oscillator tuning neutral and switch slicing off. Play the root, then the octave above it. The first key should match the file and the next should sound an octave higher.

**Tip** — REGION → ROOT sets the original pitch. SLICE → FIRST KEY sets the first key for slice mapping. To stop each slice at its own boundary choose **ONE SLICE**.

### GRAIN (granular)

**Control reference** · [Grain Cloud](../controls/osc-grain-engine.md) · [Grain Window](../controls/osc-grain-window.md) · [Grain Warp](../controls/osc-grain-warp.md) · [Granular root](../controls/osc-grain-root.md)

The source is a sample played as a cloud of short grains; a frame on the display marks where the grains read. The column beside it has SCAN, **GRAIN**, **WINDOW**, TRACK and LOOP. The bottom row holds GRAIN (DENS and LENGTH, in the unit of the mode chosen on the GRAIN page, LEN RAND, OFFSET and the VOICES field), RANDOM (PITCH 0 .. 24 semitones, DIR, PAN, LEVEL) and the type of WARP 1. With no file loaded a **LOAD SAMPLE** button opens the content browser.

- **WINDOW:** SHAPE selects the amplitude window that each grain follows. AMOUNT controls the selected shape and SKEW moves the shape toward one end. The two RANDOM dials vary amount and skew from grain to grain. The window draws the curve and its random limits.
- **WARP:** WARP 1 and WARP 2, each with its type, AMOUNT, VAR and RANDOM (a random amount per grain). WARP 2 processes the result of WARP 1. A dial the chosen type does not read is dimmed, and so is AMOUNT while the oscillator, noise or filter the warp reads is silent.
- **CLOUD** (the GRAIN button): DENSITY (FREE, BPM, GRAINS) and LENGTH (FREE, BPM, PERCENT) choose the unit of the DENSITY and LENGTH dials. With GRAINS and PERCENT together a third dial appears, RATE: **PER TIME** is the time in which the GRAINS start, and LENGTH the percentage of the gap between two of them; SPAWN (TOGETHER, EVEN, EXP, RANDOM); MAX grains (one limit for all unison voices); JUMP; PLAY HEAD (MANUAL, KEY TRACK); the loop XFADE (with a loop and LOOP on). The window shows the grains over the file.

**Try it** — Load a vocal and use **Free** for density and length. Hold a note with short grains and gradually increase density. Listen for individual fragments merging into a continuous texture. Move **SCAN** to change the vowel you hear.

### SPEC (spectral)

**Control reference** · [Spectral](../controls/osc-spectral.md) · [Spectral root](../controls/osc-spectral-root.md)

The oscillator plays the spectrum of a sample or table and lets you filter and scan it. The display is the spectrum. The right column has POSITION, TRACK and **SPECTRAL**. With no file loaded a **LOAD SAMPLE** button opens the content browser.

- **SPECTRAL** opens one page. BAND (LOW and HIGH edge in Hz, SHIFT in Hz, SMOOTH edges, AFTER WARP); FILTER TABLE (the WAVETABLE switch and the list of tables); FILTER (OFFSET, MIX and the FRAME of the table). The window shows the spectrum with the band and the filter curve.
- PLAY HEAD (MANUAL position, KEY TRACK, PHASE LOCK, TRANSIENTS).

**Try it** — Load a bright recording and open **SPECTRAL**. Lower **HIGH** with **LOW** near its minimum. The top end should fade as the band narrows. Return HIGH to the top to compare.

### The content browser

The source of MULTI, SAMPLE, GRAIN and SPEC is a file. The browser opens as a popup drawer: the back arrow goes one folder up; folders come first, then files, sorted by name. The roots are SD CARD, USB drives and PLUGIN CONTENT (its content packs are in `packs`, each under its own name, such as Factory Samples), and it opens in the folder of the file loaded last. Only WAV and SFZ files are offered; an SFZ instrument must lie in its own folder with its samples below it. A tap on a supported file loads it and closes the picker. If loading fails, "LOAD FAILED" stays for four seconds.

## Sub (the SUB type)

**Control reference** · [Sub oscillator type](../controls/sub.md)

![Osc with the SUB type](../../screens/sub.jpg)

Choose **SUB** in the source browser of any oscillator. It plays one of six built-in waveforms: Sine, Rounded Rect, Triangle, Saw, Square and Pulse.

- **Header** includes power, the source selector for the six waveforms, SETUP and route.
- **Display:** one cycle of the selected waveform.
- **Beside it:** LEVEL and PAN (read only), PHASE, **MONO** (the oscillator plays only the lowest held note), and OCT and CRS under TUNE.
- The page has no position dial, no SEM and FIN, no UNISON and no WARP, and Key Zone and Velocity Zone do not apply.

**Try it** — Keep Osc A playing the main sound, then enable **Osc B → SUB → Sine**. Set B's **OCT** to **−1** and bring up its level gradually in the Mixer. Toggle B off and on to hear the low octave separately from any widening on A.

## Noise

**Control reference** · [Noise](../controls/noise.md) · [Noise sample](../controls/noise-sample.md)

![The Noise page](../../screens/noise.jpg)

**Header:** power button, the **Noise** and **Sample** buttons (KIND), the **SOUND** selector and the route button. The display draws the colour of the noise, faint while the noise is off.

- **KIND** chooses whether the sound is the generated noise picked with SOUND, or a sample file from the plugin's content. In Sample mode the selector opens the content browser and shows the selected sample name (or `NO SAMPLE` until a sample is loaded), while KIND = Noise keeps the chosen generator sound. With no sample file loaded, the generated noise plays. SOUND offers White Noise, Pink Noise, Brown Noise, Geiger, Tape Hiss, Vinyl Clicks, Digital Hash, Velvet Noise and Atmosphere.
- **ENVELOPE:** the list in the bottom row chooses which envelope shapes the Noise volume: **OFF** (no envelope shapes the Noise; the voice still ends with ENV 1), **ENV 1**, **ENV 2**, **ENV 3** or **ENV 4**. A voice stays alive until the chosen envelope has finished its release. The choice acts when the Noise goes to Effects or Direct Out; when it goes through a filter, that filter's own ENV 1 switch decides. **BLEND** beside the list is the Filter 1 / Filter 2 balance of the BAL route.
- **Output:** LEVEL (0 .. 100 percent, default 25) and PAN are readouts. Adjust both on the [Mixer](mixer.md).
- **TUNE:** **SEM** (-48 .. +48 semitones) and **FIN** (-100 .. +100 cents), and **KEY TRACK** under FIN (the pitch follows the played note; it matters for samples).
- **KEY RANGE:** **LOW** and **HIGH** (C-2 .. G8; default the whole keyboard) set the keys the Noise sounds on, in both modes.
- **TONE, KIND = Noise:** **COLOR** (-100 .. +100 percent), **STEREO** (0 .. 100 percent) and **RANDOM** (every note starts at another place of the noise; off: every note starts with the same noise, so repeated hits sound alike).
- **PLAYBACK, KIND = Sample:** **COLOR** (the playback speed, from 192 semitones down at the left end to 48 up at the right end; with KEY TRACK on, 64 whole semitones either way), **START** (0 .. 100 percent), **RANDOM** (a random start position for every note; START is dimmed while it is on) and the loop mode: **ONE-SHOT**, **FORWARD** or **PING PONG**.

![The Noise page in Sample mode](../../screens/noise_sample.jpg)

**Try it** — Choose **Noise → White Noise** and lower its level in the Mixer before blending it with a pitched source. Move **COLOR** to darken or brighten the hiss. In Sample mode the same dial changes the speed of the sample.

## Setup

**Control reference** · [Voice](../controls/osc-setup.md) · [Unison](../controls/osc-setup-unison.md) · [Snap](../controls/osc-setup-snap.md)

Open **SETUP** from the oscillator header. Its tabs are **VOICE**, **UNISON** and **SNAP**; SUB has VOICE only and SNAP belongs to the wavetable type. The pages show the controls that apply to the selected oscillator. A control that does not work at the moment is dimmed. Tap **BACK** to return to the waveform.

**VOICE**

- **Zone window:** the keys and velocities the oscillator answers to. Drag an edge, or use **KEYS** and **VELOCITY** (LOW, HIGH). **FOLD** brings out-of-range notes into the zone by octaves. **FEED WARP** lets an out-of-range oscillator keep acting as a warp source.
- **ENVELOPE:** Off or Env 1 to Env 4, the envelope that shapes the oscillator volume.
- **PITCH** selects how Coarse is read: SEMITONES or RATIO. **RATIO TO** picks the reference of Ratio mode, the base note or another oscillator. **BEND** enables pitch bend. **FIXED** takes its place when the wavetable oscillator runs at a fixed note.
- **PHASE** controls how a wavetable voice starts: ALL VOICES, CONTIGUOUS or PER VOICE. **PHASE** in the LEGATO group of the [Master page](master-and-voice.md) lets overlapping notes inherit phase in All Voices mode.
- **SMOOTH** interpolates between wavetable frames.

**UNISON**

- The window shows every voice at its detune and its place between left and right. The number of voices respects the device limit.
- **DETUNE** chooses the law of the offsets, **RANGE** the maximum in semitones (from two voices), **CURVE** their shape (from four voices, or two in Random mode), **WIDTH** the stereo spread (from two).
- **STACK** picks an interval pattern and **REPEAT** how often it repeats. The pattern goes over the voice pairs from the centre outwards and starts again after its last step.

  | STACK | Semitones above the note |
  | --- | --- |
  | Unison | 0 |
  | Center Drop 12, Center Drop 24 | centre 12 or 24 below, the others 0 |
  | Octaves | 0, 12 (REPEAT 2x adds 24, 3x adds 36) |
  | Octave + Twelfth | 0, 12, 19 |
  | Power Chord | 1x: 0, 0, 7, 0. 2x: 0, 12, 7, 12. 3x: 0, 12, 31, 0, 12, 24, 7 .. (the octaves in turn, a fifth on every fourth step) |
  | Two Power Chords | 0, 7, 12, 19, 24 |
  | Major Chord | 0, 4, 7, 12 |
  | Minor Chord | 0, 3, 7, 12 |
  | Harmonic Series | harmonics 1 to 8 |
  | Odd Harmonics | harmonics 1, 3, 5 to 15 |
- **VOICE SPREAD** varies the warps and the wavetable frame from two voices on. The lowest voice keeps the setting, the others move to both sides of it, less and less towards the highest. Sample, Granular and Spectral have **SPAN**, from two voices.

**SNAP**

- **SCALE** selects the notes the transposition snaps to. The piano shows them; tap a key to edit the set, which changes a preset scale to **CUSTOM**. Clearing all twelve keys turns snapping off.
- **SNAP PLAYED NOTES** applies the scale to the played note and offers a **ROOT** for a preset scale. With it off, the scale applies to the transpose interval.
- **PLAY THE SCALE** toggles notes with the MPC pads or keys routed to the SynthyBoy track. Every octave toggles the same note on the piano. The notes still play, and the mode turns off when you leave the page or load a preset.

## Related

[Mixer](mixer.md) · [Filters](filters.md) · [Modulation](modulation.md) · [User manual](../README.md)
