# SynthyBoy Host Bridge (MPC OS 3.11+)

Optional pure-Lua companion controller script (MPC Scripting Interface 1.0) that lets SynthyBoy coordinate directly with the MPC host without modifying the root filesystem, without `LD_PRELOAD`, and without an external MIDI controller.

If this folder is not installed, SynthyBoy continues to work identically through its standard VST2 and display overlay paths.

## Requirements

- MPC OS 3.11 or later.
- In **Preferences > Enhancements**, turn on:
  1. **Enable Enhancements**
  2. **Unverified Controller Scripts**

## Installation

Copy the `SynthyBoyHostBridge` folder into `MPC Documents/Devices/` on internal storage (the drive the MPC browser calls **User**):

```
<User storage>/MPC Documents/Devices/SynthyBoyHostBridge/
  synthyboyHostBridge.ini
  synthyboyHostBridge.lua
```

The script matches built-in MPC MIDI ports, so it loads automatically on startup with no external hardware attached. No system files or firmware images are touched.

To reload after updating the files, toggle **Unverified Controller Scripts** off and back on (or restart the MPC). To remove, delete the `SynthyBoyHostBridge` folder from `MPC Documents/Devices/`.

## What it provides

- **Host mode and popup state** (`CurrentMode`, `CurrentPopup`): hides the plugin display overlay immediately when leaving Track Edit or when a covering host popup opens.
- **Clean popup dismissal** (`CloseCurrentPopup` with upright `mpc.tui` tap fallback): closes list popups without synthetic `/dev/input/event*` multi-touch events.
- **Native TUI notifications** (`ShowTUIFeedback`): surfaces display-layer status and Clip Bridge completion messages.
- **Built-in external modulation fallback**: when `/run/paramBridge.sock` is not running, exposes normal MPC tracks (Volume, Pan, Sends 1–4, Mute, Solo) and Project BPM to the Mod Matrix external target browser.
- **Clip helpers and navigation commands**: supports selected-clip info/note creation, undo/redo, preset stepping, mode changes, function-key presses and user setting updates over the local `/tmp/synthyboy-host-*.json` command files.

## Files and protocol

- State (Lua → plugin): `/tmp/synthyboy-host-state.json`
- Command (plugin → Lua): `/tmp/synthyboy-host-cmd.json` (whitespace-escaped JSON to work around `mpc.filesystem.Read()` stripping raw whitespace)
- Reply (Lua → plugin): `/tmp/synthyboy-host-reply.json`
