# Master and voice control

Use **Master** for the overall level, pitch, glide and note priority. Press the same function key again to reach **Tuning** and then **Voice**. Tuning sets the scale and expression inputs. Voice changes the character of successive notes.

## Master

### MAIN side

![Master output, pitch, voices and glide](../../screens/master.jpg)

[Numbered Master controls](../controls/master.md)

**Output.** Play the loudest chord in your part and watch the two level bars. They show what the plugin hands to the MPC, after **VOLUME** and **LIMIT**. If **CLIP** lights up, lower **VOLUME**, tap **CLIP** to clear it and repeat the chord.

- **VOLUME** ranges from −60 to +6 dB and starts at −9 dB.
- **WIDTH** sets the stereo width of the whole sound: 0% is mono. **UNI SPREAD** sets how far the unison voices of an oscillator are spread. Both range from 0 to 100% and start at 100%.
- **LIMIT** is off by default. Turning it on adds 3 ms of look-ahead and caps plugin peaks at −0.5 dBFS, marked by a line on the bars. The factory sounds keep four-note chords below full scale at any velocity; chords of six or more notes can pass it, so turn **LIMIT** on or lower **VOLUME** for those. Check levels again after any MPC effects.
- **NO SMOOTHING** makes parameter changes immediate. The preset stores this switch.
- **OVERSAMPLE 2X** can clean up high notes of a wavetable without a warp, at an extra processing cost. A warped wavetable always runs at twice the rate. If a busy patch crackles on Key 61, switch it off and compare the same phrase.

**Pitch and bend.** Use **TUNE** for fine adjustment (±100 cents) and **TRANSPOSE** for whole semitones (±48). **UP** and **DOWN** set the pitch-bend range, 0–24 semitones each, starting at 2. Try 2 up and 12 down for a small upward bend and an octave dive.

**Voices.** Each cell in the window is one voice your MPC can play. Lit cells sound, outlined cells are free, dim cells lie above **POLY**. **POLY** requests 1–32 simultaneous voices and starts at 16. The [device limit](../quality-and-devices.md#at-a-glance) still applies.

| Control | What to listen for |
| --- | --- |
| KEEP | Choose which held notes survive at the voice limit: **Newest**, **Oldest**, **Highest**, **Lowest** or **Velocity** (harder strikes). Released voices go first, followed by notes held only by the sustain pedal. |
| SAME NOTE | Tap **Steal** to replace a repeated pitch, **Stack** to let both strikes sound or **Ignore** to skip the new strike. |
| AT LIMIT | Play past the voice limit. **Kill** fades out a voice and starts the new note on a spare voice when available. **Steal** reuses the chosen voice. Dimmed while **NOTE** legato is on with **POLY** at 1. |
| VEL | Compare soft and hard strikes. The range is −100 to +100%, starting at +100%. |
| PAD PRESS, PAD | [Open Filter 1 with pad pressure](../mpce-pads.md#using-pad-pressure). |

**Glide.** **GLIDE** sets the slide time from 0 to 8,000 ms. **SLOPE** shapes the slide from −100 to +100%: above 0 it moves fast first, below 0 it waits and then hurries, and at the ends it is almost a jump. The window draws the path from the last note to the new one. **ALWAYS** applies the slide to detached notes as well. **SCALED** treats the time as the time per octave, so wider intervals take longer. All three are dimmed while there is no glide.

**Legato.** Overlap notes to hear the difference. With **POLY** at 1, **NOTE** carries the sounding voice on to the new key without restarting its envelopes. With more voices every key keeps sounding. **PHASE** passes the oscillator phase on and needs **POLY** above 1.

**Try a sliding bass.** Load **Init**, set **POLY** to 1, **GLIDE** to 120 ms and **ALWAYS** on. Alternate C2 and G2 without overlapping. Listen for the pitch sliding between the notes. Return **GLIDE** to 0 ms to hear a direct jump.

### TUNING & MPE side

![Scale, reference pitch and MPE settings](../../screens/tuning.jpg)

[Numbered Tuning controls](../controls/tuning.md)

- Choose the allowed notes in the scale list at the top right. The keys of the scale are lit. Tap a key of the on-screen piano to set the root, marked **ROOT**. To set it from a pad or key, stop playback, tap **SCALE FROM THE PADS** and play a note. The note sets the root without sounding. Tap the lit button again to play normally while stopped.
- During playback or recording, **Paused - stop to set KEY** appears and notes play normally. Stop to resume root selection. **Paused - transport unknown** means the MPC has not confirmed that playback is stopped. Notes still play and you can choose the root on screen.
- Under **OTHER KEYS**, **CONFORM** moves incoming pitches to the nearest scale note and **MARK ONLY** keeps the original pitches. It is dimmed while the scale is Chromatic.
- Under **TUNING**, tap **12-TET**, **PYTHAGOREAN**, **JUST** or **USER FILE** to select a temperament. The bars under the piano show how many cents each note is from equal temperament. User file uses Scala tuning already stored in the preset. Turn **A4 HZ** to change the reference from 400 to 480 Hz. Double-tap the dial to open a larger knob with the current frequency. Tap outside it to return. The default is 440 Hz.
- Standalone MPC uses local tuning.

**Try A minor.** Tap A on the piano and choose Natural Minor. Alternate C and C♯ with **MARK ONLY**, then switch to **CONFORM**. C stays in tune with the scale. C♯ moves to a neighbouring scale note. Return to Chromatic for unrestricted playing.

**External MPE controller.** Enable **MPE** and match **BEND** to your controller's per-note bend range (1–96 semitones, default 48). Tap one of the three rows under **MACROS FROM XYZ**.

- **OFF** leaves the macros under knob control.
- **X Y Z TO MACRO 1 2 3** sends X to Macro 1, Y to Macro 2 and Z to Macro 3.
- **Y Z TO MACRO 1 2** sends Y to Macro 1 and Z to Macro 2.

**Y TO WHEEL** sends Y to the modulation wheel, **BEND TO X** maps pitch bend to X, and **Y BIPOLAR** lets Y move both ways around centre. Turning MPE off releases the macros to their knobs and restores the last CC1 wheel value. Turning it back on reuses the saved expression settings.

### Pad pressure (MPC XL pads)

For the built-in pads, turn **Full Level** off. Use [pad pressure](../mpce-pads.md#using-pad-pressure) to control a single preset or apply the same filter response across presets.

## Voice control

![Voice sequence with eight steps and six selectable rows](../../screens/voice.jpg)

[Numbered Voice controls](../controls/voice.md)

Each new note advances one step. A chord takes one step per note. The sequence wraps after **LENGTH** and restarts from step 1 when plugin audio starts again, for example after loading a project.

**Try alternating stereo positions.** With **Init** loaded and stereo monitoring, open **Voice**, turn the power button on and set **LENGTH** to 2. Under **SHOW** choose **PAN** and drag step 1 to 40L and step 2 to 40R. Leave only **OSC A** lit under **PAN AND DETUNE ACT ON**. Play the same short note four times. Each strike should switch sides. Turn the power button off to compare.

- The window shows the eight steps of one row; **SHOW** picks it: PAN, DETUNE, CUTOFF, ENV, MOD 1 or MOD 2. Tap a column to select its step, drag up or down to set its value. Steps beyond **LENGTH** are dim and a dot marks the steps that sound. Under **SEQUENCE** the **STEP** field selects a step too. The **STEP** dial at the bottom left, captioned with the shown row, sets its value. On the Q-Links: step, row, length and value.
- **PAN**, **CUTOFF**, **ENV** (envelope time), **MOD 1** and **MOD 2** range from −100 to +100%. **DETUNE** ranges from −100 to +100 cents. Zero is neutral.
- **RANDOM** gives every oscillator, envelope and filter its own variation per note. PAN at 50% already spreads over the whole width. DETUNE is set in cents, up to 200. CUTOFF only closes the filter, at 100% by up to half of the knob's way. ENV at 100% gives half to double times.
- **TIME SCALE** adjusts envelope and LFO timing from 10 to 1000%, default 100%. At 200% an envelope or LFO cycle takes twice as long. **FREE** takes the LFO value as it is; **SNAP** moves it to the nearest whole ratio (2, 3, 4 up to 8 times as long or as fast, with 2/3, 3/4, 4/3 and 3/2 between).
- **PAN AND DETUNE ACT ON** selects Osc A–D and Noise independently. All start on. These switches apply only to sequenced and random pan and detune. Shared cutoff, envelope and LFO scaling and the Voice Mod sources remain active.
- The power button beside the title bypasses all Voice processing when off, including Voice Index, Voice Mod 1 and Voice Mod 2 routes and auxiliary assignments. The other controls lock. Turn it back on to restore your settings and routes.

[Mod matrix](mod-matrix.md) · [Device limits](../quality-and-devices.md) · [User manual](../README.md)
