# What it is, the first start, the screen

Chapters 1 to 3 of the [user guide](../SynthyBoy-MPC-User-Guide.md). Checked against `skin/TUI.json`, `shell-mpc/overlay/overlay_layout.h` and `docs/MPC.md`. Host menu paths are from the Akai manuals and are marked *to confirm*.

## What it is

SynthyBoy is a synthesizer plugin for Akai MPC hardware. It has three oscillator sections (A, B, C) that each play wavetables, a multisample instrument, a sample, grains or a spectrum, plus a sub-type and a noise generator. It also has two filters, six envelopes, ten LFOs and four random LFOs, eight macros, a 64-slot modulation matrix, 16 effects with three band splitters, and a master section with tuning, MPE and voice control. The plugin comes with 184 factory presets.

**One plugin, two hardware generations.** The plugin is built for the first generation of standalone MPC hardware (32-bit ARMv7, the MPC Key 61 and other 32-bit models) and for the second generation (64-bit AArch64, the MPC XL). Each release has two packages, one per architecture; the MPC loads the one that fits its hardware.

**Tested devices.** The plugin was developed and tried on the **MPC Key 61** (MPC OS 3.10.1.12) and on the **MPC XL** (MPC OS 3.10.1.12). It has not been tried on other MPC models. MPC OS 3.10.1 or later is required.

**Where the two generations differ:**
- Q-Link knobs: four knobs and a bank button on the Key 61; sixteen knobs on the XL ([Controls](controls.md)).
- The Q-Link Status pop-up appears on the Key 61 only ([Limitations](support.md)).
- Sound quality: 8 voices, at most 3 unison voices and five effects skipped on the Key 61; 16 voices, up to 16 unison voices and all effects on the XL ([Quality and devices](../quality-and-devices.md)).
- Pads with pressure: XL only ([MPCe pads](../mpce-pads.md)).

**The display layer is experimental.** The MPC does not let a plugin draw its own screens. SynthyBoy draws its pages on a separate display layer above the MPC's own picture. The MPC's header and tab bar stay the MPC's own. A firmware update, a host pop-up over the page or the MPC dimming its screen can make the plugin's picture disappear for a while. The sound is not affected.

## First start

Install the plugin folder as described in [INSTALL.md](../INSTALL.md). Then:

1. Make a plugin track and choose SynthyBoy as its plugin. *To confirm on the device: the exact menu path of the host's plugin list.*
2. Choose a preset from the **PRESET** field of the plugin header. Program 0 is **Init**; the other 184 presets follow in the list.
3. Open the plugin's pages: they appear in the area between the MPC's header and its tab bar (see below). If you see only a dark empty area, check [Troubleshooting](support.md).

A project saved with an older version of the plugin keeps the old Q-Link map of its track until the plugin is inserted on the track again ([Limitations](support.md)).

## The screen

The screen is 1280 x 800 pixels and touch sensitive.

- **Header** (top): the track, the plugin and the PRESET field. Drawn by the MPC.
- **Tab bar** (bottom): the MPC's function keys. Drawn by the MPC.
- **Plugin area** (between them, 1280 x 628 pixels): drawn by SynthyBoy. All the pictures in this guide show this area.

**Function keys and pages.** SynthyBoy has ten function keys, and each one opens one or more pages. Pressing a function key shows its first page; pressing it again steps to its next page (the dots under the key show how many there are). The table below follows the skin's key order.

| Function key | Pages (in stepping order) | Chapter |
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

There are **37 pages** in all. Each Envelope and LFO page is one envelope or LFO; a row of buttons on the page chooses which one. *To confirm on the device: the tab labels shown by the MPC's tab bar, which depend on its firmware.*

**Plugin instances.** Up to 16 instances can draw their pages on the screen. Only the instance whose page is on screen is drawn; the picture follows the track you are looking at.
