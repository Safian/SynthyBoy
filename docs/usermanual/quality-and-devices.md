# Quality and devices

[User manual](README.md) · [Installation](INSTALL.md) · [MPCe pads](mpce-pads.md) · [Limitations and troubleshooting](en/support.md)

The same preset runs on every supported MPC, but not every MPC has the same processing power. SynthyBoy detects the model it runs on and picks a quality level to match. This page is the one place that lists what each device gets.

The **MPC XL** and the **MPC Key 61** have been tuned and tested. Any other model, or one whose name cannot be read, gets the Key 61 settings.

## At a glance

| | MPC XL | MPC Key 61 (and other models) |
| :--- | :--- | :--- |
| Voices (polyphony) | **16** | **8** |
| Unison voices per oscillator | up to **16** | up to **3** |
| Effects | all 16 | 5 heavy effects skipped (see below) |
| Wavetable warp quality | 4× oversampled | 2× oversampled |
| Spectral morph update rate | full (about every 6 ms) | half (about every 12 ms) |
| Internal maths | exact | fast approximations in some DSP functions |
| Pad pressure | per-pad pressure from the MPCe pads (see [MPCe pads](mpce-pads.md)) | keyboard aftertouch (see [Tips for the Key 61](#tips-for-the-key-61)) |

What this means in practice: chords and detuned supersaws are denser on the XL, and a two-handed chord with the sustain pedal steals the oldest notes sooner on the Key 61. Extreme wavetable warps are cleaner on the XL.

## Projects move between devices

Presets and projects store only your knob positions, modulation routes and musical settings. No device limit is written into them. Each device applies its own limits when it plays: a chord can lose a voice sooner on the Key 61, and a skipped effect changes the sound. Nothing is lost, and the same project on an XL sounds complete again.

## Effects the Key 61 skips

| Effect | What is missing |
| :--- | :--- |
| **Reverb** | the room and tail (see **FORCE ON** below) |
| **Convolve** | cabinet, plate and room impulse responses |
| **Bode** | the frequency shifter |
| **Hyper/Dimension** | the detuned widening and stereo expansion |
| **Flanger** | the comb-delay sweep |

**FORCE ON.** The Reverb page has a **FORCE ON** switch. Turn it on to run the reverb on the Key 61 anyway. It is saved with the preset. The reverb uses processing time, so you can play fewer demanding voices before crackles.

Chorus, Delay, Distortion, Compressor, EQ, FX Filter, Phaser, Utility and the three splitters run on both devices. On the Key 61 these ordinary effects share a budget of about 35 percent of the processing time, in chain order, so a very long chain can bypass its last effects. Splitters and a forced reverb always run. See [FX](en/fx.md).

## Factory presets that sound different on the Key 61

Where the Key 61 skips an effect, the engine raises the level so the preset stays about as loud as on the XL. The character of the missing effect is still missing.

- **Convolve** (cabinet or room character): Reese Dual Phase Bass, Dusty Rhodes Keys, Marimba Layer Keys, Frozen Pluck Drone, Glass Ping Pluck, Glass Zone Bells, Breakbeat Slice Keys, Reverse Gong Swell, Vowel Scrub Choir. They sound drier and plainer.
- **Bode** (frequency-shifting wash): Bode Barber Riser, Bode Shifter Drone.
- **Hyper/Dimension** (stereo width): Hyper Dimension Pad, Triple Fifth Lead. The stereo image is narrower.
- **Reverb**: most presets (137 of the 184) switch the reverb on, so many sounds are drier on the Key 61 unless FORCE ON is used. Pads that lean on a big hall, such as Cathedral Choir, Ethereal Glass, Infinite Horizon and Starlight Shimmer, lose their tails.
- **Unison cap.** Sixteen presets ask for more than 3 unison voices per oscillator and play with 3 on the Key 61. They stay in tune and punchy but sound leaner. This list has no level makeup, so some come out a little quieter and some a little louder (for example Lush Analog Pad and Infinite Horizon about 2 to 3 dB quieter, Hyper Saw Lead about half a dB louder):
  Fat Reese (5), Reese Dual Phase Bass (5), Cosmic Drift Lead (4), Hyper Saw Lead (7), Triple Fifth Lead (5), Diffusor Cloud Pad (5), Ethereal Glass (4), Frozen Aurora (5), Harmonic Cloud (8), Infinite Horizon (7), Lush Analog Pad (6), Space Odyssey Pad (5), Tri-Band Split Texture (5), Velvet Strings (6), Vintage Brass Pad (4), Pizzicato Strings (4). The number in brackets is how many unison voices the preset asks for.
- **Voice stealing.** With 8 voices, big chords (9 or more notes) or held chords with the sustain pedal steal the oldest notes. Slow pads with long releases show it most.

The full preset list is in [Factory sounds](factory-sounds.md).

## Output level and limiter (all devices)

The output stage starts at 0 dB with **LIMIT** off. With LIMIT on, the Master page adds 3 ms of look-ahead and holds the peaks under −0.5 dBFS. See [Master and voice control](en/master-and-voice.md).

## Tips for the Key 61

1. **Bring back a missing reverb.** Turn on **FORCE ON** on the **FX** tab, Reverb page, and watch the voice count.
2. **Convolve character.** Add a track insert effect of the MPC itself if you want the cabinet colour back.
3. **Quiet the Q-Link pop-up.** If the picture flickers when you touch a knob, switch off the Key 61's Q-Link status pop-up (see [Installation](INSTALL.md#key-61-switch-off-the-q-link-status-pop-up)).
4. **Use key aftertouch.** The Key 61 keybed sends channel aftertouch. Route **Aftertouch** to a Macro or to Filter 1 Cutoff on the [Mod matrix](en/mod-matrix.md) for expressive control.
5. **OVERSAMPLE 4X.** The **OVERSAMPLE 4X** switch on the [Master](en/master-and-voice.md) page remains toggleable on Gen 1 MPC models (such as the MPC Key 61), where this feature is still under performance testing and may limit polyphony or cause crackles on busy patches.
