# Master and Tuning screens

Two tab bodies of the Master function key (third sub-tab: [voice.md](voice.md)). The sub-tab Master is the MAIN side and Tuning the TUNING & MPE side of the page model (view `master`, index 1 and `tuning`, index 2; no side buttons). [Master](../../screens/master.jpg) and [Tuning](../../screens/tuning.jpg).

## Master (`master`)

The timed CLIP indicator owns the state of the CLIP button. A press while lit clears the warning. A press while dark cannot light it or clear the next peak.

**Header:** the header's title `MASTER` (`Master Header`, form `masterHeader`).

Four control groups (each a group header: the caption and a keyline to the right edge of the group's controls, no card; `group` rows of `panel.skin_block_cards`): OUTPUT (`masterNativeBlock_output`, 8 66 756 252: VOLUME, STEREO SPREAD, STEREO ROUTING, VOICE OVERRIDE, NO SMOOTHING, OVERSAMPLE 4X, output limiter, a single CLIP button with two faces, peak meters `masterNativeOutputMeters`, QUALITY caption), PITCH (`..._pitch`: TUNE, TRANSPOSE, BEND RANGE up / down or the linked single range, LINK), VOICES (`..._voices`: POLYPHONY, LEGATO, POLY LEGATO, PHASE LEGATO, VELOCITY TRACK, SAME NOTE, STEAL PRIORITY, PAD PRESS with PAD amount, voice meter `masterNativeVoiceMeter`), GLIDE (`..._glide`: TIME, SLOPE, ALWAYS, SCALED, curve frame `masterGlideFrame` with the film strip `Image` `Master Glide Curve` over it, bound to `master.portamento.slope`: [../voice-displays.md](../voice-displays.md), component `components/native/glide_curve`). `MasterUi::draw` is empty. The page retains marker covers, Q groups and the native bridge. Hidden controls: BEND DOWN while LINK is on (the linked range replaces the pair), the PAD amount while PAD PRESS is off. Definitions live in `skin/defs_master.json`.

VOICE OVERRIDE (`masterOverrideButtons`, `master.voice_override`) and SAME NOTE (`masterSameNoteButtons`, `master.voice.same_note`) use vertical [LED radio groups](../button.md#radio-groups). Each group writes one engine parameter directly. STEAL PRIORITY (`master.voice.steal_priority`) opens the shared list for its five choices.

## Tuning (`tuning`)

**Header:** the hand-kept header (`Tuning Header`, form `tuningHeader`): the title `TUNING & MPE` and the scale-input toggle (cell `tuningHeaderScale`) with a read-only status label to its right. Both bind to `HdrScale`. A transport change refreshes the Value label while the button remains armed. See [scale input and MIDI routing](../../dsp-knowledge/mpc-host-scripting.md).

The three groups in `skin/defs_tuning.json` share the Master header style.

- SCALE (`masterNativeBlock_scale`) combines the TYPE list, vertical mode buttons and a single-choice octave from [note_mask](../../../components/native/note_mask/note_mask.py).
- TUNING pairs the four vertical temperament buttons (`tuningSystemButtons`, `master.tuning.scale`) with the A4 dial. The standalone plugin has no MTS-ESP source. Its host indices stay reserved.
- MPE includes the enable switch, bend range, XYZ TO MACROS (`tuningMpeMapping`, `master.mpe.xyz_macro`), Y TO WHEEL, BEND TO X and Y BIPOLAR. The three vertical XYZ TO MACROS buttons select Off, XYZ to Macros 1–3 or YZ to Macros 1–2. When MPE is off, the dependent controls show their read-only twins.

## Data

Blocks of `shell-mpc/native_ui_params.h`: `kMasterOutput` (`master::kOutputFields`), `kMasterScaleInput`, and `kMasterView` (`master::View`: Hidden, Main, Tuning; `native_master_controls.h`; it has no host index, the skin cannot bind it). Both `Master` and `Tuning` tabs bind their root controls directly to always-valid engine, shell, meter, and scale-input handles without a cross-tab view gate (`Tuning Header` `HdrView` binds to the root frame gate `RangedEnabling/0/18/33/` on the host parameter `Overlay Instance`). On the plugin side, `MasterUi` still calls `setNativeMasterView` / `leaveNativeMasterView` so the plugin (`nativeMasterView`, `synthyboy_mpc_param_write.inc` and `synthyboy_mpc_native_report.inc`) gates `Limiter`/`Clip`/`scaleInput` writes and `PeakL..VoiceCount` output updates only when the corresponding tab is active.

## Tab exit and page loading

Direct bindings prevent blank frames on entry. `MasterUi::leftTab` calls `leaveNativeMasterView`. In `synthyboy_mpc_instance_state.inc`, `publishMasterView` retains `nativeMasterSkinPanel` for host paint and sets `nativeMasterView = Hidden` to disarm writes.

## Q groups

Master side: OUTPUT, PITCH, VOICES, GLIDE (VOICE OPTS and LINK are touch only). Tuning side: SCALE, TUNING, MPE, MPE Y. Hidden controls are no members.

## C++ owners

`shell-mpc/overlay/master_ui.h` (rows, nine Q groups, rules, native bridge, meters); `shell-mpc/ui/master_native_layout.h`, `shell-mpc/native_master_controls.h`.
