# FX PANEL (catalogue)

The shared shell of the FX effect panel, one for every effect: a flat panel frame (1264 x 452 px) with a cyan title accent bar, up to three sub-tab buttons, the RACK dropdown, four left choice dropdowns and the window for the display and the dial grid. Source: `components/native/fx_panel/fx_panel.py`; samples: `components/native/fx_panel/catalog.json` (`fx_panel.samples`). It composes `components/native/panel/panel.py` (flat keylines, no large panel PNG), `button.action_art` (sub-tabs), `selector.render_dropdown_face` (dropdowns) and [fx_dial_pill.md](fx_dial_pill.md) (the preview cells). Screen: [screens/fx.md](screens/fx.md). A test for this component does not exist yet (UNSURE).

## Geometry (tokens in `components/sizes.json`)

- Panel: `fx_panel.rect` 8 168 1264 452; header `fx_panel.header_height` 56.
- Accent bar: `fx_panel.accent_rect` (16 12 4 32), radius `fx_panel.accent_radius` (= `radius.indicator`), colour `accent.cyan`. Title: `fx_panel.title_rect` (30 8 280 40), font `fx_panel.title_font` (= `font.page_title`). Notice (Convolve missing content): `fx_panel.notice_rect`.
- Sub-tabs: `fx_panel.subtab` 112 x 36 at x `fx_panel.subtab_xs` (560, 678, 796), y `fx_panel.subtab_y` 10, font `fx_panel.subtab_font`. Active `button.action_art` look `active` (`radio.active.text`), inactive `shaded` (`text.icon`).
- RACK dropdown: `fx_panel.rack_rect` (1072 8 176 40), shaded dropdown face at selector size 40.
- Choices: `fx_panel.choice_x` 16, `fx_panel.choice_ys` (72, 152, 232, 312), `fx_panel.choice_cell` 204 x 64: a label above (`fx_panel.choice_label`, `fx_panel.choice_font`), the box `fx_panel.choice_box` 204 x 44 (shaded dropdown at selector size 44, value font `fx_panel.choice_value_font`). The title is left aligned above the box and the value is centred in it (AGENTS.md dropdown rules).
- Display window: `fx_panel.display_rect` (236 72 292 248): the plugin draws the effect display here ([fx-display.md](fx-display.md)). Dial grid: [fx_dial_pill.md](fx_dial_pill.md). Veil: `fx_panel.veil_rect` (0 56 1264 396), shown while the effect is off.

## Samples in the catalogue

`reverb_panel` (the full 1264 x 452 panel with the Reverb layout; the display window is a MOCK drawn by `_draw_reverb_display_mock`, not the plugin's drawing) and `header_strip` (1264 x 56 strip with accent, title, MAIN / TONE / MOD tabs and the RACK dropdown). Files: `components/native/fx_panel/img/fx-panel-reverb.png`, `fx-panel-header.png`.

## Skin assets

`emit_skin_assets` writes `skin/fx_panel_accent_4x32.png`, `skin/fx_subtab_on_112x36.png`, `skin/fx_subtab_off_112x36.png`, `skin/fx_dropdown_204x44.png` and `skin/fx_dropdown_176x40.png`. The panel frame itself is flat keylines from the panel recipe (no PNG). All dropdowns open the shared list popup `nativeListOverlay` ([AGENTS.md](../../.agents/skills/synthyboy-skin-lists-ui/SKILL.md#lists-owner-2026-11-28-popup-decision-2026-11-29)). Committed pictures: redraw on explicit command.
