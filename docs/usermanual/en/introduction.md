# Introduction: first start and the screen

SynthyBoy is a synthesizer plugin for Akai MPC hardware. This page shows what is inside, how to start it and how the screen is laid out.

## What it is

- **Sound sources:** four oscillators (A to D), each playing a wavetable, a multisample instrument, a sample, grains or a spectrum, or a built-in Sub waveform; and a noise generator.
- **Shaping:** two filters, six envelopes, ten LFOs and four random LFOs, eight macros and a 64-slot modulation matrix.
- **Finishing:** 16 effects with three band splitters, and a master section with tuning, MPE and voice control.
- **Content:** 184 factory presets ([Factory sounds](../factory-sounds.md)) plus wavetables, samples and impulse responses ([Factory content](../factory-content.md)).

**Two hardware generations.** Each release has two packages: `armv7` for the MPC Key 61 and other 32-bit models, and `aarch64` for the MPC XL. The MPC XL has more processing power, so it plays more voices and runs every effect; see [Quality and devices](../quality-and-devices.md). The Key 61 has four Q-Link knobs and the XL sixteen ([Controls](controls.md)), and only the XL has pressure-sensitive pads ([MPCe pads](../mpce-pads.md)).

**Tested devices.** SynthyBoy was developed on the **MPC Key 61** and the **MPC XL**, both with MPC OS 3.10.1.12. It has not been tried on other models. MPC OS 3.10.1 or later is required.

**The display layer is experimental.** The MPC does not let a plugin draw its own screens, so SynthyBoy draws its pages on a separate layer above the MPC's picture. The MPC's header and tab bar stay the MPC's own. A firmware update, a host pop-up over the page or the MPC dimming its screen can make the plugin's picture disappear for a while; the sound is not affected. See [Limitations](support.md).

## First start

1. [Install](../INSTALL.md) the plugin folder.
2. Make a plugin track and choose SynthyBoy as its plugin.
3. Choose a preset in the **PRESET** field of the plugin header. Program 0 is **Init**; the 184 factory presets follow.
4. Open the plugin's pages from the tab bar. They appear between the MPC's header and tab bar. If you see only a dark empty area, check [Troubleshooting](support.md#troubleshooting).

## The screen

The screen is 1280 x 800 pixels and touch sensitive.

- **Header** (top): the track, the plugin and the PRESET field. Drawn by the MPC.
- **Tab bar** (bottom): the MPC's function keys. Drawn by the MPC.
- **Plugin area** (between them, 1280 x 628 pixels): drawn by SynthyBoy. The pictures in this manual show this area.

**Function keys and pages.** SynthyBoy has ten function keys, each opening one or more pages. Press a key to see its first page; press it again to step to the next one (the dots under the key show how many there are).

| Function key | Pages, in stepping order | Chapter |
| :--- | :--- | :--- |
| Play | Play, Macros | [Play and Macros](play-and-macros.md) |
| Osc | Osc A, Osc B, Osc C, Osc D, Noise | [Oscillators](oscillators.md) |
| Env | Env 1 to Env 6 | [Envelopes](envelopes.md) |
| LFO | LFO 1 to LFO 8 | [LFOs](lfos.md) |
| LFO (second key) | LFO 9, LFO 10, RND 1 to RND 4 | [LFOs](lfos.md) |
| FX | FX | [FX](fx.md) |
| Mix | Mixer | [Mixer](mixer.md) |
| Filter | Filter 1, Filter 2, Note, Velo | [Filters](filters.md) |
| Mod | Mod | [Mod matrix](mod-matrix.md) |
| Master | Master, Tuning, Voice | [Master and voice control](master-and-voice.md) |

That makes 37 pages. Each Envelope and LFO page shows one envelope or LFO; a row of buttons on the page chooses which one.

Up to 16 plugin instances can draw their pages. Only the instance whose page is on screen is drawn, and the picture follows the track you are looking at.

Next: [Controls](controls.md), then the chapters in the [manual index](../README.md).
