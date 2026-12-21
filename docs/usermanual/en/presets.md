# Presets and factory sounds

For a guided first sound, try [Fat Reese](../quick-start.md). For a blank starting point, choose **Init** and open the [Cookbook](../cookbook/README.md).

## Program list

Program 0 is **Init**. The factory pack adds **184 presets** in six categories: Bass 34, FX 20, Keys 30, Lead 37, Pad 40 and Pluck 23. The list is flat, ordered by category and then by name.

**Alpha** — Avoid saving projects with SynthyBoy. For test saves, keep the [exact plugin version](../../VERSIONS.md#presets-and-projects).

SynthyBoy preset files use the extension `.sbpreset`. When reopening a project, SynthyBoy matches the preset by name. If no name matches, the saved sound remains and the name field stays blank.

## Browsing presets

- **The PRESET field** in the plugin header (on a plugin track): tap it to open the list and tap a preset to load it at once.
- **Changing the preset while notes sound**: the [old sound fades out](../../dsp-knowledge/preset-swap.md). Release and press a held key again to play it with the new sound.
- **The Sounds browser** (Sounds Mode): the MPC's own instrument browser. The host uses the `.xpl` files under the package's `Presets/` folder. Browser options can vary by MPC OS version.

## Add a cookbook preset

[Download a tutorial preset](../cookbook/assets/README.md) and follow the installation steps there. In the plugin, pick the sound by name. To compare it with your version, play the same note at the same velocity and tempo.

## Saving a project or plugin program

In the MPC Save window (**Menu > Save**, or the hardware Save shortcut), choose **Project** or **Project As**. The `.xpj` keeps the full plugin state. To export an `.xpl`, select the plugin track, choose **Plugin Program** in the Save window and enter a name and destination.

The pad-pressure settings (PAD PRESS and PAD %, see [Master and voice control](master-and-voice.md)) and the Play-page selectors (which oscillator, envelope and LFO the Play page shows) are not part of a preset: the project keeps them.

## Move a sound to another MPC

1. Keep the same SynthyBoy version on both devices during alpha.
2. Copy the saved program and any [referenced audio files](../factory-content.md#which-presets-use-which-files), preserving their folders.
3. Play the same notes at the same velocity. A missing layer can indicate a [missing file](../factory-content.md#when-files-are-missing). A narrower chord can result from [device limits](../quality-and-devices.md).

## The factory sounds

[Factory sounds](../factory-sounds.md) covers categories, sound sets and playing tips. See [Factory content](../factory-content.md) for wavetables, samples and impulse responses. See also [device playback limits](../quality-and-devices.md).
