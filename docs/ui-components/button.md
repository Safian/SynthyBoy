# BUTTON (catalogue, native look)

See `components/native/button/button.py` for `action_art`, `components/native/button/catalog.json` for `button.samples` and `scripts/tests/test_native_button_catalog.py` for catalogue checks.

## Looks (`action_art(look=...)`)

- `shaded` (default): rounded face with `button.gradient.*` fill and keyline.
- `active`: selected face with accent fill and `radio.active.*` tokens.
- The `trash` icon is red (`accent.red`) on every page; it replaces the words DELETE and REMOVE.
- `ghost`: no fill, no keyline, only the label or icon on a transparent picture.

The gradient shape is the shared `control.gradient` (`start` 1/3, `end` 2/3 of the box height: constant above `start`, linear to `end`, constant below). The dropdown uses the same token (`selector.dropdown.gradient.shaded` refers to it) and the same drawing function `button.gradient_face`.

## Sizes

`button.size.<px>` in [sizes.json](../../components/sizes.json) defines the height, font, corner radius and padding for 32, 36, 40, 44, 48 and 56 px faces. The default face is 48 px. Text width plus padding determines the button width.

## Pictures of hand-placed parts

`button.skin_faces` in [sizes.json](../../components/sizes.json) lists the button pictures that a hand-placed skin part names (file name, text or icon, size, colour token, look, film-strip frames). `skin_faces` draws them, so every colour variant has them in its own colours. Add a new picture as a row, not as a file.

## Radio groups

A radio group uses native Button cells on one Data handle. The button identifiers follow the parameter's option order. Use `"caption": "master"` with a Caption handle to place a native name label above a single column. Set the optional `columns` count in `button.skin_radio_rows` to wrap a group onto several rows. `led_layout` `text_row` sets the names side by side without a dot (a choice of three in the header of the [effect panel](fx_panel.md)).

For an LED group, set `led_layout` to `vertical` or `vertical_large` for one option per row with the LED beside its label. Follow the [component rules](../../components/AGENTS.md) for new groups. Play LFO timing uses `vertical_large`. Each option fills its touch area and only the selected option lights up.

![Vertical LED group](../../components/native/button/img/radio-led-vertical.png)
![Large vertical LED group](../../components/native/button/img/radio-led-vertical-large.png)

## Disabled

For a disabled radio twin, map Selected0 through SelectedN to the indexed states of its Data parameter. Each state shows only the matching set of dimmed images. A child Button can still receive a tap even if its parent ignores mouse presses.

The disabled look is `style.dim_artwork` of the face (existing `inactive.preview.*` tokens), no new colour.

## Add a sample

Add an object to `button.samples` (`id`, `file`, `alt`, `caption`, `height` token, `text`, `state` = `enabled`|`disabled`). Follow the [catalogue image workflow](README.md#maintaining-the-picture-catalogue).
