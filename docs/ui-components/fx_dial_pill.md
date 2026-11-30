# FX DIAL PILL (catalogue)

The control cell of the FX effect panel: a 76 px rotary dial, a centred caption under it and a rounded value pill (112 x 36 px); and the toggle variant, a 112 x 44 px ON / OFF pill under a caption. Source: `components/native/fx_dial_pill/fx_dial_pill.py`; samples: `components/native/fx_dial_pill/catalog.json` (`fx_dial_pill.samples`). The dial frames come from `components/native/level/level.py` (`render_dial_frame`), the toggle faces from `button.action_art` (looks `active` and `shaded`). Used by the ten control slots of `fxEffectPanel` ([fx_panel.md](fx_panel.md), [screens/fx.md](screens/fx.md)). A test for this component does not exist yet (UNSURE).

## Geometry (tokens in `components/sizes.json`)

- Cell: `fx_dial_pill.cell` 136 x 164; the grid starts at `fx_dial_pill.grid_x` 544 with `fx_dial_pill.col_pitch` 142 and rows at `fx_dial_pill.row_ys` 72 and 252 (panel coordinates), 5 columns (`fx_dial_pill.cols`), 10 slots (`fx_dial_pill.slots`).
- Dial: `fx_dial_pill.knob_diameter` 76 at `fx_dial_pill.knob_rect` (30 4 76 76).
- Caption: `fx_dial_pill.caption_rect` (0 86 136 24), centred, font `fx_dial_pill.caption_font` (= `font.caption`), colour `text.caption`.
- Value pill: `fx_dial_pill.pill` 112 x 36 at `fx_dial_pill.pill_rect` (12 114), radius `fx_dial_pill.pill_radius` (= `radius.field`), drawn by the shared `name_value.render_name_value_box_face` (fill `field.surface`, border `field.border`); the value text sits in `fx_dial_pill.value_rect` (16 114 104 36), font `fx_dial_pill.value_font` (= `font.label`), colour `text.value`.
- Toggle: `fx_dial_pill.toggle` 112 x 44 at `fx_dial_pill.toggle_rect` (12 60), caption `fx_dial_pill.toggle_caption_rect` (0 30 136 24), font `fx_dial_pill.toggle_font` (= `font.body`).

## Variants and states

- Unipolar dial (`fxDialPillUni`): the arc grows from the minimum; bipolar dial (`fxDialPillBi`): the arc grows from the centre (`bipolar=True` in `render_dial_frame`).
- Toggle (`fxTogglePill`): ON `active` look with `radio.active.text`, OFF `shaded` look with `text.icon`.
- Which slot may hold which kind is the plugin's table (`shell-mpc/ui/fx_layout.h`, `native_fx_cells.h`); a Number kind is a plugin-side cell kind of the panel (`kFxSlotNumber`); its face is not drawn by this component (UNSURE: the skin is being rewritten).
- Inactive (effect off): the panel veil dims the cells; the cell has no own disabled face (UNSURE: not reviewed on the device).

## Samples in the catalogue

`reverb_row` (Pre-Delay, Decay, Damp, Width, Mix with value pills) and `variants` (unipolar, bipolar, toggle ON and OFF). Files: `components/native/fx_dial_pill/img/fx-dial-pill-reverb-row.png`, `fx-dial-pill-variants.png`.

## Skin assets

`emit_skin_assets` writes `skin/fx_value_pill_112x36.png`, `skin/fx_toggle_on_112x44.png` and `skin/fx_toggle_off_112x44.png`. `emit_skin_assets` writes no dial strip: the plan has the skin reuse the shared dial filmstrips already there (`play_sub_level_76.png`, `play_sub_pan_76.png`); that is the skin worker's part and UNSURE here. Committed pictures: redraw on explicit command.
