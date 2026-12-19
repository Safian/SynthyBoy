# Master and voice control

Ranges and defaults are checked against `core/src/param_table.cpp`; the limiter against `core/include/synthyboy/output_stage.h`; the device voice caps against `core/include/synthyboy/quality.h` and `shell-mpc/device_profile.h`.

## Master

Use **Master** and **Tuning** in the bottom navigation to switch between the main controls and **Tuning & MPE**.

### MAIN side

**Control reference** · [Master](../controls/master.md)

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

**Voices and the device.** The requested polyphony is subject to the [device cap](../quality-and-devices.md#at-a-glance).

**Output limiter.** LIMIT is off by default. When it is on, the plugin keeps its output under the -0.5 dBFS ceiling. To confirm on the device: whether the MPC's own output stage still clips after the plugin when LIMIT is off.

### TUNING & MPE side

**Control reference** · [Tuning](../controls/tuning.md)

- **SCALE** selects the allowed notes. **KEY** sets the root from C to B. You can also set the root from a played note using **ACTIVATE SCALE INPUT**. **Conform** moves incoming notes to the nearest note in the scale. **Mark only** plays the incoming pitches as-is.
- **TUNING** selects 12-TET, Pythagorean, Just intonation or User file. **A4 HZ** sets the local reference from 400 to 480 Hz, with 440 Hz as default. User file uses Scala tuning already stored in the preset. **MTS-ESP** and **NOTE-ON** require an external tuning source, which the standalone package does not connect to.
- **MPE:** MPE on or off; MPE BEND 1 .. 96 semitones, default 48; XYZ TO MACROS (LED list: Off, XYZ, YZ; XYZ moves Macro 1, 2 and 3, YZ moves Macro 1 and 2); Y TO WHEEL, BEND TO X and Y BIPOLAR (LED switches).

### Pad pressure (MPC XL pads)

See [using pad pressure](../mpce-pads.md#using-pad-pressure) for the preset and project-wide routes.

## Voice control

**Control reference** · [Voice](../controls/voice.md)

Voice control is a sequencer of per-voice offsets: eight steps and six rows. Every new note takes the next step, so a chord or a run of notes gets slightly different pan, tuning, filter or envelope times for each voice. That is what makes a pad or a unison sound alive instead of identical copies.

- **ENABLE:** switches the whole Voice Control module on or off. Off bypasses the sequence, random offsets, envelope/LFO scaling and the Voice Index / Voice Mod 1 / Voice Mod 2 modulation routes, including auxiliary routes. Parameters and routes stay stored; turn it on again to resume. The other Voice controls are dimmed and locked while off.
- **Header:** **STEP** (1 .. 8: which step the Q-Link edits); **ROW** (a LED list of PAN, DETUNE, CUTOFF, ENV, MOD 1 and MOD 2); **LENGTH** (1 .. 8 steps).
- **Grid:** eight columns. Select the row and edit each step with its native knob or the selected value field. Zero is neutral. The step a sounding voice plays is lit.
  - PAN -100 .. +100 percent; DETUNE -100 .. +100 cents; CUTOFF -100 .. +100 percent; ENV (envelope time) -100 .. +100 percent; MOD 1 and MOD 2 -100 .. +100 percent.
- **Strip** under the grid: the six values of the selected step.
- **RANDOM:** PAN 0 .. 100 percent, DETUNE 0 .. 100 cents, CUTOFF 0 .. 100 percent, ENV 0 .. 100 percent, and the **10x DETUNE** switch.
- **SCALING:** ENV TIME and LFO TIME 25 .. 400 percent (default 100); LFO TIME MODE (LED list: Percent, Rate).
- **PAN / DETUNE TARGETS:** OSC A, OSC B, OSC C, OSC D and NOISE, all on by default. These switches apply only sequence/random pan and detune to the selected oscillators; shared cutoff, envelope and LFO scaling and Voice Mod sources remain active even with all targets off. Use ENABLE to bypass everything.

**How the steps are used.** Note 1 plays step 1, note 2 step 2, and after LENGTH steps the sequence starts again. A chord takes one step per note. The count starts again from step 1 when the plugin's audio starts again, for example after a project load.

To confirm on the device: the RANDOM and SCALING effects on a sustained chord.
