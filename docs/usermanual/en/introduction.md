# Introduction: first start and the screen

SynthyBoy is a synthesizer plugin for Akai MPC hardware. This page shows what is inside, how to start it and how the screen is laid out.

## What it is

- **Sound sources:** four oscillators (A to D), each playing a wavetable, a multisample instrument, a sample, grains or a spectrum, or a built-in Sub waveform; and a noise generator.
- **Shaping:** two filters, six envelopes, ten LFOs and four random LFOs, sixteen macros and a 64-slot modulation matrix.
- **Finishing:** 16 effects with three band splitters, and a master section with tuning, MPE and voice control.
- **Content:** [Factory programs](presets.md#program-list) ([Factory sounds](../factory-sounds.md)) plus the accompanying sound files ([Factory content](../factory-content.md)).

## First start

[Install and open the instrument](../INSTALL.md#loading-on-a-plugin-track), then [choose a preset](presets.md#browsing-presets). For a blank page, see [troubleshooting](support.md#troubleshooting).

## The screen

The screen is 1280 x 800 pixels and touch sensitive.

- **Header** (top): the track, the plugin and the PRESET field. Drawn by the MPC.
- **Tab bar** (bottom): the MPC's function keys. Drawn by the MPC.
- **Plugin area** (1280 x 628 pixels between the header and tab bar): host-rendered controls with [SynthyBoy's live graphics](../../dsp-knowledge/mpc-display.md).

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
