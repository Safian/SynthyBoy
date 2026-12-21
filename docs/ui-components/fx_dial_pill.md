# FX DIAL PILL (catalogue)

`components/native/fx_dial_pill/fx_dial_pill.py` generates the ten control slots of [fxEffectPanel](fx_panel.md). Dials use `level.labelled_dial_definition` and switches use `active_text.named_active_text_cell_definition`. See [FX screen](screens/fx.md) and `fx_dial_pill.samples` in the component catalogue.

## Geometry (tokens in `components/sizes.json`)

- Cell: `fx_dial_pill.cell_width` 136 wide, as high as the vertical dial cell (`dial.vertical`, 168); the grid starts at `fx_dial_pill.grid_x` 544 with `fx_dial_pill.col_pitch` 142 and rows at `fx_dial_pill.row_ys` 72 and 282 (panel coordinates), 5 columns (`fx_dial_pill.cols`), 10 slots (`fx_dial_pill.slots`).
- One row: while the page of the open panel has controls in the first row only (the plugin's `kFxCpu + fxcpu::kOneRow` flag), the first-row slots show at `fx_dial_pill.one_row_y` 178, the middle of the panel; each first-row slot has an entry for both places, gated on the flag.
- Caption, dial and value: the vertical dial cell (`level.vertical_cell`, token `dial.vertical`): the caption above the knob, the value below it, plain text, no box.
- Switch: `fx_dial_pill.toggle` 136 x 56, centred in the cell; text style `active_text.skin_cell_font`, colours `active_text.on` / `active_text.off`.

## Variants and states

- Unipolar dial (`fxDialPillUni`): the arc grows from the minimum; bipolar dial (`fxDialPillBi`): the arc grows from the centre (`bipolar=True` in `render_dial_frame`).
- Switch (`fxTogglePill`): the name in `active_text.on` while on, in `active_text.off` while off; no ON / OFF word, no box.
- `fx_dial_pill.slot_kinds` selects which faces each slot can show. The host enum reserves `kFxSlotNumber`, but `FX_SLOT_TYPES` generates no Number face.
- The panel veil dims the controls when the effect is off.

## Samples in the catalogue

`reverb_row` (Pre-Delay, Decay, Damp, Width, Mix ) and `variants` (unipolar, bipolar, toggle ON and OFF). Files: `components/native/fx_dial_pill/img/fx-dial-pill-reverb-row.png`, `fx-dial-pill-variants.png`.

## Skin assets

`scripts/sync-skin-from-components.py` writes the grid `fxPanelControls` and its three face definitions. The switch uses the shared transparent hit picture. Dials use the layered `rotary` component through `level.dial_entry`. Resolve `kFxValueBase + slot` and `kFxKindBase + slot` via `host_params.py`.
