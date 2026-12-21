# Voice screen

**Tab:** Voice (`voice`, function key Master, third sub-tab): one tab body. **Picture:** `../../screens/voice.jpg`.

## What it shows

Four control groups (each a group header: the caption and a keyline to the right edge of the group's controls, no card; `group` rows of `panel.skin_block_cards`): SEQUENCE (`voiceNativeBlock_sequence`, 8 66 1264 296: the two-column LED row selector `voiceNativeRowList` (`voiceRowButtons`) (PAN, DETUNE, CUTOFF, ENV, MOD 1 and MOD 2 rows), the step buttons `voiceStepButtons`, the step knobs `voiceNativeStepLevel` (one per step, bound to the shown-row handles `kVoiceShownStep`), the column values and the selected-value strip (one instance each, bound to `kVoiceShownStep` and `kVoiceShownRow`), the step value buttons, with the step selector and LENGTH in the header), RANDOM (`..._random`: PAN, DETUNE, CUTOFF, ENV dials and the 10X DETUNE switch), SCALING (`..._scaling`: ENV TIME and LFO TIME / LFO RATE dials and the vertical [LED radio group](../button.md#radio-groups) for LFO MODE) and PAN / DETUNE TARGETS (`..._targets`: the oscillator scope `voiceNativeTargets`: OSC A, B, C, D and NOISE, the engine parameters `voicectl.osc.a`, `.b`, `.c`, `.sub` and `.noise`). The header ENABLE control is touch-only; off locks the other native controls, unbinds Q-Links and hides the sounding-step indicators while retaining the settings. The sounding-step indicators are a live display drawn by the plugin ([../voice-displays.md](../voice-displays.md)).

## Header

The header row is the hand-kept header (`Voice Header`, form `voiceHeader`): the title `VOICE CONTROL`, the Step Select instance (`oscHeaderKind`), and LENGTH (`voiceHeaderLength`). Each step has one editable dial. VALUE on the fourth Q-Link follows the selected step and row.

## Definitions

`skin/defs_voice.json` owns the grid, header, native controls and group headings.

## Data

Blocks of `shell-mpc/native_ui_params.h`: `kVoiceSequence` (`kVoiceSequenceCount` handles; the sequence selection the bridge reports, `native_voice_controls.h`). The eight step knobs and six read-only selected-step labels use kVoiceShownStep and kVoiceShownRow. Each has a reported revision identifying the selection and its own engine target. The overlay applies the pending edits after publishing the selected row and step. Random and scaling controls bind engine parameters directly. The Percent and Rate buttons (`voiceScaleModeButtons`) share `voicectl.scale.lfo_mode` with the fourth Q-Link in SCALING. The mode also switches the caption of the LFO dial between LFO TIME and LFO RATE.

## Tab exit and page loading

On leaving the tab, `VoiceUi::leftTab` publishes an inactive binding with the current preset generation while `nativeVoice.displayCell()` (`native_voice_controls.h`) keeps the read-only selection and row cache readable for host paint. On the display thread, `nativeVoicePoll` (`synthyboy_mpc_native_report.inc`) forces reports on row text formatting changes so labels update cleanly.

## Q groups

The first two STEP group knobs display the selected step and row using the same text as the native controls. Changing rows or steps retargets VALUE.

STEP [STEP, ROW, LENGTH, VALUE], RANDOM [PAN, DETUNE, CUTOFF, ENV], SCALING [10x DETUNE, ENV TIME, LFO TIME / LFO RATE, LFO MODE], TARGETS [OSC A, B, C, D]; NOISE is touch only.

## C++ owners

`shell-mpc/overlay/voice_ui.h`; `shell-mpc/ui/voice_native_layout.h`, `voice_grid.h`; `shell-mpc/native_voice_controls.h`.
