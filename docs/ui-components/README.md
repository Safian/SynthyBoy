# The native component library of the SynthyBoy MPC plugin

Find the [per-screen bindings](screens/README.md), [native component maintenance rules](../../components/AGENTS.md) and [GPU display architecture](../dsp-knowledge/mpc-display.md).

## Maintaining the picture catalogue

The picture catalogue shows only the native skin components of the standalone MPC host. A C++ overlay control, a hand-redrawn component or a separate HTML/SVG/CSS animation does not belong in it. A picture comes only from the native component definition in use, from its real skin asset, or from the MPC hardware; its origin must be named. The C++ class documentation below is the internal developer reference of the plugin-drawn layer, not an external library.

### Dials (Pan, Level): size variants without text

The Pan and Level cards are built from the `dial` entry of `components/native/<name>/catalog.json`: only the drawing of the dial, without caption and value, following the recipe of the Level dial (`level.render_dial_frame`), every variant at its real size (1:1, no scaling). `level.render_dial_preview` switches the caption off with a parameter, not by cropping. The size caption (`Normal · 90 × 90 px`) comes from the HTML, not from the picture.

To add a size: one entry in the `dial.variants` list (`id`, `label`, `diameter` = a whole size token of `components/sizes.json`, `file`, `alt`), then edit the pictures and the catalogue HTML by hand. The states (`dial.states`) and the distance between the states (`dial.state_gap`) are shared; the new variant gets the checks of `scripts/tests/test_native_dial_catalog.py` automatically. The skin filmstrips are not affected.

The same entry gives the state pictures (`dial.state_images`: one picture without text per state, at the normal size) and the text variants (`dial.text`: `caption`, `value`, `state`, `diameter` and `variants`). Layout (`layout`): `right` (caption on the right, the value below it), `bottom` (only the value under the dial), `top` (caption above, value below), `name_below` (under the dial the name, below it the value, centred, with their own font sizes: `osc.font_em.dial_name` / `dial_value`; the LEVEL, PAN, DETUNE, BLEND, PHASE, RAND dials of the Osc page; the skin cell is `level.dial_below_children`). A new layout: a new item in `dial.text.variants`, and the layout added to `level.DIAL_TEXT_LAYOUTS` and to `render_dial_labelled`. The caption and the value always use the same text style: `level.DIAL_TEXT_STYLE` (`font.value`, `text.value`), changeable in one place. `render_dial_labelled(..., disabled=True)` gives the disabled variant (inactive dial, dimmed text); it is off by default.

### Order, Label, dropdown variants

The order of the catalogue is the data of `components/native/catalog-order.json` (`first`: Label, Pan, Level, Button, Selector; `last`: empty; the rest by the `order` field of `catalog.json`). Details: [label.md](label.md). The Selector `dropdown` entry shows three layouts side by side (`selector.render_dropdown_variant`: `placement` none|above|inside, `align` center|left); pictures: `r.render_dropdown_cards()`.

### Button

Text button in the gradient look at 32/40/48/56 px, with ghost and disabled states: [button.md](button.md).

### Selector: Filter chain button and route cell

The chain button of the Filter page (56 x 48 px, two lamp segments) and the 150 x 40 px route cell of the Osc header are part of the Selector component: [selector.md](selector.md).

The catalogue pictures are redrawn with the component's own recipe on explicit command (output committed); the catalogue page `docs/ui-components/kepes-katalogus.html` is hand-maintained: edit it directly. The tool for it: `python3 scripts/render-component-images.py` (table of identical / changed images; `--write` updates the changed ones; images without a renderer are listed). After a changed image, update its `?v=` hash in the page (first 12 hex digits of its sha256).

Every approved native component keeps the metadata of the pictures it shows from its `img/` folder in its own `components/native/<name>/catalog.json`. A new component needs only its own module, pictures, metadata and an update of the catalogue HTML.

The metadata has the fields `version: 1`, `approved: true`, a whole `order`, `title` and `sections`. A section takes an optional `heading` and an `images` list. A picture needs `file` (the path relative to `img/`) and `alt`; `caption` and `presentation` (`sample` or `hero`) are optional. A `sample` is a natural-size sample, a `hero` is an overview picture. `display_size: "size.token.name"` shrinks an oversampled picture to its native size: it names the `[width, height]` pair of the shared size file and keeps the aspect ratio. Rejected comparisons and filmstrips are not listed in the metadata. `scripts/tests/test_native_component_isolation.py` and the component catalogue tests check that the picture files and the metadata are in order.

The only source of colours is `components/colors.json`, of sizes and layouts `components/sizes.json`; the native Python components and the catalogue both read them through the `components/style.py` loader. A size can refer to another as `{"ref": "height.medium"}`, so one role changes in the native geometry and in the captions together. In the metadata, `{size:height.medium}` inserts the size value and `{size_label:height.medium}` the shared size name. The HTML template uses colour and size tokens and holds no copied palette.

When a component is distributed on its own, pack the shared `components/style.py`, `colors.json` and `sizes.json` next to its module and `img/` folder, in the same `components/native/<name>/` layout as the repository. For composite elements that use other native components, pack the used component modules and their pictures too. The public native component APIs can be reused; do not copy their implementation or the shared style data into the composite element.

### Native Selector and icon button

The native components follow the [inMusic MPC Plugin Builder SDK UI reference](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/ui-reference.md). The parameters of the SynthyBoy Selector: an optional icon, the title that carries the main value and an optional second caption (name). The down arrow is built in. The one-line face is 48 px high, the two-line face 56 px, and it is centred vertically in the available cell. The face of the Power icon button is 48 px high in the existing 64 x 56 px touch cell; the gallery caption lies outside the cell.

## The plugin-drawn layer: contract and Q groups

- See the [display layer contract](../../shell-mpc/ui/AGENTS.md) for the interface, ownership and Q-Link grouping. Gesture thresholds are in [`core.h`](../../shell-mpc/ui/core.h).

- ActiveText (`components/native/active_text/`) is a plain text label whose colour alone shows the state (`active_text.on`, `active_text.off` in `components/colors.json`), with ONE state input, `Active` (0 or 1), and the label and rectangle as configuration. `build_titled_active_text_group_definition` builds a passive container with a title and independent ActiveText switches, each with its own handle (`Active0`, `Active1`, ...), at least 56 px each, and raises `ValueError` for overlapping rectangles.
