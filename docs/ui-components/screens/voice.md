# Voice screen

**Tab:** Voice (`voice`, function key Master, third sub-tab): one tab body, built by `build_voice_tab` (`components/native/tabs/tabs.py`) at the places of `shell-mpc/ui/voice_native_layout.h`. **Picture:** `../../screens/voice.jpg`.

## What it shows

- **Header:** the title `VOICE CONTROL` (`voiceHeader`) and the power button (`voicectl.on`).
- **Window** (8 60 1064 338): drawn by the plugin ([../voice-displays.md](../voice-displays.md)). The eight steps of the shown row as bipolar bars with value and step number, the selected step lit, the steps beyond LENGTH dim, a dot over the steps that sound. A tap on a column selects its step; a drag sets the value of the step under the finger.
- **SHOW:** the [LED radio group](../button.md#radio-groups) of the six rows in two columns (`voiceRowButtons`: PAN, DETUNE, CUTOFF, ENV, MOD 1, MOD 2).
- **SEQUENCE**, below SHOW: the field LENGTH and the field STEP.
- **STEP:** the dial of the selected step, captioned with the shown row (`voiceNativeStepDial`: one bipolar cell for each row, gated by the row handle).
- **RANDOM:** PAN, DETUNE, CUTOFF, ENV dials.
- **TIME SCALE:** ENV and LFO dials and the radio group FREE / SNAP.
- **PAN AND DETUNE ACT ON:** the switches OSC A, B, C, D and NOISE (`voicectl.osc.a`, `.b`, `.c`, `.d`, `.noise`).

While the module is off, everything but the power button is veiled, takes no touch or Q-Link edit and has no sounding-step dot; the settings stay.

## Data

Blocks of `shell-mpc/native_ui_params.h`: `kVoiceSequence` (the row and step the bridge reports, `native_voice_controls.h`) and `kVoiceShownRow` (the values of the selected step, one handle for each row; the dials bind them). The overlay applies the pending edits after publishing the selected row and step. Random and scaling controls bind engine parameters directly. FREE and SNAP share `voicectl.scale.lfo_mode` with the fourth Q-Link in SCALING.

## Tab exit and page loading

On leaving the tab, `VoiceUi::leftTab` publishes an inactive binding with the current preset generation while `nativeVoice.displayCell()` (`native_voice_controls.h`) keeps the read-only selection and row cache readable for host paint. On the display thread, `nativeVoicePoll` (`synthyboy_mpc_native_report.inc`) forces reports on row text formatting changes so labels update cleanly.

## Q groups

STEP [STEP, ROW, LENGTH, VALUE], RANDOM [PAN, DETUNE, CUTOFF, ENV], SCALING [ENV TIME, LFO TIME, LFO MODE], TARGETS [OSC A, B, C, D]; NOISE is touch only. VALUE (the STEP dial) stands outside the frame of its bank (`page.q_cells`). STEP and ROW show the same text as the native controls; changing either retargets VALUE.

## C++ owners

`shell-mpc/overlay/voice_ui.h`; `shell-mpc/ui/voice_display.h`, `voice_native_layout.h`, `voice_grid.h`; `shell-mpc/native_voice_controls.h`.
