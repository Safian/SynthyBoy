# Factory text entry and external plugin parameters

## Design: the native keyboard

Macro names and LFO shape Save As / Rename use skin Buttons that send key codes to plugin parameters. See [host text paths](#host-text-paths-to-a-third-party-vst2) for the factory keyboard limits and Open MPC evidence.

- Macros and LFO 1–10 use the [shared keyboard](../ui-components/keyboard.md) in `skin/defs_common.json`. Context gates control visibility. Lowercase, uppercase and symbol layers use `Local/3/layer`.
- Parameters (`shell-mpc/native_ui_params.h`): `TextEdit Context` (0 closed, 1..16 macro 1..16, 17 shape Save As, 18 shape Rename; display string = title), `TextEdit Key` (0..99, `ResetOnGestureEnd`: 0 idle, 1..95 = ASCII 32..126 minus 31, 96 backspace, 97 clear, 98 OK, 99 cancel), `TextEdit Text` (read-only, display string = text and caret, the end of it when longer than the 31 bytes of the host buffer). Skin indices are listed in [the host parameter list](host-parameters.md).
- Plugin: `shell-mpc/native_text_entry.h`. `KeyPort` takes the codes of setParameter on the host thread and debounces them per key (the [Live III trace and guard](../measurements/README.md#m-688) also inform list openers; fast repeats of the same key can merge); `Model` is the plain data of the page (buffer, limit, backspace / clear, OK / CANCEL). The Macros page (`macro_ui.h`) and the LFO page (`lfo_ui.h`) own a `Model`, poll the keys in their update, publish context / title / text through `IInstanceView::setNativeTextEntry` and apply OK (macro name, shape save / rename) or CANCEL; leaving the keyboard page closes it (context 0).
- A macro name tap starts in the current preset even before the next page update. A preset change between press and release cancels the tap. Opening the macro keyboard admits only its key handle during host restore. Closing it clears that exception.
- On both devices, LFO 1 → Shapes → Save As accepts lower- and uppercase letters and digits, displays the result and returns to lowercase with ABC. CANCEL closes without saving.
- On Key 61, touching outside Save As leaves the modal open. OK saves a new shape under the entered name, which appears when reopening MY SHAPES.

## XL host string setter gate

Source: offline structural inspection of the XL host executable `/usr/bin/MPC`
(ELF `.note.mpc.version` **3.10.1.12 (f088e9c8427)**, GNU build ID
`8b28179d89277a5f73c30be90740766e6166b837`, SHA-256
`bd55df49a40bc030da13b67578d5bf88a33abd0b4b9fbdc1da7bc3db00bc61aa`); the executable
and the extracted evidence are outside this repository. It is not a hardware
callback test, and no Key 61 binary was inspected.

Offsets are ELF virtual addresses for that exact binary, not reusable APIs.
The type identities come from RTTI and vtables from ELF relative relocations.

- `TouchConnectableTextEditorOverlay` construction at `0x381f0e0` binds the Data
  handle. Its submitted-text callback at `0x381e72c` calls `0x1cba62c` at
  `0x381e7e0` before closing the overlay.
- The handle helper at `0x1cba62c` calls element vtable slot `+0x98` at
  `0x1cba66c`. A false result skips the write. A true result calls the string
  setter in slot `+0xa8` at `0x1cba69c`, passing the submitted JUCE string.
- `PluginWrapperElement`, RTTI `0x7c36338`, primary vtable `0x7c36438`, has
  `+0x98 = 0x1cb7bc0` (constant false) and `+0xa8 = 0x1cb7bf0` (immediate return).
- `ProgramEditParameterElement`, RTTI `0x7c65a80`, vtable `0x7c65aa8`, has the same
  false capability and no-op setter. These are fixed host implementations; a
  plugin parameter flag or a plugin-side dispatcher change cannot alter them.
- `NameSetterDataAdapter` is an input filter, not a string-return extension:
  its RTTI at `0x7d79750` has the single-inheritance base `0x7bc44d0`, identified
  as `juce::TextEditor::InputFilter`. Construction at `0x381f3f4..0x381f434`
  installs it on the text editor through `0x1245008`, with ownership false.
  Its `filterNewText` implementation at `0x381f760` forwards to the supplied
  object's vtable `+0x28`. The [official JUCE InputFilter reference](https://docs.juce.com/master/classjuce_1_1TextEditor_1_1InputFilter.html)
  describes filtering text as it enters the editor.

So on the XL, binding the factory overlay to the normal external-plugin parameter
element cannot deliver submitted text to `effString2Parameter`: the host returns
before invoking any plugin setter. The scope is the inspected path; an undocumented
host extension is not ruled out.

What a host text path would need: a host binding that exposes a plugin-owned text
handle whose string capability is true, whose initial text comes from the plugin and
whose string setter returns the submitted UTF-8 to that plugin instance. No such binding appears in the inspected factory resources or SDK.

## Host text paths to a third-party VST2

Sources: the MPC plugin SDK docs, the v3.10.1 manuals, the gate above and Open MPC.
FACT = documented or seen in source; HYPOTHESIS = unproven.

1. **Skin `TextEditOverlay` on a plugin parameter: not usable on the XL, unknown on the Key 61.**
   FACT: SDK `docs/ui-reference.md:1201-1206` (6.12, "less tested"): meaningful only for
   text-valued handles, "which third-party VST parameters are not"; parameters are floats
   0..1 (`docs/host-contract.md:55`). FACT: the XL gate above (the setter slot is a no-op).
   HYPOTHESIS: the Key 61 host has the same code.
2. **`effString2Parameter`: not usable.** FACT: `docs/host-contract.md:59` "it does not call
   the text-to-value opcode either"; SDK `framework/mpc_plugin.h:679` parses it as
   choice/number only. The host never sends it, so a text parameter display cannot take input.
3. **Program/preset name: not usable as a channel.** FACT: the host only reads program names
   (`effGetProgramNameIndexed`/`effGetProgramName`, `host-contract.md:33`, `tools/host-sim/README.md:88`);
   `framework/mpc_plugin.h:662` ignores `effSetProgramName`; the Open MPC wrapper
   (`wrapper/vst2_wrap.c:927-930`) does not handle opcode 4 either, and its notes record no
   host call to it (absence of evidence only). The manual's "Save Plugin Preset" is the disk
   icon on the Plugin Track page (v3.10.1 XL manual p278): the host writes an `.xpl` with its
   own `<preset>` name and the plugin's state chunk (SDK `docs/presets.md:17-37`); the plugin
   only sees `effGetChunk`, never the name. FACT: a skin can trigger only four handlers:
   `Q-Link`, `Show Overlay`, `Toggle Switch`, `Focus Lost` (`ui-reference.md:512-517`); none
   opens the save dialog.
4. **Host-internal rename keyboards (track/program/macro/MIDI-CC names): not usable.** FACT:
   the manual lists many (p279 MIDI CC rename, p343 macro rename), all host-owned names.
   The XL factory MIDI page uses a host-side name element (`ParameterMapNameSetter`) that has
   a working string setter; no skin handle binds it to a plugin (`ui-reference.md` section 7.1
   lists no text handle).
5. **A keyboard of skin Buttons and display-string Labels: usable; this is the design above.**
   FACT (Open MPC, Live III OS 3.9.1): the OpenMPC Plugin Manager types text this way
   (`docs/NOTES.md:136` "dynamic text works through parameter display strings";
   `NOTES.md:2054`, `PORTING.md:119`).
6. **The host's Save Plugin Preset dialog as a keyboard: not used.** FACT (Key 61): the disk
   icon on the plugin page opens the host "Save" window with a FILE NAME field; typing a name
   and SAVE writes `<name>.xpl` into `MPC Documents/Plugin Presets/Instruments/Safian - VST - SynthyBoy/`
   (XML; `<preset>` = our `effGetProgramName`, `<state>` = our `effGetChunk`). The file-name
   keyboard rejects `_` (only `#` and `-` special characters were active). FACT (XL): the same
   dialog writes a preset there. FACT: a skin cannot open that dialog (point 3); the user must
   tap the host's disk icon.
   Costs known from the facts: a 67 KB preset file per rename, a dialog that cannot be
   opened from the Macros or LFO page, no `_`, a file name rather than free text, no documented
   contract.
