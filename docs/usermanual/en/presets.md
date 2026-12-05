# Presets and factory sounds

Counts are measured on `content/presets` and checked against the state format in `core/include/synthyboy/state.h` (`kStateVersion` 6).

## Program list

Program 0 is **Init**. The factory pack adds **184 presets** in six categories: Bass 34, FX 21, Keys 29, Lead 37, Pad 40 and Pluck 23. The list is flat, ordered by category and then by name.

Before saving a preset or project, read the [alpha project compatibility notice](../../VERSIONS.md#presets-and-projects).

Each preset is a `.sbpreset` file with a `synthyboy-state` version 6 document. A project keeps the preset by name: when the project is reloaded, the same preset is looked up by its name. If the name is not in the list, the saved sound stays and no preset name is shown.

The presets are CC0 licensed (see [factory content](../factory-content.md)).

## Browsing presets

- **The PRESET field** in the plugin header (on a plugin track): tap it to open the list and tap a preset to load it at once.
- **Changing the preset while notes sound**: the old sound fades out in about 8 ms and the new preset starts clean; a key that is held while the preset changes makes no sound in the new preset until it is pressed again.
- **The Sounds browser** (Sounds Mode): the MPC's own instrument browser. The host uses the `.xpl` files under the package's `Presets/` folder. Its steps (Locate Preset, Edit Instrument, Favorites) follow the Akai manuals; to confirm on the device.
- **Saving**: a project is saved with the host's Save window, and it keeps the plugin's full state. To confirm on the device: the export of a single program as an `.xpl` file.

The pad-pressure settings (PAD PRESS and PAD %, see [Master and voice control](master-and-voice.md)) and the Play-page selectors (which oscillator, envelope and LFO the Play page shows) are not part of a preset: the project keeps them.

## The factory sounds

The 184 sounds are described in [factory sounds](../factory-sounds.md): the categories, the sound set batches and how to play each sound. The factory wavetables, samples and impulse responses are in [factory content](../factory-content.md).

## Sound on each device

A preset is the same file on both devices, but the processing power differs: the MPC XL runs 16 voices, up to 16 unison voices and all effects; the MPC Key 61 runs 8 voices, at most 3 unison voices and enables all 16 effects within a ~35% FX budget (with Reverb, Flanger, Hyper/Dimension, Bode and Convolve under Gen 1 performance testing). The full comparison is in [Quality and devices](../quality-and-devices.md).
