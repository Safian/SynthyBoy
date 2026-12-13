# Quality and devices

[User manual](README.md) · [Installation](INSTALL.md) · [MPCe pads](mpce-pads.md) · [Limitations and troubleshooting](en/support.md)

The [MPC device profile](../MPC.md#quality-profile-per-device) sets the processing limits below.

See [supported hardware](INSTALL.md#supported-hardware) for tested models.

## At a glance

| | MPC XL | MPC Key 61 (and other models) |
| :--- | :--- | :--- |
| Voices (polyphony) | **16** | **8** |
| Unison voices per oscillator | up to **16** | up to **3** |
| Effects | no chain budget | [chain budget](#heavy-effects-on-gen-1-mpc-key-61) |
| Wavetable warp quality | 4× oversampled | 2× oversampled |
| Spectral morph update rate | full (about every 6 ms) | half (about every 12 ms) |
| Internal maths | exact | fast approximations in some DSP functions |
| Pad pressure | per-pad pressure from the MPCe pads (see [MPCe pads](mpce-pads.md)) | keyboard aftertouch (see [Tips for the Key 61](#tips-for-the-key-61)) |

What this means in practice: chords and detuned supersaws are denser on the XL, and a two-handed chord with the sustain pedal steals the oldest notes sooner on the Key 61. Extreme wavetable warps are cleaner on the XL.

## Projects move between devices

Presets and projects store only your knob positions, modulation routes and musical settings. No device limit is written into them. Each device applies its own limits when it plays: a chord can lose a voice sooner on the Key 61, and a skipped effect changes the sound. Nothing is lost, and the same project on an XL sounds complete again.

## Heavy effects on Gen 1 (MPC Key 61)

The [chain-order FX budget](../dsp-knowledge/fx-budget.md) can bypass later effects, keeping their settings and applying loudness compensation. Reverb, Flanger, Hyper/Dimension, Bode and Convolve have provisional cost estimates on Gen 1. If a busy patch crackles, reorder or bypass effects.

Splitters always run. The Reverb page's **FORCE ON** exempts Reverb too. It is saved with the preset and uses processing time that would otherwise be available for voices.

## Factory presets that sound different on the Key 61

Where the Key 61 bypasses an effect that falls beyond the FX budget, the preset loses that effect's character.

- **Unison cap.** Sixteen presets ask for more than 3 unison voices per oscillator and play with 3 on the Key 61. They stay in tune and punchy but sound leaner. This list has no level makeup, so some come out a little quieter and some a little louder:
  Fat Reese (5), Reese Dual Phase Bass (5), Cosmic Drift Lead (4), Hyper Saw Lead (7), Triple Fifth Lead (5), Diffusor Cloud Pad (5), Ethereal Glass (4), Frozen Aurora (5), Harmonic Cloud (8), Infinite Horizon (7), Lush Analog Pad (6), Space Odyssey Pad (5), Tri-Band Split Texture (5), Velvet Strings (6), Vintage Brass Pad (4), Pizzicato Strings (4). The number in brackets is how many unison voices the preset asks for.
- **Voice stealing.** With 8 voices, big chords (9 or more notes) or held chords with the sustain pedal steal the oldest notes. Slow pads with long releases show it most.

The full preset list is in [Factory sounds](factory-sounds.md).

## Tips for the Key 61

- Switch off the [Q-Link status pop-up](INSTALL.md#key-61-switch-off-the-q-link-status-pop-up) if touching a knob flickers.
- Route the Key 61 keybed's **Aftertouch** to a macro or Filter 1 Cutoff in the [Mod matrix](en/mod-matrix.md).
- For **OVERSAMPLE 4X** on Gen 1, see [Master quality controls](en/master-and-voice.md#main-side).
