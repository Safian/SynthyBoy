# Presets and factory sounds

## Program list

Program 0 is **Init**. The factory pack adds **184 presets** in six categories: Bass 34, FX 21, Keys 29, Lead 37, Pad 40 and Pluck 23. The list is flat, ordered by category and then by name.

Before saving a preset or project, read the [alpha project compatibility notice](../../VERSIONS.md#presets-and-projects).

Each preset is a `.sbpreset` file using the [state format](../../ARCHITECTURE.md#42-state-and-preset-format). A project keeps the preset by name: when the project is reloaded, the same preset is looked up by its name. If the name is not in the list, the saved sound stays and no preset name is shown.

## Browsing presets

- **The PRESET field** in the plugin header (on a plugin track): tap it to open the list and tap a preset to load it at once.
- **Changing the preset while notes sound**: the [old sound fades out](../../dsp-knowledge/preset-swap.md). Release and press a held key again to play it with the new sound.
- **The Sounds browser** (Sounds Mode): the MPC's own instrument browser. The host uses the `.xpl` files under the package's `Presets/` folder. Its steps (Locate Preset, Edit Instrument, Favorites) follow the Akai manuals; to confirm on the device.
## Saving a project or plugin program

In the MPC Save window (**Menu > Save**, or the hardware Save shortcut), choose **Project** or **Project As**. The `.xpj` keeps the full plugin state. To export an `.xpl`, select the plugin track, choose **Plugin Program** in the Save window and enter a name and destination. The command comes from the Akai guides cited in [Installation](../INSTALL.md).

The pad-pressure settings (PAD PRESS and PAD %, see [Master and voice control](master-and-voice.md)) and the Play-page selectors (which oscillator, envelope and LFO the Play page shows) are not part of a preset: the project keeps them.

## The factory sounds

The 184 sounds are described in [factory sounds](../factory-sounds.md): the categories, the sound set batches and how to play each sound. The factory wavetables, samples and impulse responses are in [factory content](../factory-content.md).

## Sound on each device

See [device playback limits](../quality-and-devices.md).
