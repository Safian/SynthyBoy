# Master and voice control

Use **Master** for the overall level, pitch, glide and note priority. Press the same function key again to reach **Tuning** and then **Voice**. Tuning sets the scale and expression inputs. Voice changes the character of successive notes.

## Master

### MAIN side

![Master output, pitch, voices and glide](../../screens/master.jpg)

[Numbered Master controls](../controls/master.md)

**Output.** Play the loudest chord in your part and watch the left and right peak meters. If **CLIP** lights up, lower **VOLUME**, tap the indicator to clear it and repeat the chord.

- **VOLUME** ranges from −60 to +6 dB and starts at −12 dB.
- **SPREAD** controls stereo width. **STEREO** controls routing between the two channels. Both range from 0 to 100% and start at 100%.
- **LIMIT** is off by default. Turning it on adds 3 ms of look-ahead and caps plugin peaks at −0.5 dBFS. Check levels again after any MPC effects.
- **NO SMOOTHING** makes parameter changes immediate. The preset stores this switch.
- **OVERSAMPLE 4X** can clean up high wavetable notes at an extra processing cost. If a busy patch crackles on Key 61, switch it off and compare the same phrase.

**Pitch.** Use **TUNE** for fine adjustment (±100 cents) and **TRANSPOSE** for whole semitones (±48). **BEND UP** and **BEND DOWN** each cover 0–24 semitones and start at 2. Turn **LINK** off for independent ranges. Try 2 up and 12 down for a small upward bend and an octave dive.

**Voices.** **POLY** requests 1–32 simultaneous voices and starts at 16. The [device limit](../quality-and-devices.md#at-a-glance) still applies. Watch the voice count while holding the sustain pedal.

| Control | What to listen for |
| --- | --- |
| VOICE OVERRIDE | Turn LEGATO off and play past the voice limit. Tap **Kill** to fade out a voice and start the new note on a spare voice when available. Tap **Steal** to reuse the chosen voice. |
| LEGATO, POLY LEG, PHASE LEG | Overlap notes to hear the transition. These switches control legato, polyphonic legato and phase inheritance where supported. |
| VEL TRACK | Compare soft and hard strikes. The range is −100 to +100%, starting at +100%. |
| SAME NOTE | Tap **Steal** to replace a repeated pitch, **Stack** to let both strikes sound or **Ignore** to skip the new strike. |
| STEAL PRIORITY | Open the list to choose which held notes to keep at the voice limit. **Newest**, **Oldest**, **Highest** and **Lowest** favour those notes. **Velocity** favours harder strikes. Released voices go first, followed by notes held only by the sustain pedal. |
| PAD PRESS, PAD % | [Open Filter 1 with pad pressure](../mpce-pads.md#using-pad-pressure). |

**Glide.** **GLIDE** sets the slide time from 0 to 8,000 ms. **SLOPE** shapes the transition from −8 to +8. **ALWAYS** applies the slide to detached notes as well. **SCALED** varies the time with the pitch interval.

**Try a sliding bass.** Load **Init**, set **POLY** to 1, **GLIDE** to 120 ms and **ALWAYS** on. Alternate C2 and G2 without overlapping. Listen for the pitch sliding between the notes. Return **GLIDE** to 0 ms to hear a direct jump.

### TUNING & MPE side

![Scale, reference pitch and MPE settings](../../screens/tuning.jpg)

[Numbered Tuning controls](../controls/tuning.md)

- In **SCALE**, open the **TYPE** list to choose the allowed notes. Tap a white or black key on the on-screen piano to set **KEY**. The highlighted key shows the root. To set it from a pad or key, stop playback, tap **ACTIVATE SCALE INPUT** and play a note. The note sets **KEY** without sounding. Tap **KEY MODE · TAP TO DISARM** to play normally while stopped.
- During playback or recording, **Paused - stop to set KEY** appears and notes play normally. Stop to resume root selection. **Paused - transport unknown** means the MPC has not confirmed that playback is stopped. Notes still play and you can choose **KEY** on screen.
- **Conform** moves incoming pitches to the nearest scale note. **Mark only** keeps the original pitches.
- In **TUNING**, tap **12-TET**, **Pythagorean**, **Just intonation** or **User file** to select a temperament. User file uses Scala tuning already stored in the preset. Turn **A4 HZ** to change the reference from 400 to 480 Hz. Double-tap the dial to open a larger knob with the current frequency. Tap outside it to return. The default is 440 Hz.
- Standalone MPC uses local tuning. External MTS-ESP and NOTE-ON controls are unavailable.

**Try A minor.** Set **KEY** to A and **TYPE** to Natural Minor. Alternate C and C♯ in **Mark only**, then switch to **Conform**. C stays in tune with the scale. C♯ moves to a neighbouring scale note. Return to Chromatic for unrestricted playing.

**External MPE controller.** Enable **MPE** and match **MPE BEND** to your controller's per-note bend range (1–96 semitones, default 48). Tap one of the three rows under **XYZ TO MACROS**.

- **Off** leaves the macros under knob control.
- **XYZ TO MACROS 1, 2, 3** sends X to Macro 1, Y to Macro 2 and Z to Macro 3.
- **YZ TO MACROS 1, 2** sends Y to Macro 1 and Z to Macro 2.

**Y TO WHEEL** sends Y to the modulation wheel, **BEND TO X** maps pitch bend to X, and **Y BIPOLAR** lets Y move both ways around centre. Turning MPE off releases the macros to their knobs and restores the last CC1 wheel value. Turning it back on reuses the saved expression settings.

### Pad pressure (MPC XL pads)

For the built-in pads, turn **Full Level** off. Use [pad pressure](../mpce-pads.md#using-pad-pressure) to control a single preset or apply the same filter response across presets.

## Voice control

![Voice sequence with eight steps and six selectable rows](../../screens/voice.jpg)

[Numbered Voice controls](../controls/voice.md)

Each new note advances one step. A chord takes one step per note. The sequence wraps after **LENGTH** and restarts from step 1 when plugin audio starts again, for example after loading a project.

**Try alternating stereo positions.** With **Init** loaded and stereo monitoring, open **Voice**, turn **ENABLE** on and set **LENGTH** to 2. Choose **PAN** and set step 1 to −40% and step 2 to +40%. Leave **OSC A** selected under **PAN / DETUNE TARGETS**. Play the same short note four times. Each strike should switch sides. Turn **ENABLE** off to compare.

- **STEP** selects which of the eight steps the Q-Link edits. **ROW** selects PAN, DETUNE, CUTOFF, ENV, MOD 1 or MOD 2. Turn the knob for the step you want to change, or use Q4 for the selected step. The strip below shows all six values for the selected step.
- **PAN**, **CUTOFF**, **ENV** (envelope time), **MOD 1** and **MOD 2** range from −100 to +100%. **DETUNE** ranges from −100 to +100 cents. Zero is neutral.
- **RANDOM** varies PAN, CUTOFF and ENV by 0–100% and DETUNE by 0–100 cents. **10× DETUNE** multiplies its range by ten.
- **SCALING** adjusts envelope and LFO timing from 25 to 400%, default 100%. Under **LFO MODE**, tap **Percent** to scale **LFO TIME** or **Rate** to scale **LFO RATE**. At 200%, Percent doubles the cycle length and Rate doubles the speed.
- **PAN / DETUNE TARGETS** selects Osc A–D and Noise independently. All start on. These switches apply only to sequenced and random pan and detune. Shared cutoff, envelope and LFO scaling and the Voice Mod sources remain active.
- **ENABLE** bypasses all Voice processing when off, including Voice Index, Voice Mod 1 and Voice Mod 2 routes and auxiliary assignments. The other controls lock. Turn it back on to restore your settings and routes.

[Mod matrix](mod-matrix.md) · [Device limits](../quality-and-devices.md) · [User manual](../README.md)
