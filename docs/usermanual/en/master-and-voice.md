# Master and voice control

Ranges and defaults are checked against `core/src/param_table.cpp`; the limiter against `core/include/synthyboy/output_stage.h`; the device voice caps against `core/include/synthyboy/quality.h` and `shell-mpc/device_profile.h`.

## Master

Use **Master** and **Tuning** in the bottom navigation to switch between the main controls and **Tuning & MPE**.

### MAIN side

<!-- numbered-control-links -->

**Control reference** · [Master](../controls/master.md)

<!-- /numbered-control-links -->

| Block | Control | Range and default |
| :--- | :--- | :--- |
| OUTPUT | meters L and R | the master peak |
| | VOLUME | Master Volume -60 .. +6 dB, default -12 |
| | SPREAD | Stereo Spread 0 .. 100 percent, default 100 |
| | STEREO | Stereo Routing 0 .. 100 percent, default 100 |
| | VOICE OVERRIDE | LED list: Kill / Steal |
| | LIMIT | off by default. When on, the output has a look-ahead of 3 ms and a peak ceiling at -0.5 dBFS |
| | QUALITY | NO SMOOTHING (parameter changes jump at once instead of gliding; stored in the preset); OVERSAMPLE 4X (cleans up high notes of the wavetable oscillator; costs more processing — remains toggleable on Gen 1 MPC models such as the MPC Key 61, where it is still under performance testing and may cause crackles on demanding patches) |
| PITCH | TUNE | -100 .. +100 cents |
| | TRANSPOSE | -48 .. +48 semitones |
| | BEND UP, BEND DOWN | 0 .. 24 semitones, default 2; the **LINK** switch makes the down range follow the up range |
| VOICES | POLY | polyphony 1 .. 32, default 16; see below for the device limit |
| | LEGATO, POLY LEG, PHASE LEG | LED switches |
| | VEL TRACK | -100 .. +100 percent, default 100 |
| | SAME NOTE | LED list: Steal, Stack, Ignore |
| | STEAL | LED list: Newest, Oldest, Highest, Lowest, Velocity |
| | PAD PRESS, PAD % | the pad-pressure switch (default off) and its amount (default 35 percent); see below |
| GLIDE | GLIDE | portamento time 0 .. 8000 ms |
| | SLOPE | -8 .. +8 |
| | ALWAYS, SCALED | LED switches: Portamento Always, and Scaled By Interval |

**Voices and the device.** The page lets you set up to 32 voices, but the device caps the number: **8 on the MPC Key 61, 16 on the MPC XL**. A preset saved with more plays with the device's number.

**Output limiter.** LIMIT is off by default. When it is on, the plugin keeps its output under the -0.5 dBFS ceiling. To confirm on the device: whether the MPC's own output stage still clips after the plugin when LIMIT is off.

### TUNING & MPE side

<!-- numbered-control-links -->

**Control reference** · [Tuning](../controls/tuning.md)

<!-- /numbered-control-links -->

- **SCALE** selects the allowed notes. **KEY** sets the root from C to B. You can also set the root from a played note using **ACTIVATE SCALE INPUT**. **Conform** moves incoming notes to the nearest note in the scale. **Mark only** plays the incoming pitches as-is.
- **TUNING** selects 12-TET, Pythagorean, Just intonation or User file. **A4 HZ** sets the local reference from 400 to 480 Hz, with 440 Hz as default. User file uses Scala tuning already stored in the preset. **MTS-ESP** and **NOTE-ON** require an external tuning source, which the standalone package does not connect to.
- **MPE:** MPE on or off; MPE BEND 1 .. 96 semitones, default 48; XYZ TO MACROS (LED list: Off, XYZ, YZ; XYZ moves Macro 1, 2 and 3, YZ moves Macro 1 and 2); Y TO WHEEL, BEND TO X and Y BIPOLAR (LED switches).

### Pad pressure (MPC XL pads)

The XL pads send a pressure value for each held pad. There are two ways to use it:

- **In a preset:** a modulation route from the source **Poly Aftertouch** to a parameter, for example Filter 1 Cutoff. Many factory presets carry such a route. See [mpce-pads.md](../mpce-pads.md).
- **For every sound:** the **PAD PRESS** switch (default off) lets the pressure open Filter 1; **PAD %** (default 35 percent) sets how far. The switch and the amount belong to the plugin, not to a preset: a preset change leaves them alone, and the project remembers them.

For pad pressure to arrive, the pad's **Full Level** must be off. Only per-pad (polyphonic) pressure counts; channel aftertouch is ignored by PAD PRESS.

To confirm on the device: how far PAD PRESS opens the cutoff at 35 and 100 percent.

## Voice control

<!-- numbered-control-links -->

**Control reference** · [Voice](../controls/voice.md)

<!-- /numbered-control-links -->

Voice control is a sequencer of per-voice offsets: eight steps and six rows. Every new note takes the next step, so a chord or a run of notes gets slightly different pan, tuning, filter or envelope times for each voice. That is what makes a pad or a unison sound alive instead of identical copies.

- **Header:** **STEP** (1 .. 8: which step the Q-Link edits); **ROW** (a LED list of PAN, DETUNE, CUTOFF, ENV, MOD 1 and MOD 2); **LENGTH** (1 .. 8 steps).
- **Grid:** eight columns. A touch sets a step to the height of your finger; a drag across the columns draws through them. The middle line is zero. The step a sounding voice plays is lit.
  - PAN -100 .. +100 percent; DETUNE -100 .. +100 cents; CUTOFF -100 .. +100 percent; ENV (envelope time) -100 .. +100 percent; MOD 1 and MOD 2 -100 .. +100 percent.
- **Strip** under the grid: the six values of the selected step.
- **RANDOM:** PAN 0 .. 100 percent, DETUNE 0 .. 100 cents, CUTOFF 0 .. 100 percent, ENV 0 .. 100 percent, and the **10x DETUNE** switch.
- **SCALING:** ENV TIME and LFO TIME 25 .. 400 percent (default 100); LFO TIME MODE (LED list: Percent, Rate).
- **TARGETS:** LED switches OSC A, OSC B, OSC C, OSC D and NOISE, all on by default: the sources the voice control acts on.

**How the steps are used.** Note 1 plays step 1, note 2 step 2, and after LENGTH steps the sequence starts again. A chord takes one step per note. The count starts again from step 1 when the plugin's audio starts again, for example after a project load.

To confirm on the device: the RANDOM and SCALING effects on a sustained chord.
