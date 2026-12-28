# MPCe pad pressure

Use finger pressure after striking a pad to change the sound of one held note. On MPC XL, start with **Full Level** off. On the Key 61 keyboard, use the [Aftertouch source](quality-and-devices.md#tips-for-the-key-61) for channel pressure.

## Using pad pressure

![Master page with the pad pressure controls](../screens/master.jpg)

[Find PAD PRESS and PAD](controls/master.md#13-pad-press)

**Try it.** Choose **Init**, open **Filter**, switch Filter 1 on and lower **Cutoff** to about 300 Hz. Open **Master** and turn **PAD PRESS** on. Set **PAD** to 35%. Hold two different pads, then press harder on just one. Listen for that note getting brighter as Filter 1 opens.

- **Across presets.** PAD PRESS starts off. PAD sets the depth from 0 to 100%, default 35%. At maximum depth and pressure, the cutoff can rise by 36 semitones. Both controls stay with the project when you change sounds.
- **Ready to play.** Pressure is part of every [factory sound](factory-sounds.md). Start with **CyberShark**, **Funky Raccoon** or **Submarine Window**.
- **For one preset.** [Add a route](en/modulation.md#making-a-route) from **Poly Aftertouch** to Filter 1 Cutoff or Oscillator Frame. This unipolar source changes a per-voice destination on the pressed note. With a Poly Aftertouch route to Filter 1 Cutoff active, the project-wide offset is suppressed to avoid applying pressure twice. Use the [slot editor](en/mod-matrix.md#the-slot-page-edit) to shape the response.

## Host messages

On the tested MPC XL plugin track, each held pad sends polyphonic pressure on MIDI channel 1 when **Full Level** is off. Turning it on fixes the velocity and stops pressure. Pad gestures did not send X/Y, CC 74, pitch bend, channel pressure or MPE channel rotation to the plugin. **Record Pad XY Events** applies to internal drum tracks. For an external MPE controller, see [Tuning and MPE](en/master-and-voice.md#tuning--mpe-side).

**If pressure is missing**

1. Check **Full Level** and **Preferences → General → Enable Pads User Level By Default**. In Pad Perform, enable **Use Aftertouch** when needed.
2. Watch the **Velocity & Aftertouch** meters under **Preferences → Hardware**. Adjust **Pad Threshold**, **Pad Sensitivity** and **Pad Curve**. Curve A is linear. B through D are exponential.
3. If pressure works live but disappears on playback, enable **Preferences → Sequencer → Record Pad Aftertouch Events** and record the phrase again.

## Patch starting points

Set each modulation source below to **Poly Aftertouch** and adjust the amounts to suit the patch.

| Patch | Starting settings | Pressure targets |
| --- | --- | --- |
| Bass | Saw, one voice, 24 dB low-pass at 350 Hz and 15% resonance, amp ADSR 0 ms / 450 ms / -16 dB / 120 ms | Filter 1 Resonance +45%, Distortion Drive +30% |
| Lead | Vocal or saw wavetable, five unison voices at 10% detune, 12 dB low-pass at 1.2 kHz | Filter 1 Cutoff +50%, Osc A Unison Detune +35%, Osc A Morph Amount +40% |
| Pad | Brightening wavetable at its first frame, Ladder low-pass at 900 Hz, Hall reverb with DECAY 45% and mix 20% | Osc A Frame +60%, Reverb Mix +35% |
| Pluck | Triangle or pulse, 24 dB low-pass at 600 Hz, amp ADSR 0 ms / 160 ms / -inf dB / 100 ms | Env 1 Decay +50%, Filter 1 Cutoff +40% |
| Echo | Delay at 3/16, feedback 30%, mix 40%. Route a 1.5 Hz sine LFO to pitch or delay offset in one slot. | Delay Feedback +55%, LFO 1 Rate +45%, depth of the LFO slot +40% |

[Modulation](en/modulation.md) · [Master and voice control](en/master-and-voice.md) · [User manual](README.md)
