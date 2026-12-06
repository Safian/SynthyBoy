# MPC host scripting (Lua) and control surface

Fact sheet only. **Agent recommendation, not tried on a device: the plugin's release zip does not write the device rootfs or device scripts. Whether a separate, optional device script could use the Lua API is open.** It is recorded so that
nobody re-derives it and so that "can the plugin change the host tab / turn a Q-Link?" has an answer.

The paths below are the plotter-info folder
`.hw-local/mpc-knowledge/plotter-info/`
(short: `$SP`); they are local to the machine that read them and may be cleaned.

## Facts

- The host (MPC OS 3.10.1) embeds a **sol2 Lua scripting API** (Lua 5.4: search path
  `/usr/local/share/lua/5.4/?.lua`, sol2 type-name strings, `ScriptRunner::Impl::RunScriptNow(juce::File)`
  and `DriveAdded` run on a `ThreadPool`). `opened source: $SP/MPC.strings` (strings of the host binary;
  lines ~159002, ~7690-7711, ~123664).
- **API surface for Q-Links:** `mpc.controlSurface.qlinks` described as "16 Q-Link knobs, with Touch and
  Twist functionality"; members `GetNumQLinks`, `Touch` ("a single, instantaneous, on/off touch of the
  knob"), `Rotate` (rotate position by a delta -127..127, optional fine adjust), `SetPosition` (0-127),
  `GetPosition`, `SetValue` / `GetValue`, target name, `ValueString`. `opened source: $SP/MPC.strings`
  lines ~123975-123995 (the doc strings are the host's own). Stock use: `$SP/mpkMiniMkIV.lua` reads
  `mpc.controlSurface.qlinks[i]` and `.GetNumQLinks()` (lines 262, 437) and registers CC mappings through
  `...controlSurface.qlinks.AddInfiniteCCToQLink / RemoveInfiniteCCToQLink / SetQLinkFineAdjust`
  (lines 993-1093).
- **Device scripts live in `/usr/share/Akai/SME0/Devices/Akai/*.lua` on the device**:
  HYPOTHESIS. The strings contain `/usr/share/Akai/SME0/...` (Firmware, UpdateImages) and the stock script
  `mpkMiniMkIV.lua` is a device script, but the exact `Devices/Akai` directory string was NOT found in
  `MPC.strings`; the path came from an earlier on-device look and is not re-checked here.
- **XL control surface = ALSA rawmidi `hw:0,0,1`, only sysex seen at idle**: HYPOTHESIS / not
  re-verified. The host links `snd_rawmidi_*` (`$SP/MPC.strings` line ~7117), but no log of the device
  node or of the idle sysex was found under `.hw-local/mpc-perf/xl-qlink-turn-2026-11-21/` (it holds only
  `pq.sh` and `shots/final-composed.png`) nor in `docs/`.
- **An `LD_PRELOAD` shim (hwctl) could inject MIDI, but the host ignored CC ticks**: the shim exists
  (`docs/MPC.md`: on the Key 61 `hwctl` / `stepq.py` inject knob increments; the XL has no knob
  injector). The "host ignored CC ticks" result on the XL is HYPOTHESIS: no raw log was found in
  the evidence dirs searched.
- **No path found for a plugin to change the host tab or page.** The `audioMaster` attempt remains
  unverified on a device (`docs/MPC.md` "Per the SDK documentation / not yet verified on the device";
  so "not found" = not tried / not found, not "proven impossible"). Skin action strings present in the host: `SubTab/`, `CurrentSubTab`,
  `PageIndex/Set/`, `PageIndex ` (`$SP/MPC.strings` lines ~129700-129706). `SubTab/<n>` is only reached
  by a host touch (HYPOTHESIS: from skin behaviour; no script/plugin route seen). `PageIndex/Set/1,N` is
  the Q-Link bank selector (HYPOTHESIS: matches the skin generator's use, not re-checked on the device).

## Pad Perform data on MPC OS 3.10.1.12

The gzip-compressed XPJ project contains JSON after its five-line ACVS header. In the saved project, `data.padPerformSettings` supplies the mode (`type`), root (`baseNote`), scale (`scaleType`), starting octave and bank behaviour. The project key lives separately at `data.key`. For example, the XL remix stores project key C Major and Pad Perform A# Harmonic Minor in Scales mode. The Key 61 fixture stores C Major in Scales mode. Both use “Start on root note”.

The selected track's program also stores `padNoteMap.noteForPad`. The XPJ fields alone do not establish the resolved live pad labels, the identity of the Pad Perform bank, or a notification on bank changes. In particular, the separate field `currentAssignablePadBank` needs independent identification. The Akai XL manual (v3.10.1, pp. 81–82) documents the factory Pad Perform window as displaying the current bank.

Opened sources: the XL and Key 61 project originals under `.hw-local/mpc-perf/xl-load-incident-7b5a79da/project-originals/`; the XL manual under `.hw-local/mpc-knowledge/manuals-extended/`. Earlier Key 61 hardware measurements correlated raw pad input with its resulting MIDI pitch (see `docs/MPC.md`, device level sweep). Those measurements required sending pad events.

### Live factory Pad Perform dependencies (read-only device inspection)

- Both the Key 61 and XL installed `/usr/bin/MPC` contain the same constructor signature for `TouchPadPerformComponent`. It takes references to `PadPerformConnector`, `PadPerformMode`, `PadPerformSettings`, `BanksAsync`, `Pads` and `CurrentThings`, among others. The signature identifies live dependencies. It does not identify a callable per-pad label getter.
- The XL executable contains listener types for changes to the active program, Pad Perform type, scale, base note, chord type and bank behaviour. It also contains `PadPerform.BaseNote`, `PadPerform.ScaleType` and related strings. No binding from a plugin skin to these string keys was established.
- The XL scripting registrar describes `CurrentBank` as the selected MPC pad bank. The adjacent documented pad operations include visible/pressed state, velocity and light colour. The installed `/usr/share/Akai/SME0/Devices/Akai/mpkMiniMkIV.lua` reads `mpc.controlSurface.pads[index].Colour.value` (line 921). Its `AddNoteToMpcPad` (line 959) assigns an external controller message to a physical pad. Neither operation reads the mapped musical notes.
- XL dynamic-symbol inspection of the installed executable (`llvm-objdump -T`) found no exported name containing `PadPerform`, `BanksAsync`, `GetNoteForPad` or `PadNoteMap`. The plugin SDK host contract and TUI reference provide no identified bridge to that resolved layout. No live label subscription or bank-switch behaviour was tested.

### Result: no read path for the active Pad Perform assignment before a key is struck

Everything a VST2 plugin on the host can read, checked against the sources:

- Host to plugin (SDK `host-contract.md`): audio blocks, the MIDI events of the track (already resolved notes, controllers, aftertouch), transport info (`VstTimeInfo`: tempo, position, playing / recording / loop) and the parameter writes of the skin and Q-Links. The contract names no Pad Perform, scale, root or pad-bank information. MIDI output of the plugin is discarded.
- Skin handles (`ui-reference.md` 7.1, 7.2): `Parameter N`, `Parameter/Named/`, `PageIndex`, `Data`, `Local/`; every handle is a parameter of the plugin or a UI-local value. No handle exposes host state, so a skin cannot copy `padPerformSettings` into a plugin parameter.
- Host scripting: the Lua `mpc.controlSurface` objects (pad colour, `CurrentBank`, Q-Link position) run in the host's own script runner; no route from a VST2 plugin to it was found (see above); they do not return the mapped notes either.
- The project file: `data.padPerformSettings` is the state as last saved. The host contract gives the plugin no project path and no notification of a change in Pad Perform; the live setting is not in the file until a save, so a read of the file is stale by construction. The plugin does no file reads of host data.
- The host executable's dynamic symbols export nothing of Pad Perform (see the symbol inspection above).

So no read path exists for a plugin that stays inside the VST2 contract, and none is built. What the plugin does today (`shell-mpc/synthyboy_mpc.cpp`, the note-on handling of `processEvents`, `scaleInput`): while the scale-input button of the Tuning page is armed, the first note-on that is live (or any note-on while the transport is stopped) sets the scale root to `note % 12`. The note is the one the host already resolved from the pad through Pad Perform (scale, chord, base note), so the root is right for every assignment without knowing it beforehand; the note-off of that key is swallowed, and the key does not sound. Nothing in the plugin needs the assignment before the strike.

Oscillator Setup also uses the note values the host resolves. With From Akai Hardware on, real-time Note On events, or Note On events while transport is stopped, toggle the current oscillator’s Transpose Snap pitch class. The events continue through the sound path. The note bits are combined on the MIDI thread and applied on the UI thread, preserving Snap Note and cancelling the input session when the oscillator or editor changes.

## Not tried

- Writing scripts or files under `/usr/share/Akai` (rootfs): agent recommendation, not tried; not ruled out.
- Using `qlinks.Touch/Rotate/SetPosition` to drive knobs from the plugin: no route from a VST2 plugin to the
  host's Lua state was found; it would need a device script (see above).

## Open questions

- Does any `audioMaster` opcode switch tab / page (unverified on hardware, see `docs/MPC.md`)?
- Re-measure and keep a raw log for the XL rawmidi node and the CC-tick injection.
