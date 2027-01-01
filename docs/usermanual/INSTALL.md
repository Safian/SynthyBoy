# Installing SynthyBoy on Akai MPC

**Keep the exact plugin version for any test saves during the [public beta](../VERSIONS.md#presets-and-projects).** SynthyBoy is independent of inMusic and Akai Professional. Akai's user guides warn that third-party plugins can freeze or crash an MPC, use excessive processing power or cause audio glitches.

## Supported hardware

Use MPC OS 3.10.1 or later. Select the matching package for your MPC.

| Tested hardware | Package | Tested plugin folder |
| --- | --- | --- |
| MPC Key 61 | `armv7` | `/sdcard/VST2 Plugins/` |
| MPC XL | `aarch64` | `/nvme/VST2 Plugins/` |

Version 0.9.3 was tested on both devices with MPC OS 3.11.0.12. Other models in the [release architecture list](../RELEASE.md#release-package-for-the-mpc) have no hardware confirmation here. See [quality and devices](quality-and-devices.md) for playback differences.

## Where to copy the package

1. Download the [release archive](https://github.com/Safian/SynthyBoy/releases) for your MPC architecture. Use the archive instructions for Open MPC or extract the native archive.
2. Place the whole `Safian - VST - SynthyBoy` folder, with its [package contents](../MPC.md#package-layout), inside `VST2 Plugins` at the root of your internal drive, SD card or USB storage. Internal storage can also be mounted as `/internal`.
3. [Enable external plugins](#enabling-external-plugins-in-mpc-os).

## Enabling external plugins in MPC OS

1. Press **Menu**, then tap the **Preferences** gear. On XL, **Shift + Menu / Prefs** opens Preferences directly.
2. Under **Enhancements**, turn on both **Enable Enhancements** and **External Plugin Support**.
3. Restart the MPC application or reboot to scan the newly copied plugin.

## Loading on a plugin track

1. In Main Mode, create or select a **Plugin** track.
2. Open the **Plugin** field and choose **SynthyBoy** under **External Plugins**. The browser filters include *Synth / Instrument* (Type) and *Safian* (Manufacturer).
3. Tap **Select**, then open the plugin preview or choose **Edit Instrument** in Sounds Mode.
4. Tap **PRESET**, choose **Elephant Walk** and hold a note. You should hear a bass that pulses with the tempo.

[Continue with the five-minute walkthrough](quick-start.md) · [Browse, load and save presets](en/presets.md)

## User content folders and search order

For [user wavetables](factory-content.md) and [custom LFO shapes](en/lfos.md#the-drawn-shape-editor), the browser searches these roots in order: SD card (`/sdcard`), plugin `Content/`, then attached volumes under `/media/`. A shared category or shape name uses the first match. **SAVE AS** writes a shape to the first root already containing `SynthyBoy/LFO Shapes/`, or creates that folder in the first available root.

## Updating to a new version

The Open MPC Plugin Manager offers an update only when the plugin folder holds `mpc-plugin.json`. If yours does not, replace the folder once by hand with the steps below.

1. Close the project and unload SynthyBoy. Overwriting a loaded shared library can crash the MPC application, and replacing skin files while it runs can leave stale cached images.
2. Back up `Content/SynthyBoy/` in the plugin folder, if it is there: on a device without an SD card it holds your own wavetables and saved LFO shapes. Copy it back after replacing the folder. The scripted Open MPC installer keeps it. Custom files stored elsewhere on the drive are separate from the package.
3. Connect the drive or use the MPC's USB Storage / Controller mode. Replace the whole package folder, eject the drive cleanly, then restart the MPC application or reboot.
4. A project can retain its original Q-Link map for the track. Remove and reinsert SynthyBoy on that track to use the current map.

## Removing SynthyBoy

Unload the plugin, remove its package folder from `VST2 Plugins`, then restart the application. The host can report a missing plugin when opening a project that references it.

## Optional host bridge (MPC OS 3.11 or later)

SynthyBoy works on its own. On MPC OS 3.11 or later, you can also install the optional `SynthyBoyHostBridge` Lua companion script from `mpc-host-bridge/SynthyBoyHostBridge/`:

1. Copy the `SynthyBoyHostBridge` folder into `MPC Documents/Devices/SynthyBoyHostBridge/` on internal storage (**User**).
2. In **Preferences > Enhancements**, turn on **Enable Enhancements** and **Unverified Controller Scripts**.
3. Restart the MPC application (or toggle **Unverified Controller Scripts** off and on).

No external MIDI controller, root filesystem change or `LD_PRELOAD` patch is required. The bridge provides host mode/popup tracking for the display overlay, clean popup dismissal, native on-screen feedback messages, and track mixer / BPM targets for external modulation when `paramBridge` is not running. To remove it, delete the `SynthyBoyHostBridge` folder from `MPC Documents/Devices/`.

## Key 61: switch off the Q-Link status pop-up

In **Preferences > General**, turn off **Show Q-Link Status When Touched**. You can also hold the **Q-Link** button and tap **Q-Link Status**. This can stop the display flickering as you touch a knob.

## Troubleshooting

If the plugin is missing, check the package architecture, folder and both Enhancements switches before restarting the MPC application. For silence or a blank screen, see [troubleshooting](en/support.md).

[Quick start](quick-start.md) · [User manual](README.md)
