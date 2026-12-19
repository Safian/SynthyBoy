# Installing SynthyBoy on Akai MPC

Read the [alpha compatibility notice](../VERSIONS.md) before saving projects or presets. SynthyBoy is independent of inMusic and Akai Professional. Akai's user guides warn that third-party plugins can freeze or crash an MPC, use excessive processing power or cause audio glitches.

## Supported hardware

Use MPC OS 3.10.1 or later. Hardware testing covers MPC Key 61 (`armv7`) and MPC XL (`aarch64`), both on MPC OS 3.10.1.12. Other models in the [release architecture list](../RELEASE.md#release-package-for-the-mpc) have no hardware confirmation here. See [quality and devices](quality-and-devices.md) for playback differences.

## Where to copy the package

1. Download the [release archive](https://github.com/Safian/SynthyBoyVST/releases) for your MPC architecture. Use the archive instructions for Open MPC or extract the native archive.
2. Place the whole `Safian - VST - SynthyBoy` folder, with its [package contents](../MPC.md#package-layout), inside `VST2 Plugins` at the root of your internal drive, SD card or USB storage. The tested paths are `/sdcard/VST2 Plugins/` on Key 61 and `/nvme/VST2 Plugins/` on XL. Internal storage can also be mounted as `/internal`.
3. Configure external plugin support and restart the MPC application or reboot to index the folder.

## Enabling external plugins in MPC OS

1. Press **Menu**, then tap the **Preferences** gear. On XL, **Shift + Menu / Prefs** opens Preferences directly.
2. Under **Enhancements**, turn on both **Enable Enhancements** and **External Plugin Support**.
3. Restart to scan the newly copied plugin.

## Loading on a plugin track

1. In Main Mode, create or select a **Plugin** track.
2. Open the **Plugin** field and choose **SynthyBoy** under **External Plugins**. The browser filters include *Synth / Instrument* (Type) and *Safian* (Manufacturer).
3. Tap **Select**, then open the plugin preview or choose **Edit Instrument** in Sounds Mode.
4. See [browse, load and save presets](en/presets.md) for the plugin and MPC Sounds browsers.

## User content folders and search order

For [user wavetables](factory-content.md) and [custom LFO shapes](en/lfos.md#the-drawn-shape-editor), the browser searches these roots in order: SD card (`/sdcard`), plugin `Content/`, then attached volumes under `/media/`. A shared category or shape name uses the first match. **SAVE AS** writes a shape to the first root already containing `SynthyBoy/LFO Shapes/`, or creates that folder in the first available root.

## Updating to a new version

1. Close the project and unload SynthyBoy. Overwriting a loaded shared library can crash the MPC application, and replacing skin files while it runs can leave stale cached images.
2. Back up files added under the plugin's `Content/`. Custom files stored elsewhere on the drive are separate from the package.
3. Connect the drive or use the MPC's USB Storage / Controller mode. Replace the whole package folder, eject the drive cleanly, then restart the MPC application or reboot.
4. A project can retain its original Q-Link map for the track. Remove and reinsert SynthyBoy on that track to use the current map.

## Removing SynthyBoy

Unload the plugin, remove its package folder from `VST2 Plugins`, then restart the application. The host can report a missing plugin when opening a project that references it.

## Key 61: switch off the Q-Link status pop-up

In **Preferences > General**, turn off **Show Q-Link Status When Touched**. You can also hold the **Q-Link** button and tap **Q-Link Status**. See [display behavior](../dsp-knowledge/mpc-display.md) for how the option affects the overlay.

## Troubleshooting

See [limitations and troubleshooting](en/support.md).

*Host menu and storage references: MPC Standalone OS User Guide v3.10.1, pp. 9, 16, 50, 65, 67, 119. MPC Live III / MPC XL User Guide v3.10.1, pp. 7, 15, 51, 69, 120.*
