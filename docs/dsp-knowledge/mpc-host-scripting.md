# MPC host scripting (Lua) and control surface

SynthyBoy uses the VST2 interface. Its release package leaves the device root filesystem and host scripts untouched.

Source of the host facts below: the strings of the XL host executable (MPC OS 3.10.1) and the stock device script `mpkMiniMkIV.lua`, both read outside this repository.

## Facts

- The host embeds a **sol2 Lua scripting API** (Lua 5.4: search path `/usr/local/share/lua/5.4/?.lua`, sol2 type-name strings, `ScriptRunner::Impl::RunScriptNow(juce::File)` and `DriveAdded` run on a `ThreadPool`).
- **API surface for Q-Links:** `mpc.controlSurface.qlinks`, described by the host's own doc strings as "16 Q-Link knobs, with Touch and Twist functionality"; members `GetNumQLinks`, `Touch` ("a single, instantaneous, on/off touch of the knob"), `Rotate` (rotate position by a delta -127..127, optional fine adjust), `SetPosition` (0-127), `GetPosition`, `SetValue` / `GetValue`, target name, `ValueString`. The stock script reads `mpc.controlSurface.qlinks[i]` and `.GetNumQLinks()` and registers CC mappings through `AddInfiniteCCToQLink`, `RemoveInfiniteCCToQLink` and `SetQLinkFineAdjust`.
- **No route from a VST2 plugin to the host's Lua state**: the SDK host contract names none, so the Q-Link members above are reachable only from a device script.
- **No path for a plugin to change the host tab or page**: the SDK names none. Skin action strings present in the host: `SubTab/`, `CurrentSubTab`, `PageIndex/Set/`, `PageIndex `. HYPOTHESIS: `SubTab/<n>` is reached only by a host touch; `PageIndex/Set/1,N` is the Q-Link bank selector (it matches the skin generator's use).
- The installed XL script path is confirmed by [device inspection](#live-factory-pad-perform-dependencies-read-only-device-inspection). The XL control surface may use ALSA rawmidi `hw:0,0,1`. The host links `snd_rawmidi_*`, but no log identifies the node.

## Pad Perform data on MPC OS 3.10.1.12

The gzip-compressed XPJ project contains JSON after its five-line ACVS header. In the saved project, `data.padPerformSettings` supplies the mode (`type`), root (`baseNote`), scale (`scaleType`), starting octave and bank behaviour. The project key lives separately at `data.key`. For example, the XL remix stores project key C Major and Pad Perform A# Harmonic Minor in Scales mode. The Key 61 fixture stores C Major in Scales mode. Both use “Start on root note”.

The selected track's program also stores `padNoteMap.noteForPad`. The XPJ fields alone do not establish the resolved live pad labels, the identity of the Pad Perform bank, or a notification on bank changes. In particular, the separate field `currentAssignablePadBank` needs independent identification. The Akai XL manual (v3.10.1, pp. 81–82) documents the factory Pad Perform window as displaying the current bank.

Opened sources: the XL and Key 61 project originals; the XL manual.

### Live factory Pad Perform dependencies (read-only device inspection)

- Both the Key 61 and XL installed `/usr/bin/MPC` contain the same constructor signature for `TouchPadPerformComponent`. It takes references to `PadPerformConnector`, `PadPerformMode`, `PadPerformSettings`, `BanksAsync`, `Pads` and `CurrentThings`, among others. The signature identifies live dependencies. It does not identify a callable per-pad label getter.
- The XL executable contains listener types for changes to the active program, Pad Perform type, scale, base note, chord type and bank behaviour. It also contains `PadPerform.BaseNote`, `PadPerform.ScaleType` and related strings. No binding from a plugin skin to these string keys was established.
- The XL scripting registrar describes `CurrentBank` as the selected MPC pad bank. The adjacent documented pad operations include visible/pressed state, velocity and light colour. The installed `/usr/share/Akai/SME0/Devices/Akai/mpkMiniMkIV.lua` reads `mpc.controlSurface.pads[index].Colour.value` (line 921). Its `AddNoteToMpcPad` (line 959) assigns an external controller message to a physical pad. Neither operation reads the mapped musical notes.
- XL dynamic-symbol inspection of the installed executable (`llvm-objdump -T`) found no exported name containing `PadPerform`, `BanksAsync`, `GetNoteForPad` or `PadNoteMap`. The plugin SDK host contract and TUI reference provide no identified bridge to that resolved layout. No live label subscription or bank-switch behaviour was tested.

### Result: no read path for the active Pad Perform assignment before a key is struck

Available inputs and their limits:

- Host to plugin (SDK `host-contract.md`): audio blocks, the MIDI events of the track (already resolved notes, controllers, aftertouch), transport info (`VstTimeInfo`: tempo, position, playing / recording / loop) and the parameter writes of the skin and Q-Links. The contract names no Pad Perform, scale, root or pad-bank information. MIDI output of the plugin is discarded.
- Skin handles (`ui-reference.md` 7.1, 7.2): `Parameter N`, `Parameter/Named/`, `PageIndex`, `Data`, `Local/`; every handle is a parameter of the plugin or a UI-local value. No handle exposes host state, so a skin cannot copy `padPerformSettings` into a plugin parameter.
- [Host Lua](#facts) exposes pad colour and bank, with no documented plugin bridge or resolved-note getter.
- The project file: `data.padPerformSettings` is the state as last saved. The host contract gives the plugin no project path and no notification of a change in Pad Perform; the live setting is not in the file until a save, so a read of the file is stale by construction. The plugin does no file reads of host data.

With Tuning scale input armed, a note-on sets the root to `note % 12` only when the host returns transport information with both playing and recording clear. The host has already resolved Pad Perform. A missing transport reply, playback or recording forwards all note-ons regardless of the VST realtime flag. Physical keys and sequence events can share the same flag. The button stays armed and the Tuning header reports the pause until a confirmed stop. Starting playback discards a root still waiting for the UI.

The plugin suppresses a captured note and its release. The release lookup uses the realtime flag, channel and note number even after disarming or a transport change. A sounding note started before arming keeps its release. This requires the same flag on press and release. Overlapping inputs with identical flags, channel and pitch cannot be distinguished. See `effProcessEvents` in `shell-mpc/synthyboy_mpc_dispatch.inc`.

In a developer build, enable `key_mode=info` before arming to log the first forwarded and first selected note-on per arming. Check forwarding during playback and selection after stopping for both values of `live_flag`.

Oscillator Setup also uses the note values the host resolves. With From Akai Hardware on, real-time Note On events, or Note On events while transport is stopped, toggle the current oscillator’s Transpose Snap pitch class. The events continue through the sound path. The note bits are combined on the MIDI thread and applied on the UI thread, preserving Snap Note and cancelling the input session when the oscillator or editor changes.

## Open questions

- Does any `audioMaster` opcode switch the host tab or page? The SDK describes none.
- Can a separate, optional device script under `/usr/share/Akai` use the Lua API for the plugin (for example to turn a Q-Link)? No source describes installing one.
- Which node is the XL control surface, and does the host act on controller messages injected there? No log exists.
