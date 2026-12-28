# Master and Tuning screens

Two tab bodies of the Master function key (third sub-tab: [voice.md](voice.md)). The sub-tab Master is the MAIN side and Tuning the TUNING & MPE side of the page model (view `master`, index 1 and `tuning`, index 2; no side buttons). [Master](../../screens/master.jpg) and [Tuning](../../screens/tuning.jpg).

## Master (`master`)

The timed CLIP indicator owns the state of the CLIP button. A press while lit clears the warning. A press while dark cannot light it or clear the next peak.

The tab is written by `build_master_tab` ([tabs.py](../../../components/native/tabs/tabs.py)) from the places in `shell-mpc/ui/master_native_layout.h`. The cells are rows of `defs_master.json` in `components/sizes.json`.

**Header:** the title `MASTER` (`masterHeader`) and the switches NO SMOOTHING, OVERSAMPLE 2X and LIMIT.

**Window:** a native frame with the CLIP button. The plugin draws the output level, the voices and the glide inside it: [Master displays](../voice-displays.md).

**Beside the window:** the [LED radio groups](../button.md#radio-groups) KEEP (`masterKeepButtons`, `master.steal_priority`), SAME NOTE (`masterSameNoteButtons`, `master.same_note`) and AT LIMIT (`masterOverrideButtons`, `master.voice_override`), the fields POLY and VEL, the switch PAD PRESS and the field PAD.

**Below the window,** five captioned groups:

| Group | Controls |
| --- | --- |
| OUTPUT | dials VOLUME, WIDTH (`master.stereo_routing`), UNI SPREAD (`master.stereo_spread`) |
| PITCH | dials TUNE, TRANSPOSE |
| BEND | fields UP and DOWN |
| GLIDE | dials GLIDE and SLOPE, switches ALWAYS and SCALED |
| LEGATO | switches NOTE (`master.legato`), PHASE (`master.phase_legato`) |

A control that does not apply is replaced by its dimmed twin, which takes no touch: PAD while PAD PRESS is off, AT LIMIT while NOTE legato is on with POLY at 1, PHASE unless POLY is above 1, SLOPE, ALWAYS and SCALED unless GLIDE is above zero or a modulation slot moves it (`shell-mpc/overlay/master_rules.h`, handles `GlideOn`, `PolyOn` and `LimitOn`).

## Tuning (`tuning`)

The tab is written by `build_tuning_tab` ([tabs.py](../../../components/native/tabs/tabs.py)) from the places in `shell-mpc/ui/master_native_layout.h`. The cells are rows of `defs_tuning.json` in `components/sizes.json`; the dials are those of the Master page.

**Header:** the title `TUNING & MPE` (`tuningHeader`), the status of the scale input, the toggle SCALE FROM THE PADS (`tuningHeaderScale`) and the scale type list (`tuningHeaderScaleType`, `master.scale.type`). The toggle and the status bind to `kMasterScaleInput`. See [scale input and MIDI routing](../../dsp-knowledge/mpc-host-scripting.md).

**Window:** a native piano. Each key is one radio button on `master.scale.key` (`tuningRootPiano`, [note_mask](../../../components/native/note_mask/note_mask.py)) and the root carries ROOT. The key faces are pictures gated by the note mask handles: while this tab is up the plugin reports on them the notes of the scale. Under the piano the plugin draws the cents of the twelve notes C .. B (keys 60 .. 71) from equal temperament, from the engine's tuning table (`shell-mpc/ui/tuning_display.h`). USER FILE reads the file of the preset.

**Beside the window:** the radio group TUNING (`master.tuning.scale`) and under it OTHER KEYS (`master.scale.mode`, dimmed while the scale is Chromatic).

**Below the window:**

| Group | Controls |
| --- | --- |
| PITCH | dial A4 HZ |
| MPE | switch MPE, dial BEND |
| MACROS FROM XYZ | radio OFF, X Y Z TO MACRO 1 2 3, Y Z TO MACRO 1 2 (`master.mpe.xyz_macro`) |
| MPE AXES | switches Y TO WHEEL, BEND TO X, Y BIPOLAR |

While MPE is off, BEND, the macro mapping and the three axis switches are dimmed and take no touch.

## Data

Blocks of `shell-mpc/native_ui_params.h`: `kMasterOutput` (`master::kOutputFields`), `kMasterScaleInput`, and `kMasterView` (`master::View`: Hidden, Main, Tuning; `native_master_controls.h`; it has no host index, the skin cannot bind it). Both `Master` and `Tuning` tabs bind their root controls directly to always-valid engine, shell and scale-input handles without a cross-tab view gate (the scale input toggle and its status are gated by `RangedEnabling/0/18/33/` on the host parameter `Overlay Instance`). On the plugin side, `MasterUi` still calls `setNativeMasterView` / `leaveNativeMasterView` so the plugin (`nativeMasterView`, `synthyboy_mpc_param_write.inc` and `synthyboy_mpc_native_report.inc`) accepts `Limiter`/`Clip`/`scaleInput` writes only while the corresponding tab is active.

## Tab exit and page loading

Direct bindings prevent blank frames on entry. `MasterUi::leftTab` calls `leaveNativeMasterView`. In `synthyboy_mpc_instance_state.inc`, `publishMasterView` retains `nativeMasterSkinPanel` for host paint and sets `nativeMasterView = Hidden` to disarm writes.

## Q groups

Master side: OUTPUT (VOLUME, WIDTH, UNI SPREAD), PITCH with BEND (TUNE, TRANSPOSE, UP, DOWN), POLY with VEL, GLIDE (GLIDE, SLOPE, ALWAYS, SCALED). The choices, LEGATO and pad pressure are touch only. Tuning side: SCALE (type, key, tuning, other keys), A4 with MPE, BEND and the macro mapping, MPE AXES. Controls that do not apply are no members.

## C++ owners

`shell-mpc/overlay/master_ui.h` (rows, Q groups, native bridge); `shell-mpc/ui/master_display.h` (the window), `shell-mpc/ui/tuning_display.h` (the cents), `shell-mpc/overlay/master_rules.h`, `shell-mpc/ui/master_native_layout.h`, `shell-mpc/native_master_controls.h`.
