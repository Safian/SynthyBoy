# Quality and devices

[User manual](README.md) · [Installation](INSTALL.md) · [MPCe pads](mpce-pads.md) · [Limitations and troubleshooting](en/support.md)

For other models, see [supported hardware](INSTALL.md#supported-hardware) and [device profiles](../MPC.md#quality-profile-per-device).

## At a glance

| | MPC XL | MPC Key 61 |
| :--- | :--- | :--- |
| Voices (polyphony) | **16** | **8** |
| Unison voices per oscillator | up to **16** | up to **3** |
| Effects | no chain budget | [chain budget](#heavy-effects-on-gen-1-mpc-key-61) |
| Wavetable warp quality | 4× oversampled | 2× oversampled |
| Spectral morph update rate | full (about every 6 ms) | half (about every 12 ms) |
| Pad pressure | per-pad pressure from the MPCe pads (see [MPCe pads](mpce-pads.md)) | keyboard aftertouch (see [Tips for the Key 61](#tips-for-the-key-61)) |

The XL can sustain denser chords and unison sounds, with cleaner extreme wavetable warps.

## Projects move between devices

Each device applies its own playback limits. Lower voice counts or bypassed effects leave the stored settings intact. Check [project compatibility](../VERSIONS.md#presets-and-projects) before switching versions.

## Heavy effects on Gen 1 (MPC Key 61)

The [chain-order FX budget](../dsp-knowledge/fx-budget.md) can bypass later effects, keeping their settings and applying loudness compensation. Reverb, Flanger, Hyper/Dimension, Bode and Convolve have provisional cost estimates on Gen 1. If a busy patch crackles, reorder or bypass effects.

Splitters always run. The Reverb page's **FORCE ALL** exempts every Reverb in all racks of this instrument. It is saved with the preset and uses processing time that would otherwise be available for voices.

## Reduce overload

1. Replay the busiest chord with the sustain pedal released. If notes return, shorten the amp envelope release or reduce chord overlap.
2. If you hear crackles, lower unison on one oscillator at a time. Listen for a loss of width before changing another source.
3. Bypass expensive effects individually and compare at matched levels. On Key 61, check Reverb **FORCE ALL** and put essential effects earlier in the chain.
4. If only one oscillator is silent, check [its content files](factory-content.md#when-files-are-missing) and [mixer routing](en/mixer.md) before lowering quality.

## Factory presets that sound different on the Key 61

Where the Key 61 bypasses an effect that falls beyond the FX budget, the preset loses that effect's character.

- **Unison cap.** Sixteen presets ask for more than 3 unison voices per oscillator and play with 3 on the Key 61. They stay in tune and punchy but sound leaner. This list has no level makeup, so some come out a little quieter and some a little louder:
  Fat Reese (5), Reese Dual Phase Bass (5), Cosmic Drift Lead (4), Hyper Saw Lead (7), Triple Fifth Lead (5), Diffusor Cloud Pad (5), Ethereal Glass (4), Frozen Aurora (5), Harmonic Cloud (8), Infinite Horizon (7), Lush Analog Pad (6), Space Odyssey Pad (5), Tri-Band Split Texture (5), Velvet Strings (6), Vintage Brass Pad (4), Pizzicato Strings (4). The number in brackets is how many unison voices the preset asks for.
- **Voice stealing.** Long releases and the sustain pedal can exhaust eight voices quickly. Released voices go first, then sustained voices. [STEAL](en/master-and-voice.md#main-side) sets note priority.

The full preset list is in [Factory sounds](factory-sounds.md).

## Tips for the Key 61

- Switch off the [Q-Link status pop-up](INSTALL.md#key-61-switch-off-the-q-link-status-pop-up) if touching a knob flickers.
- Route the Key 61 keybed's **Aftertouch** to a macro or Filter 1 Cutoff in the [Mod matrix](en/mod-matrix.md).
- For **OVERSAMPLE 4X** on Gen 1, see [Master quality controls](en/master-and-voice.md#main-side).
